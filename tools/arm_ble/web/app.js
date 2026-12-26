'use strict';
(() => {
  const P = ArmProtocol, $ = id => document.getElementById(id);
  const rows = [];
  let mode = 'offline', step = 0.5, view = 0, client = null, sample = null, demoMove = null;
  let dialogAction = null, modal = '', lastDraw = '';
  function notice(message, error=false) {
    $('notice').textContent = message;
    $('notice').parentElement.classList.toggle('error',error);
  }
  function dismiss(cancel=true) {
    if (cancel && modal === 'choose') window.armDesktop?.select('');
    $('dialog').close();
    $('pass').value=''; $('check').checked=false;
    modal=''; dialogAction=null;
  }
  function show(kind, title, description, button='知道了', action=null) {
    if (modal) dismiss();
    modal=kind;
    dialogAction=action;
    $('title').textContent=title;
    $('description').textContent=description;
    $('credentials').hidden=kind!=='claim';
    $('devices').replaceChildren();
    $('accept').textContent=button;
    $('accept').disabled=kind==='claim';
    $('dialog').showModal();
  }
  $('closeDialog').onclick=()=>dismiss();
  $('dialog').oncancel=e=>{e.preventDefault();dismiss();};
  $('check').onchange=()=>{ $('accept').disabled=!$('check').checked; };
  $('accept').onclick=()=>{
    const run=dialogAction, password=$('pass').value;
    dismiss();
    if (run) run(password);
  };
  window.armDesktop?.onDevices(list=>{
    if (mode !== 'connecting') return;
    if (modal !== 'choose') show('choose','选择机械臂','正在查找附近的 LQ- 设备…','取消');
    $('description').textContent=list.length ? '核对机身编号后选择设备。' : '正在查找附近的 LQ- 设备…';
    $('devices').replaceChildren(...list.map(item=>{
      const button=document.createElement('button');
      button.textContent=item.deviceName;
      button.onclick=()=>{dismiss(false);window.armDesktop.select(item.deviceId);};
      return button;
    }));
  });

  function drawMeter(canvas, value, [lo,hi]) {
    const ctx=canvas.getContext('2d');
    const width=canvas.width, pct=v=>Math.min(width-7,Math.max(7,(v-lo)/(hi-lo)*width));
    ctx.clearRect(0,0,width,24);
    ctx.fillStyle='#e1eae8';ctx.fillRect(0,9,width,6);
    ctx.fillStyle='#96ada9';ctx.fillRect(pct(0)-1,5,2,14);
    if (value==null) return;
    ctx.fillStyle=value<lo||value>hi?'#ba3935':'#088575';
    ctx.fillRect(pct(0),9,pct(value)-pct(0),6);
    ctx.beginPath();ctx.arc(pct(value),12,7,0,Math.PI*2);ctx.fill();
  }
  function target(axis,delta) {
    const q=sample.joints.slice();
    q[axis]=Math.round((q[axis]+delta)*100)/100;
    return q;
  }
  function canMove() {
    if (mode==='demo') return !demoMove;
    return mode==='device' && !!client.auth && !client.pending && sample?.unlocked &&
      sample.execute && sample.seconds>1 && !sample.owned && [0,2,6].includes(sample.state) &&
      performance.now()-client.seen<550 && P.allowed(sample.joints);
  }
  function render() {
    const demo=mode==='demo', live=mode==='device', busy=mode==='connecting';
    document.body.dataset.mode=mode;
    $('demo').hidden=!!client;
    $('demo').textContent=demo?'退出演示':'离线演示';
    $('connectText').textContent=busy?'取消连接':client?'断开连接':'连接蓝牙';
    $('connect').disabled=!!demoMove;
    $('device').textContent=demo?'离线演示':busy?'正在连接…':client?.info?.ssid||'尚未连接';
    $('state').textContent=demo?(demoMove?'模拟运动':'无硬件'):mode==='legacy'?'旧版固件':
      !live?'待机':!sample?.online?'主控离线':!sample.match?'机型不符':
      sample.state===7?'主控故障':!sample.execute?'只读':P.states[sample.state];
    $('detail').textContent=client?.info?'设备信息 ↗':'连接说明 ↗';
    $('detail').disabled=!!(busy || sample?.owned || client?.pending || demoMove);
    const q=sample?.joints;
    $('pose').textContent=demo?'模拟姿态':q?'反馈姿态':'姿态示意';
    const redraw=JSON.stringify([q,view]);
    if (redraw!==lastDraw) {
      ArmPreview.set(q,view);
      const tcp=q && P.geometry(q).tcp;
      ['x','y','z'].forEach((id,i)=>{ $(id).textContent=tcp?tcp[i].toFixed(1):'—'; });
      lastDraw=redraw;
    }
    const enabled=canMove();
    rows.forEach(({value,meter,minus,plus},i)=>{
      value.textContent=q?q[i].toFixed(2)+'°':'—';
      drawMeter(meter,q?.[i],P.limits[i]);
      minus.disabled=!enabled||!P.pathAllowed(q,target(i,-step));
      plus.disabled=!enabled||!P.pathAllowed(q,target(i,step));
    });
    const blocked=P.allowed(q) && !P.pathAllowed(q,P.prone);
    $('guard').hidden=!blocked;
    $('home').textContent=blocked?'回位受限':'回初始位';
    $('home').disabled=!enabled||blocked;
    $('unlock').textContent=demo?'模拟就绪位':!live?'连接设备后解锁':
      sample?.unlocked && client.auth?'已解锁 · '+sample.seconds+' s':
      !sample?.online?'等待主控':!sample.match?'模型不符':!sample.execute?'只读监测':
      !q?'等待反馈':sample.window?'输入密码解锁':'短按 SW2 后解锁';
    $('unlock').disabled=demo?!!demoMove:!live || !sample?.execute || !q || !!client.pending ||
      !!sample.owned || !!(sample.unlocked && client.auth) || ![0,2,6].includes(sample.state);
    $('stop').disabled=demo?!demoMove:!live || !client.auth ||
      (!sample?.owned && !client.pending?.motion) || client.pending?.action===P.op.stop;
    if (live && sample?.state===7)
      notice('主控故障 · '+(P.motionErrors[sample.result]||'检查驱动器')+'。请先确认支撑和实体急停。',true);
  }

  for (let i=0;i<6;i++) {
    const row=document.createElement('div');row.className='joint';
    row.innerHTML='<b>J'+(i+1)+'</b><canvas class="meter" width="220" height="24"></canvas>'+
      '<output>—</output><button disabled>−</button><button disabled>+</button>';
    const [label,meter,value,minus,plus]=row.children;
    label.title=P.limits[i].join('° 至 ')+'°';
    minus.setAttribute('aria-label','J'+(i+1)+' 减少角度');
    plus.setAttribute('aria-label','J'+(i+1)+' 增加角度');
    minus.onclick=()=>move(i,-step);
    plus.onclick=()=>move(i,step);
    $('joints').append(row);rows.push({value,meter,minus,plus});
  }
  for (const id of ['steps','views']) {
    $(id).onclick=e=>{
      if (e.target.tagName!=='BUTTON') return;
      for (const b of $(id).children) b.setAttribute('aria-pressed',String(b===e.target));
      if (id==='steps') step=Number(e.target.dataset.step);
      else view=Number(e.target.dataset.view);
      render();
    };
  }

  function disconnect(message='连接已关闭，重新连接后仅查看状态。', error=false) {
    const old=client;
    const uncertain=!!sample?.owned || !!old?.pending?.motion || old?.pending?.action===P.op.stop;
    client=null; sample=null; mode='offline';demoMove=null;
    if (modal) dismiss();
    old?.transport.close();
    notice(uncertain?'蓝牙已断开，停止未确认。请立即核对实物状态和实体急停。':message, error||uncertain);
    render();
  }
  function enqueue(c,task,timeout=1800) {
    const next=c.tail.then(async()=>{
      if (client!==c) throw Error('连接已失效');
      let timer;
      try {
        return await Promise.race([task(),new Promise((_,reject)=>{
          timer=setTimeout(()=>reject(Error('蓝牙响应超时')),timeout);
        })]);
      } finally {clearTimeout(timer);}
    });
    c.tail=next.catch(()=>{});
    return next;
  }
  async function connect() {
    sample=null;mode='connecting';
    const c=client={seq:0,tail:Promise.resolve(),seen:0};
    c.transport=ArmTransport.create(()=>{if(client===c)disconnect('设备已断开，请检查距离和供电。',true);});
    notice('请选择与机身名称一致的设备。');render();
    try {
      // requestDevice must run inside the original user activation.
      const opening=c.transport.connect();
      await enqueue(c,()=>opening,45000);
      const bytes=await enqueue(c,()=>c.transport.read(2),4000);
      if(client!==c)return;
      c.info=JSON.parse(new TextDecoder().decode(bytes));
      if (typeof c.info?.ssid!=='string' || !c.info.ssid.startsWith('LQ-')) throw Error('无法识别设备信息');
      if(c.info.ble!==1){
        mode='legacy';
        notice('此固件仅支持蓝牙查看设备信息与配网。请升级配套 ESP32 固件后再控制。');
        render();return;
      }
      mode='device';
      notice('已连接。请先核对六轴反馈，点动前短按机身 SW2。');
      render();poll(c);
    } catch(error) {
      if(client===c) disconnect(error.name==='NotFoundError'?'未选择设备。':'连接失败 · '+error.message,true);
    }
  }
  async function poll(c) {
    if(client!==c || mode!=='device')return;
    try {
      const bytes=await enqueue(c,()=>c.transport.read(6));
      if(client!==c)return;
      const prev=sample;
      sample=P.decode(bytes);
      c.seen=performance.now();
      const request=c.pending;
      if (request && sample.ack===request.seq) {
        c.pending=null;
        if(sample.error){
          if(request.action===P.op.claim)c.auth=null;
          notice(P.errors[sample.error]||'操作被拒绝',true);
        } else if(request.action===P.op.claim) {
          if (!sample.unlocked) {c.auth=null;notice('解锁未确认，请重新检查设备。',true);}
          else notice('已解锁。每次点击只移动一步，断线后需重新授权。');
        } else if(request.action===P.op.stop) {
          const confirmed=sample.online && !sample.owned && [0,2,6].includes(sample.state);
          notice(confirmed?'主控已确认停止。':'停止未确认，请核对实物状态。',!confirmed);
        } else notice('主控已接收指令，等待运动完成。');
      } else if (request && c.seen-request.time>3200) {
        return disconnect('指令未确认，已断开且不会重发。',true);
      } else if (!request && prev?.owned && !sample.owned) {
        const done=sample.online && sample.state===6 && !sample.result && !sample.error;
        notice(done?'本次运动已完成。':P.errors[sample.error]||'运动结束，请核对实际位置。',!done);
      } else if (!request && prev?.unlocked && !sample.unlocked) {
        notice('控制已锁定，请核对设备状态后重新授权。',true);
      }
      if(!sample.unlocked && !sample.owned && !c.pending){c.auth=null;c.key=null;c.challenge=null;}
      if(!sample.online && prev?.online)notice('主控连接中断，已禁止运动。',true);
      if(sample.online && !sample.match)notice('机型不符。当前仅支持 SRA 1.4（4425BA64）。',true);
      if(sample.online && sample.match && !sample.execute && sample.state!==7)
        notice('只读监测中。请核对固件、六轴反馈和驱动许可。');
      if(sample.online && sample.execute && sample.joints && !P.allowed(sample.joints))
        notice('反馈超出软限位或桌面保护范围，已禁用点动。',true);
      render();
      setTimeout(()=>poll(c),160);
    } catch(error) { if(client===c)disconnect('状态读取失败 · '+error.message,true); }
  }
  async function send(action,axis=0,delta=0,password) {
    const c=client;
    if(!c||mode!=='device'||(c.pending && action!==P.op.stop))return;
    if(action!==P.op.claim && !c.auth)return;
    const r=c.pending={action,seq:++c.seq,time:performance.now(),motion:[P.op.step,P.op.prone].includes(action)};
    notice(action===P.op.stop?'正在请求停止…':'正在等待主控确认…');render();
    try {
      if(action===P.op.claim) {
        c.key=await P.key(password);
        c.challenge=P.session(await enqueue(c,()=>c.transport.read(4)));
        c.auth=true;
      }
      const bytes=await P.encode(c.key,c.challenge,r.seq,action,axis,delta);
      if(client!==c || c.pending!==r) return;
      await enqueue(c,async()=>{
        if (c.pending!==r) return;
        if (r.motion && (performance.now()-r.time>450 || !sample?.unlocked || !sample?.execute))
          throw Error('状态过期，未下发运动');
        await c.transport.write(bytes);
      });
    } catch(error) {
      if(client!==c||c.pending!==r)return;
      if(action===P.op.claim) {
        c.auth=null;c.pending=null;notice(error.message,true);render();
      } else disconnect('操作未确认 · '+error.message,true);
    }
  }
  function animate(goal) {
    const current=sample.joints.slice();
    const id=demoMove={},start=performance.now();
    const duration=Math.max(500,Math.min(2600,Math.max(...goal.map((v,i)=>Math.abs(v-current[i])))*42));
    function frame(now) {
      if(demoMove!==id) return;
      const t=Math.min(1,(now-start)/duration), k=t*t*t*(10-15*t+6*t*t);
      sample.joints=current.map((v,i)=>v+(goal[i]-v)*k);
      if(t<1)requestAnimationFrame(frame);
      else {demoMove=null;sample.joints=goal.slice();notice('演示完成，未向硬件发送指令。');}
      render();
    }
    notice('正在模拟运动，不连接实体设备。');render();requestAnimationFrame(frame);
  }
  function move(axis,delta) {
    if(!canMove()||!P.pathAllowed(sample.joints,target(axis,delta)))return;
    if(mode==='demo') animate(target(axis,delta));
    else send(P.op.step,axis,delta);
  }
  $('demo').onclick=()=>{
    if(client)return;
    if(mode==='demo') return disconnect('已退出演示。');
    mode='demo';sample={joints:P.ready.slice()};
    notice('离线演示使用模拟角度，所有操作均不连接硬件。');render();
  };
  $('connect').onclick=()=>client?disconnect():connect();
  $('detail').onclick=()=>{
    const info=client?.info;
    show('info', info?'设备信息':'连接说明',info?
      '设备编号　'+info.id+'\n直连热点　'+info.ssid+'\n热点地址　'+info.ap+'\n局域网　'+(info.ip||'未联网')+
      '\n蓝牙协议　'+(info.ble===1?'遥控 v1':'仅设备信息与配网')+'\n主控　'+(sample?sample.online?'在线':'未确认':info.stm?'连接时在线':'连接时离线')+
      '\n\n请在独立测试网络中进行 Wi-Fi 维护。':
      '1　打开蓝牙，选择对应的 LQ- 设备。无需加入热点。\n2　先核对实物与反馈角度。设备按上电姿态建立参考，画面不能证明实际零位正确。\n3　短按 SW2 后输入设备密码。长按 3 秒会重置网络。\n4　每次点动仅走一步。切到后台将断开连接。');
  };
  $('unlock').onclick=()=>{
    if(mode==='demo') return animate(P.ready);
    if(!sample?.window)return notice('请先短按并松开 SW2。长按 3 秒会重置网络。');
    show('claim','解锁点动','核对 '+client.info.ssid+'。本次授权将在按键后 120 秒内有效，重连需重新授权。',
      '解锁本次连接',password=>send(P.op.claim,0,0,password));
  };
  $('home').onclick=()=>{
    if(!canMove() || !P.pathAllowed(sample.joints,P.prone))return;
    show('prone','回到前趴初始位？','六个关节将一起运动到前趴参考位。\n目标角度　0° / 100.5° / 12° / 0° / −22.5° / 0°\n请确认上电参考、整段路径和台面间隙。','确认回初始位',()=>{
      if(canMove() && P.pathAllowed(sample.joints,P.prone))
        mode==='demo'?animate(P.prone):send(P.op.prone);
      else notice('回位条件已变化，未下发运动。请重新检查反馈和路径。',true);
    });
  };
  $('stop').onclick=()=>{
    if(mode==='demo'){demoMove=null;notice('已停止模拟运动。');render();}
    else send(P.op.stop);
  };
  document.addEventListener('visibilitychange',()=>{if(document.hidden && client)disconnect('已切到后台，控制已断开。');});
  window.addEventListener('pagehide',()=>{if(client)disconnect();});
  setInterval(()=>{ if (mode==='device' && client.seen && performance.now()-client.seen>900)
    disconnect('蓝牙状态过期，已断开。',true); },250);
  render();
})();
