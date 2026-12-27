'use strict';
const ArmChain = (() => {
  const P=typeof module==='undefined'?ArmProtocol:require('./protocol.js');
  const model=P.model.toString(16), maxPoints=24;
  const limits=[[2.2,4.58],[1.8,2.45],[2.5,8],[4,15],[4,15],[5,20]];
  const point=(name,q,wait=400)=>({name,q:[...q],wait});
  const front=[0,55,50,0,-15,0];
  const templates=[
    {name:'左右巡回',points:[point('就绪',P.ready,300),point('向前',front),
      point('左转',[12,55,50,-8,-15,12]),point('右转',[-12,55,50,8,-15,-12]),
      point('回中',front),point('就绪',P.ready)]},
    {name:'前趴起落',points:[point('前趴',P.prone,300),point('就绪',P.ready),point('前趴',P.prone)]}
  ].map(p=>({...p,model,version:1}));
  templates.push({name:'前趴完整演示',model,version:1,points:[
    point('前趴',P.prone,300),...templates[0].points.map(p=>point(p.name,p.q)),point('前趴',P.prone)]});
  templates.push({name:'前趴完整演示 · 延长停留',model,version:1,
    points:templates[2].points.map((p,i)=>point(p.name,p.q,i>=3&&i<=5?1200:p.wait))});
  const presets=[point('就绪',P.ready),point('向前',front),point('前趴',P.prone)];
  function label(value) {
    if(typeof value!=='string' || !value.trim() || value.length>24 || /[\x00-\x1f]/.test(value))
      throw Error('名称须为 1 至 24 个字符');
    return value.trim();
  }
  function normalize(p) {
    if(!P.allowed(p?.q))throw Error('关节角度或桌面保护范围不允许');
    if(!p.q.every(v=>Math.abs(v*100-Math.round(v*100))<1e-7))throw Error('角度最多两位小数');
    if(!Number.isInteger(p.wait)||p.wait<0||p.wait>10000)throw Error('停留时间应在 0 至 10 秒之间');
    return point(label(p.name),p.q.map(v=>Math.round(v*100)/100),p.wait);
  }
  function parse(raw) {
    if(typeof raw!=='string'||raw.length>16384)throw Error('动作文件太大');
    let p;
    try {p=JSON.parse(raw);} catch {throw Error('请粘贴完整的动作 JSON');}
    if(p?.version!==1||p.model!==model)throw Error('动作格式或模型编号不匹配');
    if(!Array.isArray(p.points)||!p.points.length||p.points.length>maxPoints)
      throw Error('单条动作链可保存 1 至 '+maxPoints+' 个点');
    return {name:label(p.name),model,version:1,points:p.points.map(normalize)};
  }
  function duration(from,to) {
    // Same quintic law as Trajectory_Start at the fixed BLE speed of 10%.
    let seconds=0.35;
    limits.forEach(([v,a],i)=>{
      const d=Math.abs(from[i]-to[i])*Math.PI/180;
      seconds=Math.max(seconds,1.875*d/(0.1*v),Math.sqrt(5.7735026919*d/(0.1*a)));
    });
    return Math.round(seconds*1000);
  }
  function matches(actual,goal) {
    return P.allowed(actual) && P.allowed(goal) &&
      actual.every((v,i)=>Math.abs(Math.round(v*100)-Math.round(goal[i]*100))<=100);
  }
  function compile(plan) {
    const {name,points}=parse(JSON.stringify(plan));
    if(points.length<2)throw Error('请在起点后再添加一个点');
    let total=0;
    const steps=points.map(({name,q,wait},i)=>{
      const from=points[Math.max(0,i-1)].q;
      if(!P.pathAllowed(from,q))throw Error('第 '+i+' → '+(i+1)+' 点之间会触发桌面保护');
      const move=i?duration(from,q):0;
      const start=total;
      total+=move+wait;
      return {name,from,q,move,start,wait,end:total};
    });
    return {name,steps,total};
  }
  function sample(plan,time) {
    const index=plan.steps.findIndex(s=>time<s.end);
    if(index<0)return {index:plan.steps.length-1,q:plan.steps[plan.steps.length-1].q,done:true};
    const {q,from,move,start}=plan.steps[index];
    const u=move?Math.min(1,Math.max(0,(time-start)/move)):1;
    const k=u*u*u*(10+u*(-15+6*u));
    return {index,q:from.map((v,i)=>v+(q[i]-v)*k),done:false};
  }
  function trace(plan) {
    const trail=[];
    for(const step of plan.steps) {
      const count=Math.max(1,Math.ceil(step.move/80));
      for(let i=1;i<=count;i++) {
        const q=step.from.map((v,j)=>v+(step.q[j]-v)*i/count);
        trail.push({xyz:P.geometry(q).tcp,point:i===count});
      }
    }
    return trail;
  }
  // Reserve response/settling time for each move and a final window margin.
  function required(plan,index=0) {
    const s=plan.steps[index];
    return Math.ceil((plan.total-s.start+(plan.steps.length-Math.max(index,1))*2000+2000)/1000);
  }
  function checkPose(s,expected) {
    if(!matches(s.joints,expected))throw Error('起点偏差超过 1°，请检查六轴反馈');
  }
  function preflight(plan,s) {
    if(!s?.execute||!s.unlocked||!s.window||!s.joints||s.owned||![0,2,6].includes(s.state))
      throw Error('请先检查反馈并解锁控制');
    checkPose(s,plan.steps[0].q);
    if(!P.pathAllowed(s.joints,plan.steps[1].q))throw Error('实测起点到下一点的路径受限');
    if(s.seconds<required(plan))throw Error('需剩余授权 '+required(plan)+' 秒，请缩短动作或重新授权');
  }

  // Endpoint discrepancies use existing motor feedback. They cannot observe
  // mounting error, flex, backlash downstream of the encoder or TCP calibration.
  function measure(step,s,ms) {
    const expected=P.geometry(step.q).tcp,feedback=P.geometry(s.joints).tcp;
    const diff=feedback.map((x,i)=>x-expected[i]);
    const jointDelta=s.joints.map((x,i)=>Number((x-step.q[i]).toFixed(2)));
    return {name:step.name,elapsedMs:Math.round(ms),waitMs:step.wait,ack:s.ack,targetDeg:step.q,feedbackDeg:[...s.joints],
      deltaDeg:jointDelta,maxJointDeltaDeg:Math.max(...jointDelta.map(Math.abs)),
      fkDeltaMm:diff.map(x=>Number(x.toFixed(3))),fkDistanceMm:Number(Math.hypot(...diff).toFixed(3))};
  }

  // State advances only on a new GATT read. No queue of future writes or retries.
  class Runner {
    constructor(plan,s,now) {
      preflight(plan,s);
      this.plan=plan;
      this.started=now;
      this.report={model,plan:plan.name,source:'joint_feedback_fk',startedAt:new Date().toISOString(),
        expectedPoints:plan.steps.length,records:[measure(plan.steps[0],s,0)]};
      this.index=0;
      this.seq=s.ack;
      this.phase='wait';
      this.until=now+plan.steps[0].wait;
      this.paused=false;
    }
    tick(s,now,nextSeq) {
      if(!s?.execute||!s.unlocked||!s.window||!s.seconds||!P.allowed(s.joints)||s.state===7)
        throw Error('授权、反馈或主控状态异常');
      const cur=this.plan.steps[this.index];
      if(this.phase==='moving'){
        if(now>this.until)throw Error('本段到位超时');
        if(s.ack!==this.seq) {
          if(this.accepted||s.ack!==this.previousSeq)throw Error('回执序号不匹配');
          return;
        }
        this.accepted=true;
        if(s.error||s.result)throw Error(P.errors[s.error]||P.motionErrors[s.result]||'主控拒绝运动');
        if(s.owned && [3,6].includes(s.state))return;
        if(s.owned||s.state!==6)throw Error('主控未确认本段完成');
        this.report.records.push(measure(cur,s,now-this.started));
        if(!matches(s.joints,cur.q))throw Error('本段结束，反馈未到位');
        this.phase='wait';
        this.until=now+cur.wait;
        return;
      }
      if(this.phase!=='wait')return;
      if(s.ack!==this.seq||s.owned||![0,2,6].includes(s.state)||
         (this.index>0&&(s.state!==6||s.error||s.result)))throw Error('停留时设备状态变化');
      const record=this.report.records[this.index];
      if(!matches(s.joints,cur.q)) {
        record.holdFailure=measure(cur,s,now-this.started);
        throw Error('停留期间姿态偏差超过 1°');
      }
      if(now<this.until)return;
      // Preserve the first fresh read after the scheduled dwell. A pause
      // must not overwrite it or cause another motion command.
      if(!record.afterWait)record.afterWait=measure(cur,s,now-this.started);
      if(this.index+1===this.plan.steps.length){this.phase='done';return;}
      if(this.paused)return;
      const next=this.plan.steps[this.index+1];
      if(s.seconds<required(this.plan,this.index+1))throw Error('剩余授权时间不足');
      if(!P.pathAllowed(s.joints,next.q))throw Error('实际路径受限');
      this.index++;
      this.phase='moving';
      this.until=now+next.move+3500;
      this.previousSeq=this.seq;
      this.seq=nextSeq;
      this.accepted=false;
      return next;
    }
  }
  return {templates,presets,maxPoints,normalize,parse,duration,matches,compile,sample,trace,required,preflight,Runner};
})();
if(typeof module!=='undefined')module.exports=ArmChain;
