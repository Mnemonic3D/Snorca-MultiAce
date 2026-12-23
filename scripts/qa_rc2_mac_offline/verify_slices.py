"""Independent G-code + original intended palette + serialized actual geometry readback. No printer."""
import pathlib,sys,json,hashlib,zipfile,re,math,collections
from xml.etree import ElementTree as ET
s=pathlib.Path(sys.argv[1]);rows=[]
for d in sorted(s.glob('3mf-*')):
 zpath=d/'sliced.3mf'
 if not zpath.exists():continue
 e=json.loads((d/'expected.json').read_text());n=e['n'];want_layers=round(e['height_mm']/0.2);err=[]
 with zipfile.ZipFile(zpath)as z:
  assert z.testzip()is None
  g=z.read('Metadata/plate_1.gcode');cfg=json.loads(z.read('Metadata/project_settings.config'));model=ET.fromstring(z.read('3D/3dmodel.model'));st=ET.fromstring(z.read('Metadata/model_settings.config'));info=ET.fromstring(z.read('Metadata/slice_info.config'));plate=json.loads(z.read('Metadata/plate_1.json'))
  palette=cfg['filament_colour'];assert set(palette)==set(e['colors']),d
  root_obj=model.find('.//{*}resources/{*}object');build=model.find('.//{*}build/{*}item');tr=list(map(float,build.attrib['transform'].split()));assert tr[:9]==[1,0,0,0,1,0,0,0,1];parts=st.findall('.//object/part');assert len(parts)==n;components=root_obj.findall('.//{*}component');assert len(components)==n
  by_tool={};by_part={};parent_meta={v.attrib['key']:v.attrib['value']for v in st.find('object').findall('metadata')};child=ET.fromstring(z.read(next(n for n in z.namelist()if n.startswith('3D/Objects/')and n.endswith('.model'))));child_mesh={o.attrib['id']:o for o in child.findall('.//{*}resources/{*}object')}
  for i,(part,comp)in enumerate(zip(parts,components)):
   assert part.attrib['id']==comp.attrib['objectid'];meta={**parent_meta,**{x.attrib['key']:x.attrib['value']for x in part.findall('metadata')}};t=int(meta['extruder'])-1;assert all(int(meta[k])-1==t for k in ('wall_filament','inner_wall_filament','solid_infill_filament','sparse_infill_filament'));assert palette[t]==e['colors'][e['order'][i]],(d.name,i,t,palette[t],e['colors'][e['order'][i]])
   mt=list(map(float,comp.attrib['transform'].split()));assert mt[:9]==[1,0,0,0,1,0,0,0,1];cx=tr[9]+mt[9];cy=tr[10]+mt[10];vs=child_mesh[comp.attrib['objectid']].findall('.//{*}vertex');xs=[float(v.attrib['x'])+cx for v in vs];ys=[float(v.attrib['y'])+cy for v in vs];by_tool[t]=(min(xs),min(ys),max(xs),max(ys));by_part[i]={'original_color':palette[t],'logical_tool':t,'bbox':by_tool[t]}
  expected_tools=set(by_tool);assert len(by_tool)==n and {int(i.attrib['id'])-1 for i in info.findall('plate/filament')}==expected_tools;assert set(plate['filament_ids'])==expected_tools
  layer=-1;active=None;last=None;pending=None;changes=[];comments=[];counts=collections.Counter();tools_by_layer=collections.defaultdict(set);xy_count=0;tool_selects=[];X=Y=None;absxy=True;rele=False;epos=0.;in_exec=False
  for line0 in g.decode().splitlines():
   if line0=='; EXECUTABLE_BLOCK_START':in_exec=True;continue
   if line0=='; EXECUTABLE_BLOCK_END':break
   if not in_exec:continue
   if line0==';LAYER_CHANGE':layer+=1;continue
   m=re.fullmatch(r'; Change Tool(\d+) -> Tool(\d+) \(layer (-?\d+)\)',line0)
   if m:
    assert pending is None,(d.name,'unfulfilled transition');prev,nxt,l=map(int,m.groups());assert prev in expected_tools and nxt in expected_tools;assert l==layer,(d.name,l,layer);assert active is None or active==prev,(d.name,active,prev);pending=(prev,nxt,l);comments.append(pending);continue
   line=line0.split(';',1)[0].strip();m=re.fullmatch(r'T(\d+)',line)
   if m:
    t=int(m.group(1));assert t in expected_tools,(d.name,'invalid logical tool',t)
    if pending:
     assert t==pending[1],(d.name,'lost actual transition',pending,t);pending=None
    elif active is not None and active!=t:raise AssertionError((d.name,'unannounced change',active,t))
    if active is not None and active!=t:changes.append((active,t,layer))
    active=t;tool_selects.append(t);continue
   if line=='G90':absxy=True;continue
   if line=='G91':absxy=False;continue
   if line=='M83':rele=True;continue
   if line=='M82':rele=False;continue
   if line.startswith('G92'):
    vals={k:float(v)for k,v in re.findall(r'([XYE])(-?(?:\d+(?:\.\d*)?|\.\d+))',line)};X=vals.get('X',X);Y=vals.get('Y',Y);epos=vals.get('E',epos);continue
   if not re.match(r'G[01](?:\s|$)',line):continue
   vals={k:float(v)for k,v in re.findall(r'([XYE])(-?(?:\d+(?:\.\d*)?|\.\d+))',line)};ox,oy=X,Y
   if 'X'in vals:X=vals['X']if absxy else (X or 0)+vals['X']
   if 'Y'in vals:Y=vals['Y']if absxy else (Y or 0)+vals['Y']
   if 'E'not in vals:continue
   amount=vals['E']if rele else vals['E']-epos;epos+=amount
   if layer<0 or amount<=0 or not ('X'in vals or 'Y'in vals):continue
   assert None not in (X,Y,ox,oy,active);assert active in by_tool;box=by_tool[active];mid=((X+ox)/2,(Y+oy)/2)
   assert box[0]-.1<=mid[0]<=box[2]+.1 and box[1]-.1<=mid[1]<=box[3]+.1,(d.name,'extrusion routed to wrong geometry',layer,active,mid,box,line)
   xy_count+=1;counts[active]+=1;tools_by_layer[layer].add(active)
  assert pending is None;assert layer+1==want_layers,(d.name,layer+1,want_layers);assert len(tools_by_layer)==want_layers and all(v==expected_tools for v in tools_by_layer.values());assert changes==[c for c in comments if c[0]!=c[1]],(d.name,'transition accounting mismatch');assert len(changes)==want_layers*(n-1),(d.name,len(changes),want_layers*(n-1))
  row={'case':d.name,'logical_colors':n,'layers':want_layers,'exact_tool_select_count':len(tool_selects),'actual_distinct_transitions':len(changes),'explicit_transition_comments':len([c for c in comments if c[0]!=c[1]]),'each_layer_all_tools':True,'positive_xy_extrusion_moves_verified_positions':xy_count,'expected_tools':sorted(expected_tools),'actual_all_valid':True,'source_palette_mapping_verified':True,'geometry_by_tool':by_part,'gcode_bytes':len(g),'gcode_sha256':hashlib.sha256(g).hexdigest(),'sliced_3mf_sha256':hashlib.sha256(zpath.read_bytes()).hexdigest(),'declared_units':cfg.get('fos_mms_unit_count'),'physical_heads':len(cfg.get('fos_physical_nozzle_diameter',[])),'physical_nozzle_vector_length':len(cfg.get('nozzle_diameter',[])),'logical_nozzle_map_length':len(cfg.get('fos_filament_nozzle',[]))};(d/'independent-verify.json').write_text(json.dumps(row,indent=2));rows.append(row);print(d.name,'layers',want_layers,'T changes',len(changes),'positions',xy_count,flush=True)
(s/'slice-verification.json').write_text(json.dumps(rows,indent=2))
