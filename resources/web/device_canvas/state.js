/* Normalizes the MultiACE /api/state contract without guessing source identity. */
(function(root){'use strict';
const idx = v => Number.isInteger(v) && v >= 0 && v < 4;
const asArray = v => Array.isArray(v) ? v : [];
const asObject = v => v && typeof v === 'object' && !Array.isArray(v) ? v : {};
const text = v => typeof v === 'string' ? v.slice(0,128) : '';
const color = v => typeof v === 'string' && /^#[0-9a-f]{6}$/i.test(v) ? v : null;
const number = v => typeof v === 'number' && Number.isFinite(v) ? v : null;
function inventoryLabel(source){
 switch(source){
  case 'spoolman':return 'Spoolman';
  case 'spoollink':return 'SpoolLink';
  case 'local':return 'Local inventory';
  default:return null;
 }
}
function slotIdentity(slot){
 if(slot.empty)return '—';
 if(slot.source==='override')return 'Manual label';
 if(slot.identSource==='spool'||slot.source==='spool')return slot.inventorySource||'Spool record';
 if(slot.source==='derived')return 'Print job';
 if(slot.source==='rfid')return 'RFID tag';
 return slot.material?'Source unconfirmed':'—';
}
function headMaterial(h,slot){
 if(!h.present||h.available===false)return 'Status unknown';
 if(h.extruderDetected===false)return 'Empty heat block';
 if(h.routeConflict)return 'Source unconfirmed';
 if(!h.detected)return 'Detection unknown';
 return slot?.spoolLabel||h.material||'Unknown material';
}
function normalized(raw, telemetry){
 raw=asObject(raw); telemetry=asObject(telemetry);
 if(raw.error || raw.klippy==='disconnected' || !Array.isArray(raw.aces) || !Array.isArray(raw.toolheads)) return {ok:false,error:raw.klippy==='disconnected'?'Printer firmware reconnecting.':'MultiACE state unavailable.'};
 if(raw.expanded_topology===true||raw.aces.some(a=>a&&a.connected===true&&Number.isInteger(a.idx)&&a.idx>=4))return {ok:false,error:'Linked or expanded ACE topology detected. Open the full MultiACE screen; Canvas currently supports one to four ACEs.'};
 const seen=new Set(); const units=[];
 for(const a of raw.aces){if(!a||!idx(a.idx)||seen.has(a.idx)||a.unit_present===false||a.unit_removed===true||a.connected!==true)continue;seen.add(a.idx);
  const slots=Array.from({length:4},(_,i)=>{const x=asArray(a.slots).find(z=>z&&z.idx===i); if(!x)return {idx:i,status:'unknown',empty:false,known:false,color:null,source:'unknown',material:'',brand:'',subtype:''};const reportedState=text(x.state)||'unknown';
   // 2.01 also emits empty for a missing default gate; only explicit gate zero confirms it.
   const state=reportedState==='empty'&&Object.prototype.hasOwnProperty.call(x,'raw')&&x.raw!==0?'unknown':reportedState;return {idx:i,status:state,empty:state==='empty',known:state!=='unknown'&&state!=='nosensor',color:color(x.color),source:text(x.source)||'unknown',identSource:text(x.ident_src),inventorySource:inventoryLabel(x.inventory_source),material:text(x.material),brand:text(x.brand),subtype:text(x.subtype),spoolId:typeof x.spool_id==="string"&&/^[1-9][0-9]{0,8}$/.test(x.spool_id)?x.spool_id:null,weight:number(x.weight??asObject(x.rfid_data).weight),spoolLabel:text(x.spool_label),assignedProfile:text(x.assigned_profile),externalProfile:x.external_profile===true,localAssignmentExists:x.local_assignment_exists===true,profileImportAvailable:x.profile_import_available===true}});
  const d=asObject(a.dryer),t=asObject(a.auto_dry).temp;
  units.push({idx:a.idx,name:text(a.unit_name),model:text(a.model)||text(a.kind),temp:number(a.temp),humidity:a.has_humidity===false?null:number(a.humidity_effective??a.humidity),status:text(a.status),hasDryer:a.has_dryer===true,dryer:{status:text(d.status)||'unknown',target:number(d.target_temp),remaining:number(d.remain_time),configured:Number.isInteger(t)&&t>=35&&t<=80?t:null},slots});
 } units.sort((a,b)=>a.idx-b.idx); const map=new Map(units.map((a,i)=>[a.idx,i]));
 const mode=raw.mode==='single'?'multi':['normal','multi','head'].includes(raw.mode)?raw.mode:'unknown';
 if(mode==='normal'&&units.length>1)return {ok:false,error:'Normal mode reports multiple ACEs. Open MultiACE controls to confirm the configured topology.'}; const hasHeadList=raw.ace_heads!==undefined; const explicitHeads=asArray(raw.ace_heads).filter(idx); const headAce=asObject(raw.head_ace); const configured=Array.from({length:4},()=>null);
 const headAssignments=hasHeadList?explicitHeads:(idx(raw.ace_head)?[raw.ace_head]:[]);
 if(mode==='head'){for(const h of headAssignments){const key=String(h),a=headAce[key],tool=asArray(raw.toolheads).find(t=>t&&t.idx===h);if(idx(a)&&map.has(a))configured[h]=map.get(a);
  // Legacy single-ACE Head snapshots supplied ace_head but no per-head assignment. Never replace an explicit physical ID or explicit unknown with another connected ACE.
  else if(!hasHeadList&&(raw.head_ace===undefined||raw.head_ace&&typeof raw.head_ace==='object'&&!Array.isArray(raw.head_ace)&&!Object.prototype.hasOwnProperty.call(headAce,key))&&tool&&tool.ace==null&&tool.slot==null&&tool.head_source_known!==true&&units.length===1&&headAssignments.length===1)configured[h]=0;}}

 if(mode==='head'&&configured.some((u,i)=>u!==null&&configured.indexOf(u)!==i))return {ok:false,error:'Ambiguous linked Head mapping. Use the full MultiACE screen.'};
 const heads=Array.from({length:4},(_,i)=>{const x=asArray(raw.toolheads).find(t=>t&&t.idx===i)||{};const extruderDetected=typeof x.filament_at_extruder==='boolean'?x.filament_at_extruder:null;
 const available=x.module_exist!==false,det=available&&(extruderDetected??(x.filament_detected===true)); const detKnown=available&&(extruderDetected!==null||typeof x.filament_detected==='boolean');const known=x.head_source_known===true&&idx(x.ace)&&idx(x.slot)&&map.has(x.ace)&&x.manual!==true&&x.feeder!==true&&x.load_failed!==true; const reported=known?[map.get(x.ace),x.slot]:null; const v=asObject(telemetry[i===0?'extruder':`extruder${i}`]);return {idx:i,present:!!asArray(raw.toolheads).find(t=>t&&t.idx===i),available,extruderDetected,aggregateDetected:x.filament_detected===true,detected:det,detectedKnown:detKnown,reported,active:det&&reported?reported:null,manual:x.manual===true,feeder:x.feeder===true,failed:x.load_failed===true,material:text(x.material),brand:text(x.brand),color:color(x.color),temperature:number(v.temperature),target:number(v.target),nozzle:number(v.nozzle_diameter)}});
 const normalDirect=(!Object.prototype.hasOwnProperty.call(raw,'normal_direct_verified')||raw.normal_direct_verified===true)&&mode==='normal'&&units.length===0&&Array.isArray(raw.ace_heads)&&raw.ace_heads.length===0&&raw.aces.every(a=>a&&a.connected===false)&&raw.toolheads.length===4&&new Set(raw.toolheads.filter(h=>h&&idx(h.idx)).map(h=>h.idx)).size===4&&raw.toolheads.every(h=>h&&h.ace==null&&h.slot==null&&h.head_source_known!==true);
 // Only actual external routing claims qualify; absence of an ACE alone does not prove a feeder.
 for(const h of heads){
  const x=asArray(raw.toolheads).find(t=>t&&t.idx===h.idx)||{};
  const namedAce=x.ace!=null||x.slot!=null||x.head_source_known===true;
  const headMapped=mode==='head'&&(headAssignments.includes(h.idx)||configured[h.idx]!==null);
  const configuredFeeder=asObject(raw.head_feeder)[String(h.idx)];
  const confirmed=mode==='multi'?h.manual:mode==='normal'?(units.length===0?normalDirect:h.manual):mode==='head'&&(configuredFeeder===true?x.feeder!==false:configuredFeeder===false?false:x.feeder===true||(x.feeder===undefined&&h.manual));
  const claimsDirect=mode==='multi'?h.manual:mode==='normal'?(units.length===0?normalDirect:h.manual):mode==='head'&&(h.manual||h.feeder||configuredFeeder===true);
  h.routeConflict=h.present&&claimsDirect&&(namedAce||headMapped||mode==='head'&&(configuredFeeder===false||configuredFeeder===true&&x.feeder===false));
  h.direct=h.present&&confirmed&&!h.routeConflict;
  if(h.routeConflict){h.reported=null;h.active=null;}

  // The managed firmware can synthesize aggregate detection for job resume. It is not proof of a direct filament path.
  if(h.direct){h.detectedKnown=h.available&&h.extruderDetected!==null;h.detected=h.available&&h.extruderDetected===true;}
  h.directState=!h.direct?null:h.failed?'Load failed':!h.detectedKnown?'Detection unknown':h.detected?'Filament detected':'Not detected';
  const record=x.direct_edit;
  h.directEdit=h.direct && h.available && !h.failed && record?.tool===h.idx && color(record.color) &&
    typeof record.material==='string' && record.material.length>0 && record.boot!=null &&
    Number.isInteger(record.generation) ? record : null;
  h.directDefaults=Object.fromEntries(Object.entries(asObject(x.direct_defaults)).filter(([name,pair])=>
    name.length && pair && typeof pair.brand==='string' && typeof pair.subtype==='string'));
  h.directActive=h.direct&&!h.failed&&h.detectedKnown&&h.detected;
 }
 const ps=asObject(telemetry.print_stats),info=asObject(ps.info),ds=asObject(telemetry.display_status);
 const preview=asObject(telemetry.print_thumbnail),thumbnail=preview.file===ps.filename&&typeof preview.data==='string'&&preview.data.length<=700000&&/^data:image\/png;base64,[A-Za-z0-9+/]+={0,2}$/.test(preview.data)?preview.data:null;
 const printerState=text(raw.printer_state)||'unknown', progress=number(ds.progress);
 const tool=['extruder','extruder1','extruder2','extruder3'].indexOf(telemetry.toolhead?.extruder);
 const selected=asArray(raw.toolheads).find(h=>h?.idx===tool);
 const route=heads[tool];
 const motionFreshMs=number(telemetry.motion_fresh_ms);
 const ace=telemetry.ace, sources=ace?.head_source, source=sources?.[tool];
 const routingReady=sources && typeof sources==='object' && !Array.isArray(sources) &&
   ace.swap_in_progress===false && ace.head_loading?.[tool]===false;
 const pair=Array.isArray(source)&&source.length===2?source:[source?.ace_index??source?.device,source?.slot];
 const samePath=route?.direct ? source===null : route?.active &&
   pair[0]===selected.ace && pair[1]===selected.slot &&
   (mode==='head' ? configured[tool]===route.active[0] : ['normal','multi'].includes(mode)&&tool===selected.slot);
 const usable=routingReady && samePath && route?.available && !route.failed && !route.routeConflict && route.extruderDetected===true &&
   ['load_finish','preload_finish','wait_insert'].includes(selected?.channel_state) && (route.directActive || route.active &&
     units[route.active[0]].slots[route.active[1]].known && !units[route.active[0]].slots[route.active[1]].empty);
 const printingTool=printerState==='printing' && ps.state==='printing' && raw.routing_stable===true &&
   telemetry.virtual_sdcard?.is_active===true && telemetry.pause_resume?.is_paused===false &&
   motionFreshMs>0 && motionFreshMs<=8000 && usable ? tool : null;
 return {ok:true,offlineManaged:raw.offline_managed===true,printingTool,motionFreshMs,units,mode,configured,heads,printerState,thumbnail,progress:progress===null?null:Math.min(1,Math.max(0,progress)),filename:text(ps.filename),currentLayer:number(info.current_layer),totalLayer:number(info.total_layer),duration:number(ps.print_duration)};
}
function canEdit(st,unitId,slot){if(!st?.ok||!['idle','ready','complete','standby'].includes(st.printerState.toLowerCase())||!idx(unitId)||!idx(slot))return false;const u=st.units.findIndex(x=>x.idx===unitId);if(u<0)return false;const sl=st.units[u].slots[slot];return !!sl&&sl.known&&!sl.empty&&!st.heads.some(h=>h.routeConflict||(h.reported&&h.reported[0]===u&&h.reported[1]===slot)||((h.detected||h.aggregateDetected)&&!h.reported&&!h.manual&&!h.feeder));}
const api={normalize:normalized,canEdit,slotIdentity,headMaterial}; if(typeof module==='object'&&module.exports) module.exports=api; else root.CanvasState=api;
})(typeof window==='object'?window:globalThis);
