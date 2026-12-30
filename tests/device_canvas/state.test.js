'use strict';const assert=require('node:assert/strict');const {normalize,canEdit,slotIdentity,headMaterial}=require('../../resources/web/device_canvas/state.js');
const unit=i=>({idx:i,connected:true,unit_present:true,slots:[0,1,2,3].map(idx=>({idx,state:'ready',material:'PLA',color:'#ffab00'}))});const head=(idx,ace,slot,known=true,det=true)=>({idx,ace,slot,head_source_known:known,filament_detected:det});
const base={mode:'multi',printer_state:'idle',aces:[unit(0)],toolheads:[head(0,0,0),head(1,0,1),head(2,0,2),head(3,0,3)]};let x=normalize(base,{});assert.equal(x.units.length,1);assert.deepEqual(x.heads.map(h=>h.active),[[0,0],[0,1],[0,2],[0,3]]);assert.equal(canEdit(x,0,0),false);assert.equal(x.heads[0].temperature,null);
const unknown=normalize({...base,toolheads:[head(0,2,0,false,true)]},{});assert.equal(unknown.heads[0].detected,true);assert.equal(unknown.heads[0].active,null);assert.equal(unknown.heads[0].reported,null);assert.equal(canEdit(unknown,0,1),false);
const sparse=normalize({...base,aces:[unit(3),unit(1)],toolheads:[head(0,3,0),head(1,1,1)]},{});assert.deepEqual(sparse.units.map(a=>a.idx),[1,3]);assert.deepEqual(sparse.heads[0].active,[1,0]);assert.deepEqual(sparse.heads[1].active,[0,1]);
const headmode=normalize({...base,mode:'head',aces:[unit(2)],ace_heads:[3],head_ace:{3:2},toolheads:[{idx:3,ace:2,slot:1,head_source_known:true,filament_detected:true},{idx:0,feeder:true,filament_detected:true}]},{});assert.deepEqual(headmode.configured,[null,null,null,0]);assert.deepEqual(headmode.heads[3].active,[0,1]);assert.equal(headmode.heads[0].feeder,true);
const noSensor=normalize({...base,aces:[{...unit(0),slots:[{idx:0,state:'nosensor',color:'url(foo)'}]}],toolheads:[]},{});assert.equal(noSensor.units[0].slots[0].known,false);assert.equal(noSensor.units[0].slots[0].color,null);assert.equal(canEdit(noSensor,0,0),false);assert.equal(normalize({klippy:'disconnected'},{}).ok,false);assert.equal(canEdit(normalize({...base,printer_state:'printing'},{}),0,0),false);
const idle=normalize({...base,toolheads:[]},{});assert.equal(canEdit(idle,0,1),true);console.log('PASS: single ACE, sparse IDs, unknown source after reboot, head routing, idle label guards');
assert.equal(normalize({...base,aces:[...base.aces,unit(4)]},{}).ok,false);
assert.equal(normalize({...base,mode:'normal',aces:[unit(0),unit(1)]},{}).ok,false);
assert.equal(normalize({...base,mode:'head',ace_heads:[0,1],head_ace:{0:0,1:0}},{}).ok,false);
const thumb={print_stats:{filename:'folder/a.gcode'},print_thumbnail:{file:'folder/a.gcode',data:'data:image/png;base64,aGVsbG8='}};
assert.equal(normalize(base,thumb).thumbnail,thumb.print_thumbnail.data);
assert.equal(normalize(base,{...thumb,print_stats:{filename:'different.gcode'}}).thumbnail,null);
assert.equal(normalize(base,{...thumb,print_thumbnail:{...thumb.print_thumbnail,data:'javascript:alert(1)'}}).thumbnail,null);
assert.equal(normalize({...base,expanded_topology:true},{}).ok,false);

const direct=(idx,extra={})=>({idx,manual:true,feeder:true,ace:null,slot:null,head_source_known:false,filament_detected:true,filament_at_extruder:true,material:'PETG',color:'#11aa77',...extra});
const mixed=normalize({...base,toolheads:[direct(0),direct(1,{filament_at_extruder:false}),head(2,0,2),direct(3,{load_failed:true})]},{});
assert.deepEqual(mixed.heads.map(h=>h.direct),[true,true,false,true]);
assert.deepEqual(mixed.heads.map(h=>h.directActive),[true,false,false,false]);
assert.deepEqual(mixed.heads.map(h=>h.directState),['Filament detected','Not detected',null,'Load failed']);
assert.deepEqual(mixed.heads[2].active,[0,2]);
let allDirect=normalize({...base,aces:[],toolheads:[0,1,2,3].map(i=>direct(i))},{});
assert.equal(allDirect.heads.filter(h=>h.direct).length,4);
const uncertain=normalize({...base,toolheads:[direct(0,{filament_detected:null,filament_at_extruder:null}),direct(1,{ace:0,slot:1,head_source_known:true}),{idx:2,filament_detected:true}, {idx:3,feeder:true,filament_detected:true}]},{});
assert.deepEqual(uncertain.heads.map(h=>h.direct),[true,false,false,false]);
assert.equal(uncertain.heads[0].directState,'Detection unknown');
const hd=normalize({...base,mode:'head',ace_heads:[3],head_ace:{3:0},head_feeder:{0:true,1:true,2:false,3:false},toolheads:[direct(0),{idx:1,feeder:true,filament_detected:false},direct(2),direct(3)]},{});
assert.deepEqual(hd.heads.map(h=>h.direct),[true,true,false,false]);
assert.equal(normalize({...base,mode:'unknown',toolheads:[direct(0)]},{}).heads[0].direct,false);
console.log('PASS: explicit side feeders, mixed/manual, all-direct, sensor absent, load failure, conflicting source, unknown mode and ACE mapping');
assert.equal(normalize({...base,mode:'head',ace_heads:[],head_feeder:{0:true},toolheads:[direct(0,{feeder:false})]},{}).heads[0].direct,false);

const resume=normalize({...base,mode:'head',ace_heads:[3],head_feeder:{0:true,1:true,2:true,3:false},head_ace:{3:0},toolheads:[direct(0,{filament_detected:true,filament_at_extruder:false}),direct(1,{filament_detected:true,filament_at_extruder:null}),{idx:2,feeder:true,filament_detected:true},head(3,0,3)]},{});
assert.deepEqual(resume.heads.map(h=>h.directActive),[false,false,false,false]);
assert.deepEqual(resume.heads.map(h=>h.directState),['Not detected','Detection unknown','Detection unknown',null]);
console.log('PASS: Head raw sensor overrides synthesized resume aggregate; null and absent are unknown');

assert.equal(uncertain.heads[1].routeConflict,true);assert.equal(uncertain.heads[1].active,null);assert.equal(canEdit(uncertain,0,0),false);
assert.equal(hd.heads[2].routeConflict,true);assert.equal(hd.heads[3].routeConflict,true);
console.log('PASS: conflicting routing suppressed; no editable ACE claims');

const stockHead=idx=>({idx,manual:false,feeder:false,ace:null,slot:null,head_source_known:false,filament_detected:true,filament_at_extruder:idx!==1,material:'PLA',color:'#22aabb'});
const normal={mode:'normal',ace_heads:[],aces:[],toolheads:[0,1,2,3].map(stockHead)};
assert.equal(normalize(normal,{}).heads.filter(h=>h.direct).length,4);assert.equal(normalize(normal,{}).heads[1].directActive,false);
assert.equal(normalize({...normal,aces:[{idx:0,connected:false}]},{}).heads.filter(h=>h.direct).length,4);
for(const bad of [{...normal,ace_heads:[0]},{...normal,ace_heads:undefined},{...normal,aces:[{idx:0,connected:true}]},{...normal,aces:[{idx:0}]},{...normal,toolheads:[stockHead(0),stockHead(0),stockHead(2),stockHead(3)]},{...normal,toolheads:[{...stockHead(0),ace:0},...normal.toolheads.slice(1)]}])assert.equal(normalize(bad,{}).heads.filter(h=>h.direct).length,0);
console.log('PASS: managed Normal-mode stock side feeders, authoritative zero ACE, fail-closed ambiguous/unmanaged');

assert.equal(normalize({...normal,normal_direct_verified:true},{}).heads.filter(h=>h.direct).length,4);
assert.equal(normalize({...normal,normal_direct_verified:false},{}).heads.filter(h=>h.direct).length,0);
assert.equal(normalize({...normal,normal_direct_verified:false,toolheads:normal.toolheads.map(h=>({...h,manual:true}))},{}).heads.filter(h=>h.direct).length,0);
console.log('PASS: native raw authority rejects filtered invalid or ambiguous Normal snapshot');

// Stable physical IDs across a sparse ACE outage and reconnection. ACE3 feeds T4; T3 is explicitly direct.
const outageBase={mode:'head',printer_state:'idle',aces:[unit(2),unit(0)],ace_heads:[3],head_ace:{3:2},head_feeder:{0:true,1:true,2:true,3:false},toolheads:[direct(0),direct(1),direct(2),head(3,2,1)]};
const initialOutage=normalize(outageBase,{});assert.deepEqual(initialOutage.units.map(u=>u.idx),[0,2]);assert.equal(initialOutage.configured[3],1);assert.deepEqual(initialOutage.heads[3].active,[1,1]);assert.equal(initialOutage.heads[2].direct,true);
const disconnected=normalize({...outageBase,aces:[unit(0),{...unit(2),connected:false}]},{});assert.deepEqual(disconnected.units.map(u=>u.idx),[0]);assert.deepEqual(disconnected.configured,[null,null,null,null]);assert.equal(disconnected.heads[3].active,null);assert.equal(disconnected.heads[3].direct,false);assert.equal(disconnected.heads[2].direct,true);assert.deepEqual(disconnected.heads.map(h=>h.idx),[0,1,2,3]);
const reconnected=normalize({...outageBase,aces:[unit(0),unit(2)]},{});assert.equal(reconnected.units[reconnected.configured[3]].idx,2);assert.deepEqual(reconnected.heads[3].active,[1,1]);assert.equal(reconnected.heads[2].direct,true);
const unknownMapping=normalize({...outageBase,aces:[unit(0)],head_ace:{3:null}},{});assert.equal(unknownMapping.configured[3],null);
const missingModernMapping=normalize({...outageBase,aces:[unit(0)],head_ace:{}},{});assert.equal(missingModernMapping.configured[3],null);
const legacy={...outageBase,aces:[unit(0)],ace_heads:undefined,ace_head:3,head_ace:{},toolheads:[direct(0),direct(1),direct(2),{idx:3,feeder:false,filament_detected:false}]};assert.equal(normalize(legacy,{}).configured[3],0);assert.equal(normalize({...legacy,head_ace:{3:2}},{}).configured[3],null);assert.equal(normalize({...legacy,head_ace:{3:null}},{}).configured[3],null);assert.equal(normalize({...legacy,ace_heads:[]},{}).configured[3],null);
const outside=normalize({...outageBase,toolheads:[direct(0),direct(2),head(3,2,1),direct(4)]},{});assert.deepEqual(outside.heads.filter(h=>h.present).map(h=>h.idx),[0,2,3]);assert.equal(outside.heads.some(h=>h.idx===4),false);assert.equal(normalize({...outageBase,aces:[unit(0),unit(4)]},{}).ok,false);
console.log('PASS: explicit ACE3 outage never remaps to remaining ACE1, T3 direct stable, reconnection, explicit unknown, legacy absent mapping only, raw IDs 0/3 and rejected 4');
assert.equal(normalize({...legacy,head_ace:null},{}).configured[3],null);assert.equal(normalize({...legacy,head_ace:[]},{}).configured[3],null);assert.equal(normalize({...legacy,ace_heads:null},{}).configured[3],null);
assert.equal(normalize({...legacy,toolheads:outageBase.toolheads},{}).configured[3],null);assert.equal(normalize({...legacy,toolheads:[...legacy.toolheads.slice(0,3),{idx:3,ace:2,slot:1,head_source_known:false}]},{}).configured[3],null);console.log('PASS: legacy fallback only without any explicit toolhead source evidence');

// Real inspector markup uses the production escaping helper; profile names
// containing ordinary comparison symbols must be rendered as literal text.
{
 const fs=require('node:fs'),path=require('node:path'),vm=require('node:vm');
 const read=name=>fs.readFileSync(path.join(__dirname,'../../resources/web/device_canvas',name),'utf8');
 const helpers=read('live-app-head.part').split('\n').find(line=>line.startsWith('const $='));
 const inspector=read('live-app-tail.part').split('\n').find(line=>line.startsWith('function renderInspector(){'));
 const nodes=new Map();
 const document={getElementById(id){if(!nodes.has(id))nodes.set(id,{});return nodes.get(id)}};
 const profile='PLA <sample> & >',slot={assignedProfile:profile,spoolLabel:'Inventory spool',name:'PLA',brand:'Fixture',status:'ready',source:'spool',externalProfile:true,spoolId:'11',profileImportAvailable:true,localAssignmentExists:true};
 const context={document,selected:[0,0],selectedDirect:null,state:[[slot]],current:{heads:[],units:[{idx:0}]},currentFeeds:()=>[],assignedHead:()=>0,CanvasState:{canEdit:()=>false,slotIdentity,headMaterial},profilePending:false,profileMessage:'',profileTarget:''};
 vm.createContext(context);vm.runInContext(helpers+'\n'+inspector+'\nrenderInspector()',context);
 const html=nodes.get('inspector').innerHTML;
 assert.match(html,/Snorca preset: PLA &lt;sample&gt; &amp; &gt;\. External spool name unchanged\./);
 assert.doesNotMatch(html,/<sample>/);
 assert.match(html,/<h2>Inventory spool<\/h2>/);
 console.log('PASS: assigned profile comparison symbols render as literal text, external spool name remains distinct');
}

const interpretation=normalize({...base,toolheads:[
 {...head(0,0,0,true,true),filament_at_extruder:false,material:'PLA'},
 {idx:1,filament_at_extruder:null,filament_detected:null},
 {idx:2,filament_at_extruder:true},
 {idx:3,module_exist:false,filament_at_extruder:false}
]},{}).heads;
assert.deepEqual(interpretation.map(h=>headMaterial(h)),['Empty heat block','Detection unknown','Unknown material','Status unknown']);
assert.equal(interpretation[0].active,null);
assert.equal(slotIdentity({source:'rfid',identSource:'spool',inventorySource:'Spoolman'}),'Spoolman');
assert.equal(slotIdentity({source:'rfid',inventorySource:'Spoolman'}),'RFID tag');
assert.equal(slotIdentity({source:'override',identSource:'spool',inventorySource:'Spoolman'}),'Manual label');
assert.equal(slotIdentity({source:'rfid',identSource:'spool'}),'Spool record');
assert.equal(slotIdentity({source:'rfid',empty:true,inventorySource:'Spoolman'}),'—');
assert.equal(normalize({...base,aces:[{...unit(0),slots:[{idx:0,state:'ready',inventory_source:'constructor'}]}]},{}).units[0].slots[0].inventorySource,null);
console.log('PASS: raw occupancy, legacy unknowns, unmounted tools, and verified inventory distinct from tag detection');

const occupancy=normalize({...base,aces:[{...unit(0),slots:[
 {idx:0,state:'empty',raw:0},{idx:1,state:'empty',raw:null},{idx:2,state:'empty'}
]}]},{}).units[0].slots;
assert.deepEqual(occupancy.map(s=>s.empty),[true,false,true,false]);
assert.equal(occupancy[1].known,false);
console.log('PASS: a 2.01 placeholder with no gate reading remains unknown');

const offlineManaged = normalize({...base, mode:'head', offline_managed:true,
  aces:[{...unit(0),connected:false,unit_present:false,unit_removed:false}],
  ace_heads:[3],head_ace:{3:0},head_feeder:{0:true,1:true,2:true,3:false},
  toolheads:[direct(0),direct(1),direct(2,{filament_at_extruder:false}),head(3,0,3,true,false)]},{});
assert.equal(offlineManaged.offlineManaged,true);assert.equal(offlineManaged.units.length,0);
assert.equal(offlineManaged.heads[3].reported,null);assert.equal(canEdit(offlineManaged,0,3),false);
assert.equal(normalize(base,{}).offlineManaged,false);
console.log('PASS offline managed topology does not render an active or editable ghost ACE');
