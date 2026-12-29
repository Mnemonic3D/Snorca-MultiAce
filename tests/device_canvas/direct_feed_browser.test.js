'use strict';
const assert = require('node:assert/strict');
const path = require('node:path');
const {pathToFileURL} = require('node:url');
const {chromium} = require('playwright-core');

function directHead(tool) {
  const material='PLA', color='#111111';
  return {idx:tool, manual:true, feeder:true, filament_at_extruder:true, material, color,
    direct_defaults:{PLA:{brand:'Snapmaker',subtype:'Basic'},PETG:{brand:'Generic',subtype:'Basic'}},
    direct_edit:{tool,material,color,brand:'Snapmaker',subtype:'Basic',boot:'printer-a',generation:1,route:'direct'}};
}
async function main() {
  const browser=await chromium.launch({executablePath:process.env.CANVAS_BROWSER,headless:true});
  try {
    const page=await browser.newPage();
    const errors=[];
    page.on('pageerror',e=>errors.push(e.message));
    await page.addInitScript(()=>{
      window.actions=[];
      window.deviceCanvas={postMessage:message=>window.actions.push(JSON.parse(message))};
    });
    await page.goto(pathToFileURL(path.resolve(__dirname,'../../resources/web/device_canvas/index.html')).href);
    const state={mode:'multi',printer_state:'idle',aces:[{idx:0,connected:true,slots:[{idx:0,state:'ready',material:'PLA'}]}],
      toolheads:[directHead(0),directHead(1)],direct_materials:['PLA','PETG']};
    const update=()=>page.evaluate(raw=>window.snorcaUpdate(raw,{}),state);
    const side=tool=>page.locator('.side-spool[data-direct="'+tool+'"]');
    const form=page.locator('#direct-form'), material=page.locator('#direct-material'), color=page.locator('#direct-color');
    const save=page.locator('#direct-save'), result=page.locator('#direct-result');
    const writes=()=>page.evaluate(()=>window.actions.filter(a=>a.action==='edit-direct'));
    await update();
    assert.equal(await form.isVisible(),false);
    await side(0).click();
    assert.equal(await form.isVisible(),true);
    assert.match(await page.locator('#direct-warning').textContent(),/flow calibration \(K\) for T1/);
    assert.equal(await save.isEnabled(),false);
    await material.selectOption('PETG');
    await color.fill('#ab1234');
    await material.focus();
    // Connected 2.01 may report different idle labels while the same editable
    // stock record and its validated material choices remain unchanged.
    for (const phase of ['ready','standby','complete','idle']) {
      state.printer_state=phase;
      await update();
      assert.equal(await material.inputValue(),'PETG','draft must survive '+phase);
      assert.equal(await color.inputValue(),'#ab1234');
    }
    await update();
    assert.equal(await material.evaluate(el=>el===document.activeElement),true);
    assert.equal(await material.inputValue(),'PETG');
    assert.equal(await color.inputValue(),'#ab1234');
    assert.match(await page.locator('#direct-defaults').innerText(),/On save: Generic \/ Basic/);
    await save.click();
    await form.evaluate(el=>el.requestSubmit());
    assert.equal(await save.isEnabled(),false);
    assert.deepEqual(await writes(),[{action:'edit-direct',expected:state.toolheads[0].direct_edit,material:'PETG',color:'#ab1234',resolved:{brand:'Generic',subtype:'Basic'}}]);
    await page.evaluate(()=>window.snorcaDirectResult(false,'Printer rejected the change.'));
    assert.match(await result.textContent(),/rejected/);
    assert.equal(await save.isEnabled(),true);
    await save.click();
    await page.evaluate(()=>window.snorcaDirectResult(true,'Verified on printer.'));
    assert.equal(await save.isEnabled(),false);
    Object.assign(state.toolheads[0].direct_edit,{material:'PETG',color:'#AB1234',brand:'Generic',subtype:'Basic'});
    Object.assign(state.toolheads[0],{material:'PETG',color:'#AB1234'});
    await update();
    assert.equal(await result.textContent(),'Verified on printer.');
    assert.equal(await material.isEnabled(),true);
    assert.equal(await save.isEnabled(),false);
    await color.fill('#4488aa');
    assert.equal(await save.isEnabled(),true);
    await side(1).click();
    assert.equal(await material.inputValue(),'PLA');
    assert.equal(await color.inputValue(),'#111111');
    assert.equal(await result.textContent(),'');
    await material.selectOption('PETG');
    state.toolheads[1].direct_defaults.PETG.brand='Different';
    await update();
    assert.equal(await material.inputValue(),'PLA');
    await material.selectOption('PETG');
    assert.match(await page.locator('#direct-defaults').textContent(),/Different/);
    state.toolheads[1].direct_edit.boot='printer-b';
    await update();
    assert.equal(await material.inputValue(),'PLA');
    await color.fill('#102030');
    await save.click();
    await side(0).click();
    await page.evaluate(()=>window.snorcaDirectResult(false,'Old tool failure'));
    assert.equal(await result.textContent(),'');
    state.printer_state='printing';
    await update();
    assert.equal(await form.isVisible(),false);
    state.printer_state='idle';
    delete state.toolheads[0].direct_edit;
    await update();
    assert.equal(await form.isVisible(),false);
    await page.locator('.slot[data-u="0"][data-s="0"]').click();
    assert.equal(await page.locator('#label').isVisible(),true);
    assert.equal(await form.isVisible(),false);
    await page.evaluate(()=>window.snorcaUpdate({klippy:'disconnected'},{}));
    assert.equal(await form.isVisible(),false);
    assert.deepEqual(errors,[]);
    console.log('PASS: side feeder material and color, exact bridge message, no-op and duplicate guards, pending state, verified readback, rejected edits, stable polls/focus, tool, printer, capability, job, ACE selection and disconnect.');
  } finally {
    await browser.close();
  }
}
main().catch(error=>{console.error(error);process.exitCode=1});
