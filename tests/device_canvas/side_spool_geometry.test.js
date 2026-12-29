'use strict';
const assert=require('node:assert/strict'),fs=require('node:fs'),path=require('node:path'),vm=require('node:vm');
const CanvasState=require('../../resources/web/device_canvas/state.js');
const code=fs.readFileSync(path.join(__dirname,'../../resources/web/device_canvas/live-routes.part'),'utf8');
function render(mask,active){const heads=Array.from({length:4},(_,idx)=>({idx,present:true,detected:active,direct:!!(mask&(1<<idx)),directActive:active,material:'PETG',directState:active?'Filament detected':'Not detected',color:'#39aabb'}));const current={heads,configured:[null,null,null,null]};const note={};const context={CanvasState,current,count:0,mode:'normal',selectedDirect:null,S:'',physical:[],headx:[405,468,532,595],topY:162,printerY:286,f:[null,null,null,null],state:[],coords:[],window:{},$:()=>note,esc:s=>String(s),slotColour:()=> '#858984'};const initial=JSON.stringify(current);vm.createContext(context);vm.runInContext(code,context);assert.equal(JSON.stringify(current),initial);return context.S;}
for(let mask=0;mask<16;mask++)for(const active of [true,false]){const markup=render(mask,active);const spools=[...markup.matchAll(/<g class="side-spool[^>]*data-direct="(\d)"[^>]*>(.*?)<\/g>/g)];assert.deepEqual(spools.map(m=>+m[1]),[0,1,2,3].filter(i=>mask&(1<<i)));for(const m of spools){const i=+m[1],g=m[2],left=i<2;assert.match(g,new RegExp(`T${i+1} · SIDE FEED`));assert.doesNotMatch(g,/<circle|<ellipse|fill="var\(--panel\)"/);assert.match(g,new RegExp(`class="ring" x="${left?314:646}"`));assert.match(g,/width="40" height="116"/);if(active){assert.match(g,/width="32" height="96"/);assert.match(g,/fill="#39aabb"/);assert.match(g,/width="6" height="112"/);assert.doesNotMatch(g,/Not detected/);}else{assert.match(g,/Not detected/);assert.doesNotMatch(g,/fill="#39aabb"/);assert.match(g,/stroke-dasharray="5 4"/);}}}
for(let mask=0;mask<16;mask++)for(const active of [true,false]){
 const markup=render(mask,active);
 const leads=[...markup.matchAll(/<path class="feed [^"]*" d="([^"]*)" stroke="[^"]*" data-side-route="(\d)"/g)];
 assert.deepEqual(leads.map(m=>+m[2]),[0,1,2,3].filter(i=>mask&(1<<i)));
 for(const [,lead,tool] of leads){
  const x=[405,468,532,595][Number(tool)];
  assert.match(lead,new RegExp(`Q${x} \\d+ ${x} \\d+ V286$`));
 }
}
console.log('PASS: all 16 physical side-feeder subsets × detected/not detected; continuous leads, edge-on dimensions, state color, no spool faces/holes/cards, no phantom spools, no state mutation');
