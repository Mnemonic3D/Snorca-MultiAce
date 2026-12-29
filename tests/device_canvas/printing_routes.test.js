'use strict';
const assert=require('node:assert/strict');
const path=require('node:path');
const {pathToFileURL}=require('node:url');
const {chromium}=require('playwright-core');
const tools=['extruder','extruder1','extruder2','extruder3'];
function scenario(tool,unit,slot,mode='head') {
 const aceId=unit??0, assigning=unit==null?(tool+1)%4:tool;
 const unitIds=mode==='multi'?[0,1,2,3]:[aceId];
 const heads=tools.map((_,idx)=>{
  const ace=idx===assigning?aceId:null;
  return {idx,ace,slot:ace===null?null:slot??0,manual:ace===null,feeder:ace===null,head_source_known:ace!==null,
   channel_state:'load_finish',module_exist:true,filament_at_extruder:true,filament_detected:true,material:'PLA',
   color:['#000000','#000000','#f4c032','#ffffff'][idx]};
 });
 const raw={mode,printer_state:'printing',routing_stable:true,ace_heads:[assigning],head_ace:{[assigning]:aceId},
  head_feeder:Object.fromEntries(heads.map(h=>[h.idx,h.feeder])),toolheads:heads,
  aces:unitIds.map(idx=>({idx,connected:true,slots:tools.map((_,idx)=>({idx,raw:1,state:'ready',material:'PLA',color:'#ffffff'}))}))};
 const tele={toolhead:{extruder:tools[tool]},motion_fresh_ms:8000,print_stats:{state:'printing'},virtual_sdcard:{is_active:true},
  pause_resume:{is_paused:false},ace:{swap_in_progress:false,head_loading:{0:false,1:false,2:false,3:false},
  head_source:{0:null,1:null,2:null,3:null,[assigning]:{ace_index:aceId,slot:heads[assigning].slot}}}};
 return {raw,tele};
}
async function main(){
 const browser=await chromium.launch({headless:true,executablePath:process.env.CANVAS_BROWSER});
 try{
  const page=await browser.newPage({viewport:{width:1440,height:900},reducedMotion:'no-preference'});
  await page.addInitScript(()=>window.deviceCanvas={postMessage(){}});
  await page.goto(pathToFileURL(path.resolve(__dirname,'../../resources/web/device_canvas/index.html')).href);
  const update=data=>page.evaluate(({raw,tele})=>{
   window.snorcaUpdate(raw,tele);
   const flows=[...document.querySelectorAll('#machine .flow')];
   return {tools:[...new Set(flows.map(p=>Number(p.dataset.route)))],
    inputs:flows.map(p=>p.previousElementSibling?.dataset.connected).filter(Boolean),
    loaded:[...new Set([...document.querySelectorAll('#machine .feed[data-route]')].map(p=>Number(p.dataset.route)))]};
  },data);
  for(const t of [0,1,2,3]){
   const r=await update(scenario(t,null));assert.deepEqual(r.tools,[t]);assert.equal(r.loaded.length,4);
   for(const unit of [0,1,2,3])for(const slot of [0,1,2,3]){
    const result=await update(scenario(t,unit,slot));assert.deepEqual(result.tools,[t]);
    assert.deepEqual(result.inputs,[`0:${slot}:${t}`]); // sparse ACE ID maps to first drawn unit
   }
   for(const unit of [0,1,2,3]){
    const result=await update(scenario(t,unit,t,'multi'));assert.deepEqual(result.tools,[t]);
    assert.deepEqual(result.inputs,[`${unit}:${t}:${t}`]);
   }
  }
  for(const phase of ['load_finish','preload_finish','wait_insert']){
   const sample=scenario(0,0,0);sample.raw.toolheads[0].channel_state=phase;
   assert.deepEqual((await update(sample)).tools,[0]);
  }
  const negatives=[
   ({raw})=>raw.printer_state='ready',({tele})=>tele.print_stats.state='paused',
   ({tele})=>tele.virtual_sdcard.is_active=false,({tele})=>tele.pause_resume.is_paused=true,
   ({tele})=>tele.toolhead.extruder='extruder0',({tele})=>delete tele.toolhead,
   ({raw})=>raw.routing_stable=false,({tele})=>tele.ace.swap_in_progress=true,
   ({tele})=>tele.ace.head_loading[0]=true,({tele})=>delete tele.ace.head_loading[0],
   ({tele})=>tele.ace.head_source[0]={ace_index:0,slot:1},({tele})=>delete tele.ace.head_source[0],
   ({raw})=>raw.toolheads[0].channel_state='loading',({raw})=>raw.toolheads[0].load_failed=true,
   ({raw})=>raw.toolheads[0].filament_at_extruder=false,({tele})=>tele.motion_fresh_ms=0,
   ({tele})=>delete tele.ace,({raw})=>raw.aces[0].slots[0]={idx:0,raw:0,state:'empty'}];
  for(const change of negatives){const s=scenario(0,0,0);change(s);assert.deepEqual((await update(s)).tools,[],String(change));}
  for(const mode of ['head','normal','multi'])for(const [outer,inner] of [[0,1],[3,2]]){
   const sample=scenario(outer,0,outer,mode);
   sample.tele.toolhead.extruder=tools[inner];
   for(const detected of [true,false]){
    sample.raw.toolheads[inner].filament_at_extruder=detected;
    assert.deepEqual((await update(sample)).tools,detected?[inner]:[]);
    const route=await page.locator(`#machine [data-side-route="${inner}"]`).evaluate(path=>{
     const end=path.getPointAtLength(path.getTotalLength());
     return {end:[end.x,end.y],standby:path.classList.contains('standby-feed'),
       crossing:path.previousElementSibling.classList.contains('feed-bg')};
    });
    assert.deepEqual(route,{end:[inner===1?468:532,286],standby:!detected,crossing:true});
    assert.equal(await page.locator('#machine text').filter({hasText:new RegExp(`^T${inner+1} SIDE$`)}).count(),0);
    assert.equal(await page.locator('#machine [data-combiner-output]').count(),0);
    const mirror=await page.evaluate(side=>{
     const lead=t=>document.querySelector(`#machine [data-side-route="${t}"]`);
     const path=t=>{
      const element=lead(t),length=element.getTotalLength();
      return {length,top:element.getBBox().y,points:Array.from({length:33},(_,i)=>{
       const p=element.getPointAtLength(length*i/32);return [p.x,p.y];
      })};
     };
     return {left:path(1),right:path(2),upperTop:lead(side===1?3:0).getBBox().y};
    },inner);
    assert.equal(mirror.left.top,mirror.right.top);
    assert.ok(mirror.upperTop-mirror.left.top>=11);
    assert.ok(Math.abs(mirror.left.length-mirror.right.length)<0.001);
    for(const [i,[x,y]] of mirror.left.points.entries()){
     const [rx,ry]=mirror.right.points[i];
     assert.ok(Math.abs(x+rx-1000)<0.001&&Math.abs(y-ry)<0.001);
    }
   }
  }
  console.log('PASS: matching continuous side-spool leads in Head, Normal and Multi; equal crest heights and lengths, reflected bends, matching endpoints and separate upper lanes.');
  const s=scenario(0,null);
  for(const rgb of ['#000000','#ffffff']){
   s.raw.toolheads[0].color=rgb;await update(s);
   const flow=page.locator('.flow[data-route="0"]').first(),frames=[];
   for(const time of [0,420]){
    const clip=await flow.evaluate((el,ms)=>{
     for(const a of document.getAnimations()){a.pause();a.currentTime=0}
     el.getAnimations()[0].currentTime=ms;
     const b=el.getBoundingClientRect();return {x:b.x-2,y:b.y-2,width:b.width+4,height:b.height+4};
    },time);
    frames.push(await page.screenshot({clip,animations:'allow'}));
   }
   assert.ok(!frames[0].equals(frames[1]),'Visible first-head motion on '+rgb);
  }
  s.tele.motion_fresh_ms=60;await update(s);
  await page.waitForFunction(()=>document.querySelectorAll('#machine .flow').length===0);
  assert.equal(await page.locator('.feed[data-route="0"]').count(),1);
  s.tele.motion_fresh_ms=8000;await update(s);await page.emulateMedia({reducedMotion:'reduce'});
  assert.equal(await page.locator('.flow').first().evaluate(el=>el.getAnimations().length),0);
  console.log('PASS: 4 direct tools, 64 Head mode tool/ACE/slot combinations, 16 Multi selections, 3 settled channel states, 18 negatives, black and white T0 pixels, expiry and reduced motion.');
 }finally{await browser.close()}
}
main().catch(error=>{console.error(error);process.exitCode=1});
