'use strict';
// Offline acceptance tests run against the actual packaged files, with no radio access.
const assert = require('node:assert/strict');
const path = require('node:path');
const fs = require('node:fs');
const {execFileSync} = require('node:child_process');
const {pathToFileURL} = require('node:url');
const {createHmac} = require('node:crypto');
const {test} = require('node:test');
const root = path.resolve(__dirname, '../../..'), dist=path.join(root,'build/arm-ble');
const {chromium} = require(path.join(dist,'qa/node_modules/playwright-core'));
const edge = process.env.ARM_BLE_BROWSER || 'C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe';
const apk = path.join(dist,'android/LinqiaoArmBLE-android.apk');
const desktop = path.join(dist,'windows/LinqiaoArmBLE/resources/app/web');
const mobile=path.join(dist,'qa/assets/web');
execFileSync('tar.exe',['-xf',apk,'-C',path.join(dist,'qa'),'assets/web']);
for (const name of fs.readdirSync(desktop)) {
  const packaged = fs.readFileSync(path.join(desktop,name));
  assert.ok(packaged.equals(fs.readFileSync(path.join(mobile,name))),name+' differs between Windows and Android');
  if (name==='mesh.js') execFileSync('python',['tools/arm_ble/build_mesh.py','--check',path.join(desktop,name)],{cwd:root});
  else assert.ok(packaged.equals(fs.readFileSync(path.join(__dirname,'../web',name))),name+' differs from source');
}

function fakeDevice({android}) {
  const uuid=n=>'0000a600-6c71-4172-6d36-72396600000'+n;
  let lost;
  const state=window.mock={legacy:false, flags:79, commands:[], seq:0, status:0, error:0};
  function read(n) {
    if(n===2) return new TextEncoder().encode(JSON.stringify({ble:state.legacy?0:1,chain:state.chain,id:'R9F-TEST',ssid:'LQ-R9F-TEST',ap:'192.168.4.1',stm:1}));
    if(n===4)return new Uint8Array([1,2,3,4,5,6,7,8,9,10,11,12,1,2,3,4,100,186,37,68]);
    if(n!==6)throw Error('Unexpected read');
    const bytes=new Uint8Array(20), data=new DataView(bytes.buffer);
    bytes.set([1,state.flags,state.status,0,state.seq&255,state.seq>>8,state.error,state.seconds??100]);
    (state.q || [0,3500,7500,0,-2000,0]).forEach((q,i)=>data.setInt16(8+i*2,q,true));
    return bytes;
  }
  async function write(bytes){
    state.commands.push(Array.from(bytes));
    if(bytes[1]===129||bytes[1]===130) {
      if(bytes[1]===129&&state.hold)await new Promise(resolve=>{state.release=resolve;});
      return;
    }
    state.seq=bytes[2]+bytes[3]*256;
    const point=bytes[1]===5,extra=point?state.commands.slice(-3,-1).flat():[];
    const valid=await window.validTag(Array.from(bytes),Array.from(read(4)),extra);
    state.error=valid?0:1;
    if (!valid)return;
    if(bytes[1]===1)state.flags|=16;
    else if(bytes[1]===4){
      if(state.stopLost){state.error=10;return;}
      state.flags&=~32;state.status=0;
    }
    else {
      state.flags|=32;state.status=3;
      if(point){
        const target=new DataView(Uint8Array.from(extra).buffer);
        state.finish=()=>{
          state.q=Array.from({length:6},(_,i)=>target.getInt16(24+i*2,true));
          state.flags&=~32;state.status=6;
        };
        if(state.auto)state.finish();
      }
    }
  }
  if(android) {
    window.AndroidBle={request:async(id,n,value)=>{
      if(n===0)return;
      if(n===5)await write(Uint8Array.from(atob(value),ch=>ch.charCodeAt(0)));
      const bytes=n===1||n===5?[]:read(n);
      window.armReply(id,'',btoa(String.fromCharCode(...bytes)));
    }};
    state.drop=()=>window.armDisconnected();
  } else {
    const list=[2,4,5,6].map(n=>({uuid:uuid(n),readValue:async()=>new DataView(read(n).buffer),
      writeValueWithResponse:async bytes=>{ if(n!==5)throw Error('Unexpected write');await write(bytes); }}));
    const device={addEventListener:(_,fn)=>{lost=fn;},gatt:{connected:true,disconnect:()=>{},
      connect:async()=>({getPrimaryService:async id=>{
        if(id!==uuid(1))throw Error('Service ID mismatch');
        return {getCharacteristics:async()=>list};
      }})}};
    Object.defineProperty(navigator,'bluetooth',{value:{requestDevice:async()=>device}});
    state.drop=()=>lost();
  }
}

for(const android of [false,true]) test(android?'Android bridge at 390px':'Windows Web Bluetooth at 1180px',async()=>{
  const browser=await chromium.launch({executablePath:edge,headless:true,args:['--enable-unsafe-swiftshader']});
  try{
    const page=await browser.newPage({viewport:android?{width:390,height:844}:{width:1180,height:850},hasTouch:android});
    const errors=[];
    page.on('pageerror',err=>errors.push(err.message));
    page.setDefaultTimeout(12000);
    await page.exposeFunction('validTag',(bytes,challenge,extra)=>{
      const tag=createHmac('sha256','test-key').update(Buffer.from(challenge)).update(Buffer.from(bytes.slice(0,8)))
        .update(Buffer.from(extra)).digest();
      return tag.subarray(0,12).equals(Buffer.from(bytes.slice(8)));
    });
    await page.addInitScript(fakeDevice,{android});
    await page.goto(pathToFileURL(path.join(android?mobile:desktop,'index.html')).href);
    const shot=async name=>page.screenshot({path:path.join(dist,'qa',(android?'phone-':'desktop-')+name+'.png'),fullPage:true});
    const wait=fn=>page.waitForFunction(fn);
    const writes=()=>page.evaluate(()=>window.mock.commands.length);
    const inc='.joint:first-child button:last-child';
    await wait(()=>document.body.dataset.mode==='offline');
    assert.equal(await page.locator('.joint button:disabled').count(),12);
    await page.click('#demo');
    await wait(()=>document.querySelector('#x').textContent==='571.1');
    assert.equal(await page.getAttribute('#arm','data-renderer'),'cad');
    await shot('demo');
    await page.click('#chainTab');
    assert.equal(await page.locator('.waypoint').count(),6);
    await shot('chain');
    await page.click('#labels');
    await page.click('#zoomIn');await page.click('#resetView');await page.click('#labels');
    await page.locator('.inspect').nth(2).click();
    assert.match(await page.textContent('#pose'),/非反馈/);
    await page.click('#actual');
    await page.click('#previewPlan');
    await wait(()=>document.querySelector('#pose').textContent.includes('预演'));
    assert.ok(await page.isDisabled('#jogTab'));
    await page.click('#stop');
    await page.click('#managePlan');await page.click('#newPlan');
    await page.click('#capture');await page.click('#addPoint');
    await page.locator('#preset button').nth(1).click();
    await page.fill('#dwell','0.2');
    await page.fill('#angles input:first-of-type >> nth=0','180');
    await page.click('#applyEdit');
    assert.match(await page.textContent('#editHint'),/关节/);
    await page.locator('#angles input').first().fill('-5');
    await page.click('#applyEdit');
    await page.locator('.edit').nth(1).click();await page.click('#duplicate');
    assert.equal(await page.locator('.waypoint').count(),3);
    await page.locator('.edit').nth(2).click();await page.click('#earlier');
    await page.locator('.edit').nth(1).click();await page.click('#removePoint');
    await page.click('#storePlan');await page.fill('#planName','测试存档');await page.click('#applyEdit');
    await page.click('#managePlan');
    const original=await page.inputValue('#json');
    assert.deepEqual(JSON.parse(original).points[1],{name:'向前',q:[-5,55,50,0,-15,0],wait:200});
    await page.fill('#json','{}');await page.click('#applyEdit');
    assert.match(await page.textContent('#editHint'),/模型/);
    await page.fill('#json',original);await page.click('#applyEdit');
    assert.equal(await page.locator('.waypoint').count(),2);
    assert.equal(await writes(),0);
    await page.reload();await page.click('#demo');await page.click('#chainTab');
    await page.selectOption('#library','4');
    assert.equal(await page.locator('.waypoint').count(),2);
    await page.click('#managePlan');await page.click('#deletePlan');await page.click('#accept');
    assert.equal(await page.locator('#library option').count(),4);
    await page.selectOption('#library','2');
    assert.equal(await page.locator('.waypoint').count(),8);
    assert.match(await page.textContent('#totals'),/41.3/);
    await page.selectOption('#library','3');
    assert.match(await page.textContent('#totals'),/43.7/);
    assert.match(await page.locator('.waypoint').nth(4).textContent(),/1.2 s/);
    await page.click('#previewPlan');
    await wait(()=>document.querySelector('#pose').textContent.includes('预演'));
    await page.click('#stop');
    await page.selectOption('#library','0');
    await page.click('#jogTab');
    await page.click(inc);
    await wait(()=>document.querySelector('.joint output').textContent==='0.50°');
    await page.click('#home');await page.click('#accept');await page.click('#stop');
    assert.equal(await writes(),0);
    await page.click('#demo');
    await page.evaluate(()=>window.mock.legacy=true);
    await page.click('#connect');
    await wait(()=>document.body.dataset.mode==='legacy');
    assert.equal(await page.locator('.joint button:enabled').count(),0);
    await page.click('#connect');
    await page.evaluate(()=>window.mock.legacy=false);
    await page.click('#connect');
    await wait(()=>document.querySelector('#unlock').textContent.includes('密码'));
    const unlock=async password=>{
      await page.click('#unlock');
      await page.fill('#pass',password);
      assert.ok(await page.isDisabled('#accept'));
      await page.check('#check');await page.click('#accept');
    };
    await unlock('bad-key');
    await wait(()=>document.querySelector('#notice').textContent.includes('校验失败'));
    assert.equal(await page.locator('.joint button:enabled').count(),0);
    await unlock('test-key');
    await wait(()=>!document.querySelector('.joint button').disabled);
    await page.click('#chainTab');
    assert.ok(await page.isDisabled('#playPlan'));
    assert.match(await page.textContent('#runHint'),/ESP32/);
    await page.click('#jogTab');
    await shot('connected');
    await page.click('[data-step="2"]');
    await page.click(inc);
    await wait(()=>document.querySelector('#state').textContent==='运动中');
    assert.ok(await page.isDisabled(inc));
    assert.ok(await page.isDisabled('#detail'));
    assert.ok(await page.evaluate(()=>['stop','notice'].every(id=>{
      const box=document.getElementById(id).getBoundingClientRect();
      return box.bottom<=innerHeight && box.top>=0;
    })));
    assert.equal(await page.evaluate(()=>window.mock.commands[2][6]),200);
    await page.click('#stop');
    await wait(()=>document.querySelector('#notice').textContent.includes('确认停止'));
    await page.click('#home');await page.click('#closeDialog');
    assert.equal(await writes(),4);
    await page.evaluate(()=>window.mock.q=[0,500,15500,0,-7000,0]);
    await wait(()=>!document.querySelector('#guard').hidden);
    assert.ok(await page.isDisabled('#home'));
    assert.equal(await writes(),4);
    await page.evaluate(()=>window.mock.q=null);
    await wait(()=>!document.querySelector('#home').disabled);
    await page.evaluate(()=>window.mock.flags=65);
    await wait(()=>document.querySelector('#x').textContent==='—');
    assert.ok(await page.isDisabled(inc));
    await page.evaluate(()=>window.mock.flags=15);
    await wait(()=>document.querySelector('#state').textContent==='机型不符');
    assert.ok(await page.isDisabled('#unlock'));
    await page.evaluate(()=>window.mock.flags=79);
    await wait(()=>!document.querySelector('#unlock').disabled);
    await unlock('test-key');
    await wait(()=>!document.querySelector('#home').disabled);
    await page.click('#home');await page.click('#accept');
    await wait(()=>document.querySelector('#state').textContent==='运动中');
    await page.evaluate(()=>window.mock.stopLost=true);
    await page.click('#stop');
    await wait(()=>document.querySelector('#notice').textContent.includes('停止未确认'));
    assert.ok(await page.isDisabled(inc));
    await page.evaluate(()=>window.mock.drop());
    await wait(()=>document.body.dataset.mode==='offline');
    assert.match(await page.textContent('#notice'),/未确认/);
    const count=await writes();
    await page.click('#connect');
    await wait(()=>document.body.dataset.mode==='device');
    assert.equal(await writes(),count);
    assert.ok(await page.isDisabled(inc));
    await page.click('#connect');
    await page.evaluate(()=>Object.assign(window.mock,{flags:79,status:0,seq:0,error:0,chain:1,commands:[],stopLost:false}));
    await page.click('#connect');await page.click('#chainTab');
    await wait(()=>document.querySelector('#unlock').textContent.includes('密码'));
    await unlock('test-key');
    const ready=()=>wait(()=>!document.querySelector('#playPlan').disabled);
    const launch=async()=>{await ready();await page.click('#playPlan');await page.click('#accept');};
    await ready();
    await page.evaluate(()=>window.mock.seconds=5);
    await wait(()=>document.querySelector('#runHint').textContent.includes('授权'));
    assert.ok(await page.isDisabled('#playPlan'));
    await page.evaluate(()=>{window.mock.seconds=99;window.mock.q=[101,3500,7500,0,-2000,0];});
    await wait(()=>document.querySelector('#runHint').textContent.includes('起点偏差'));
    assert.ok(await page.isDisabled('#playPlan'));
    await page.evaluate(()=>{window.mock.q=null;window.mock.hold=true;});
    await launch();
    await wait(()=>!!window.mock.release);
    await page.evaluate(()=>{document.getElementById('stop').click();window.mock.release();window.mock.hold=false;});
    await wait(()=>document.querySelector('#notice').textContent.includes('确认停止'));
    assert.deepEqual(await page.evaluate(()=>window.mock.commands.map(b=>b[1])),[1,129,4]);
    await launch();
    await wait(()=>window.mock.status===3);
    await page.click('#pausePlan');
    await page.evaluate(()=>window.mock.finish());
    await page.waitForTimeout(1050);
    assert.equal(await writes(),6);
    await page.click('#stop');
    assert.match(await page.textContent('#notice'),/已取消/);
    await page.evaluate(()=>{window.mock.q=null;window.mock.auto=true;});
    await launch();
    await wait(()=>document.querySelector('#notice').textContent.includes('动作链已完成'));
    await page.click('#managePlan');await page.click('#showReport');
    const report=JSON.parse(await page.inputValue('#report'));
    assert.equal(report.records.length,6);
    assert.ok(report.records.every(p=>!p.fkDistanceMm && p.afterWait.fkDistanceMm===0 &&
      p.afterWait.elapsedMs-p.elapsedMs>=p.waitMs));
    await page.click('#accept');
    const sent=await page.evaluate(()=>window.mock.commands.slice(6));
    assert.equal(sent.length,15);
    for(let i=0;i<15;i+=3){
      assert.deepEqual(sent.slice(i,i+3).map(f=>f[1]),[129,130,5]);
      assert.ok(sent.slice(i,i+3).every(f=>f[2]===sent[i][2]&&f[3]===sent[i][3]));
      if(i)assert.deepEqual(sent[i].slice(4),sent[i-2].slice(4));
    }
    await page.evaluate(()=>window.mock.auto=false);
    await launch();await wait(()=>window.mock.status===3);
    await page.click('#stop');
    await wait(()=>document.querySelector('#notice').textContent.includes('确认停止'));
    assert.equal(await writes(),25);
    await launch();await wait(()=>window.mock.status===3);
    await page.evaluate(()=>window.mock.drop());
    await wait(()=>document.body.dataset.mode==='offline');
    await page.waitForTimeout(720);
    assert.equal(await writes(),28);
    await page.click('#demo');
    for (const width of [320,360,390,768,901,1160]){
      await page.setViewportSize({width,height:760});
      assert.ok(await page.evaluate(()=>document.documentElement.scrollWidth<=innerWidth),'Overflow at '+width);
      await page.click('#jogTab');
      assert.ok(await page.evaluate(()=>document.documentElement.scrollWidth<=innerWidth),'Jog overflow at '+width);
      await page.click('#chainTab');
    }
    assert.deepEqual(errors,[]);
  } finally {await browser.close();}
});
