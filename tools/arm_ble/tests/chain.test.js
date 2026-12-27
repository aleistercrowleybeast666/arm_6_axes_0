'use strict';
const {test}=require('node:test');
const assert=require('node:assert/strict');
const {readFileSync}=require('node:fs');
const {join}=require('node:path');
const A=require('../web/chain.js');
const P=require('../web/protocol.js');
const plan=A.compile(A.templates[0]);
function fresh(){return {joints:[...P.ready],owned:false,window:true,execute:true,unlocked:true,
  ack:1,state:0,seconds:115,error:0,result:0};}

test('Three ATT frames match the signed ESP worker vectors; malformed poses are never encoded',async()=>{
  const key=await P.key('test-key');
  const session=Buffer.from('0101010101010101010101010102030464ba2544','hex');
  const from=[0,35,0,0,0,0],to=[.5,35,0,0,0,0];
  const fixture=readFileSync(join(__dirname,'../../../tests/host/test_ble_service.c'),'utf8');
  const frames=await P.encodePoint(key,session,4,from,to);
  ['point_from','point_to','point_commit'].forEach((name,i)=>{
    const b=fixture.split('uint8_t '+name+'[20]')[1];
    assert.deepEqual([...frames[i]],b.slice(b.indexOf('{')+1,b.indexOf('}')).split(',').map(Number));
  });
  for(const [n,q] of [[65536,to],[0,to],[1,[1.001,...to.slice(1)]],[1,[NaN,...to.slice(1)]],[1,[]]])
    await assert.rejects(P.encodePoint(key,session,n,from,q));
  await assert.rejects(P.encode(key,session,1,P.op.point));
});
test('Presets reproduce the analytical quintic references and exactly reach each waypoint',()=>{
  for(const [i,p] of A.templates.entries()){
    const r=A.compile(p);
    assert.equal(r.total,[16712,24916,41328,43728][i]);
    for(const s of r.steps) {
      const q=A.sample(r,s.start+s.move).q;
      q.forEach((v,j)=>assert.ok(Math.abs(v-s.q[j])<1e-6));
      const mid=A.sample(r,s.start+s.move/2).q;
      mid.forEach((v,j)=>assert.ok(Math.abs(v-(s.from[j]+s.q[j])/2)<1e-6));
    }
    assert.ok(A.sample(r,r.total).done);
    assert.equal(A.trace(r).filter(v=>v.point).length,r.steps.length);
  }
});
test('Imports reject invalid models, bounds, malformed values, oversized chains and coupled crossings',()=>{
  const p=A.templates[0],first=p.points[0];
  for(const invalid of [{model:'00000000'},{version:2},{points:[]},{points:Array(25).fill(first)},
    {points:[{...first,q:[null,0,0,0,0,0]}]},{points:[{...first,q:[0,90,30,0,0,0]}]},
    {points:[{...first,wait:-1}]},{points:[{...first,wait:10001}]},{name:' '}])
    assert.throws(()=>A.parse(JSON.stringify({...p,...invalid})));
  const badPath={...p,points:[{...first,q:[0,5,155,0,0,0]},{...first,q:P.prone}]};
  assert.throws(()=>A.compile(badPath),/保护/);
  assert.equal(A.parse(JSON.stringify({...p,untrusted:'extra'})).untrusted,undefined);
});
test('Only issue the next move on a matching ACK, DONE state, measured pose, dwell and user resume',()=>{
  const s=fresh(),r=new A.Runner(plan,s,0);
  assert.equal(r.tick(s,299,2),undefined);
  assert.equal(r.tick(s,300,2),plan.steps[1]);
  assert.equal(r.tick(s,450,3),undefined);
  for(let i=1;i<plan.steps.length;i++){
    const step=plan.steps[i],seq=i+1;
    Object.assign(s,{owned:true,state:3,ack:seq});
    assert.equal(r.tick(s,step.start+500,seq+1),undefined);
    Object.assign(s,{state:6,owned:false,joints:step.q});
    assert.equal(r.tick(s,step.end-step.wait,seq+1),undefined);
    assert.equal(r.tick(s,step.end-1,seq+1),undefined);
    if(i===1){
      r.paused=true;assert.equal(r.tick(s,step.end,seq+1),undefined);
      r.paused=false;
    }
    assert.equal(r.tick(s,step.end,seq+1),plan.steps[i+1]);
  }
  assert.equal(r.phase,'done');
  assert.equal(r.report.records.length,6);
  assert.ok(r.report.records.every(p=>p.fkDistanceMm===0&&p.maxJointDeltaDeg===0));
  assert.ok(r.report.records.every(p=>p.afterWait.fkDistanceMm===0&&p.afterWait.elapsedMs-p.elapsedMs===p.waitMs));
  assert.equal(r.tick(s,30000,7),undefined);
});
test('Capture the first post-dwell sample and keep evidence if the joint drifts during pause',()=>{
  const s=fresh(),r=new A.Runner(plan,s,0);
  r.paused=true;
  s.joints[0]=.5;
  assert.equal(r.tick(s,330,2),undefined);
  const entry=r.report.records[0];
  assert.equal(entry.feedbackDeg[0],0);
  assert.equal(entry.afterWait.feedbackDeg[0],.5);
  assert.ok(entry.afterWait.fkDistanceMm>0);
  s.joints[0]=.2;
  assert.equal(r.tick(s,520,2),undefined);
  assert.equal(entry.afterWait.feedbackDeg[0],.5);
  s.joints[0]=1.01;
  assert.throws(()=>r.tick(s,710,2),/停留期间/);
  assert.equal(entry.holdFailure.feedbackDeg[0],1.01);
  assert.equal(r.index,0);
});
test('Abort on stale authorization, unknown sequence, fault, wrong end posture, timeout or change during dwell',()=>{
  for(const patch of [{seconds:2},{window:false},{unlocked:false},{owned:true},{state:7},{joints:P.prone}])
    assert.throws(()=>new A.Runner(plan,{...fresh(),...patch},0));
  for(const patch of [{seconds:0},{unlocked:false},{joints:null},{state:7},{owned:false,state:0},{error:12},
    {result:11},{ack:5},{joints:P.ready}]) {
    const s=fresh(),r=new A.Runner(plan,s,0);r.tick(s,300,2);
    assert.throws(()=>r.tick({...s,ack:2,state:6,joints:plan.steps[1].q,...patch},4000,3));
  }
  const s=fresh(),r=new A.Runner(plan,s,0);
  assert.throws(()=>r.tick({...s,joints:P.prone},300,2));
  r.tick(s,300,2);
  assert.throws(()=>r.tick(s,10000,3));
  assert.ok(A.matches([1,...P.ready.slice(1)],P.ready));
  assert.ok(!A.matches([1.01,...P.ready.slice(1)],P.ready));
});
