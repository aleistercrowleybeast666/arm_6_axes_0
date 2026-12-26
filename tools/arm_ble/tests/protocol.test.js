'use strict';
const {test}=require('node:test');
const assert=require('node:assert/strict');
const {createHmac}=require('node:crypto');
const {readFileSync}=require('node:fs');
const {join}=require('node:path');
const p=require('../web/protocol.js');
const vectors=require('../../../tests/vectors/mechanical_baseline.json');

test('SRA v1.4 FK, TCP and model ID agree with the firmware fixtures',()=>{
  assert.equal(p.model.toString(16),vectors.model_id_hex);
  for (const v of Object.values(vectors.poses)) {
    const {tcp,joints}=p.geometry(v.q_rad.map(q=>q*180/Math.PI));
    [tcp,...joints].forEach((point,index)=>{
      const ref=[v.tcp_mm,...v.joint_origins_mm][index];
      point.forEach((x,i)=>assert.ok(Math.abs(x-ref[i])<0.001));
    });
  }
  assert.ok(p.allowed(p.prone) && p.allowed(p.ready));
  assert.ok(!p.allowed([0,101,15,0,0,0]));
  assert.ok(!p.allowed([0,-61,-55,0,0,0]));
  assert.ok(!p.allowed([0,0,0,0,NaN,0]));
});
test('joint segment guard checks both sides, narrow crossings and exact boundary',()=>{
  const q=(j2,j3)=>[0,j2,j3,0,0,0];
  for(const [a,b] of [[q(5,155),p.prone],[q(59.5,60.76),q(79.5,30.76)],
                        [q(-44.5,-75.76),q(-64.5,-45.76)]]){
    assert.ok(p.allowed(a) && p.allowed(b));
    assert.ok(!p.pathAllowed(a,b) && !p.pathAllowed(b,a));
  }
  assert.ok(p.pathAllowed(q(59.5,60.75),q(79.5,30.75)));
  assert.ok(p.pathAllowed(p.ready,p.prone));
  assert.ok(p.pathAllowed(p.prone,p.prone));
  assert.ok(!p.pathAllowed(null,p.prone));
});
test('20-byte command matches independent header, endianness and HMAC',async()=>{
  const nonce=Buffer.from('1112131415161718191a1b1c0102030464ba2544','hex');
  const key=await p.key('样机-2026');
  const command=await p.encode(key,nonce,0x1234,p.op.step,3,-0.5);
  const header=Buffer.from('010234120300ceff','hex');
  const digest=createHmac('sha256','样机-2026').update(nonce).update(header).digest();
  assert.deepEqual(Buffer.from(command),Buffer.concat([header,digest.subarray(0,12)]));
  // Keep the app and the simulated ESP worker on identical binary test vectors.
  const fixture=readFileSync(join(__dirname,'../../../tests/host/test_ble_service.c'),'utf8');
  const session=Buffer.from('0101010101010101010101010102030464ba2544','hex');
  const sampleKey=await p.key('test-key');
  for(const [name,seq,op,step] of [['claim',1,p.op.claim,0],['step',2,p.op.step,0.5],
                                  ['stop',3,p.op.stop,0],['next',4,p.op.step,0.5]]) {
    const declaration=fixture.split('uint8_t '+name+'[20]')[1];
    const bytes=declaration.slice(declaration.indexOf('{')+1,declaration.indexOf('}')).split(',').map(Number);
    assert.equal(bytes.length,20);
    assert.deepEqual(Array.from(await p.encode(sampleKey,session,seq,op,0,step)),bytes);
  }
  for(const [seq,op,axis,step] of [[0,1],[65536,4],[1,2,6,1],[1,2,0,2.1],[1,3,0,1],[1,5]])
    await assert.rejects(p.encode(key,nonce,seq,op,axis,step));
  await assert.rejects(p.encode(key,new Uint8Array(20),1,p.op.claim));
  nonce[16]=0;
  await assert.rejects(p.encode(key,nonce,1,p.op.claim));
});
test('lost telemetry cannot turn into a valid zero pose',()=>{
  const b=Buffer.alloc(20);
  b.set([1,127,3,0,1,2,0,114]);
  p.prone.forEach((q,i)=>b.writeInt16LE(q*100,8+2*i));
  const state=p.decode(b);
  assert.deepEqual(state.joints,p.prone);
  assert.ok(state.owned && state.execute && state.unlocked && state.window);
  assert.equal(state.ack,513);
  for(const flag of [1,4,64]){
    b[1]=127^flag;
    assert.equal(p.decode(b).joints,null);
  }
  assert.throws(()=>p.decode(b.subarray(1)));
  b[0]=2;
  assert.throws(()=>p.decode(b));
});
