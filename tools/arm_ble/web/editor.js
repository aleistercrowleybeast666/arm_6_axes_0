'use strict';
const ArmEditor = (() => {
  const $=id=>document.getElementById(id), A=ArmChain, P=ArmProtocol;
  const copy=p=>A.parse(JSON.stringify(p));
  const key='arm-r9f.library.4425ba64.v1';
  function create({render,notice,show,getPose}) {
    let saved=[],slot=0,draft=copy(A.templates[0]),dirty=false,selected=-1;
    let plan=null,trail=[],problem='',active=-1,editIndex,locked=false,report=null;
    const inputs=[];
    const buttons=['library','storePlan','managePlan','addPoint','capture'];
    try {
      const entries=JSON.parse(localStorage.getItem(key)||'[]');
      if(!Array.isArray(entries)||entries.length>32)throw Error();
      saved=entries.map(copy);
    } catch { notice('无法读取本地动作库，仍可用 JSON 传递动作。',true); }
    const catalog=()=>[...A.templates,...saved];
    function persist(entries) {
      if(entries.length>32)throw Error('本地最多保存 32 条动作链');
      try { localStorage.setItem(key,JSON.stringify(entries)); }
      catch { throw Error('本机存储不可用，请从管理中复制 JSON'); }
      saved=entries;
    }
    function refreshList() {
      const options=catalog().map((p,i)=>new Option((i<A.templates.length?'示例 · ':'')+p.name,String(i)));
      if(dirty)options.push(new Option('草稿 · '+draft.name,'-1'));
      $('library').replaceChildren(...options);
      $('library').value=String(dirty?-1:slot);
    }
    function refresh() {
      selected=-1;active=-1;plan=null;trail=[];problem='';
      try {plan=A.compile(draft);trail=A.trace(plan);} catch(e) {problem=e.message;}
      refreshList();
      $('totals').textContent=draft.points.length+' 点'+(plan?' · 约 '+(plan.total/1000).toFixed(1)+' 秒':'');
      $('points').replaceChildren(...draft.points.map((p,i)=>{
        const row=document.createElement('div');
        row.className='waypoint';
        const inspect=document.createElement('button'),edit=document.createElement('button');
        inspect.className='inspect';
        const index=document.createElement('b'),name=document.createElement('span'),duration=document.createElement('small');
        index.textContent=String(i+1).padStart(2,'0');
        name.textContent=(i===0?'起点 · ':'')+p.name;
        duration.textContent='停 '+(p.wait/1000)+' s';
        inspect.title=p.q.map((v,j)=>'J'+(j+1)+' '+v+'°').join('  ');
        inspect.append(index,name,duration);
        inspect.onclick=()=>{
          if(locked)return;
          selected=selected===i?-1:i;
          render();
        };
        edit.className='edit';edit.textContent='编辑';
        edit.setAttribute('aria-label','编辑第 '+(i+1)+' 点');
        edit.onclick=()=>openPoint(i);
        row.append(inspect,edit);
        return row;
      }));
      if(!draft.points.length)$('points').textContent='先记录起点，或添加一个已知姿态。';
    }
    function changed(message) {
      dirty=true;
      refresh();
      if(message)notice(message);
      render();
    }
    function choose(index) {
      slot=index;dirty=false;draft=copy(catalog()[slot]);
      refresh();render();
    }
    $('library').onchange=()=>{
      const i=Number($('library').value);
      if(i<0)return;
      if(!dirty)return choose(i);
      refreshList();
      show('discard','切换动作链？','当前草稿尚未保存，切换会丢失这些修改。','放弃草稿并切换',()=>choose(i));
    };
    function select(fields) {
      $('pointName').value=fields.name;$('dwell').value=fields.wait/1000;
      fields.q.forEach((v,i)=>{inputs[i].value=v;});
    }
    for(const p of A.presets) {
      const b=document.createElement('button');b.textContent=p.name;b.onclick=()=>select(p);
      $('preset').append(b);
    }
    P.limits.forEach(([min,max],i)=>{
      const l=document.createElement('label'),input=document.createElement('input');
      l.textContent='J'+(i+1)+'（°）';
      Object.assign(input,{min,max,step:'0.01',type:'number',required:true});
      input.setAttribute('aria-label','J'+(i+1)+' 角度');
      l.append(input);$('angles').append(l);inputs.push(input);
    });
    function close(){ $('editor').close(); }
    $('closeEdit').onclick=close;
    function open(title,kind,action) {
      if(locked)return;
      $('editTitle').textContent=title;
      $('pointForm').hidden=kind!=='point';
      $('planForm').hidden=kind==='point';
      $('planLabel').hidden=kind!=='save';
      $('exchange').hidden=kind!=='manage';
      $('editHint').textContent=kind==='point'?'第一点是起点。编辑只修改草稿，点击保存才写入本机。':'';
      $('applyEdit').textContent=kind==='point'?'应用到草稿':kind==='save'?'保存到本机':'导入为草稿';
      $('applyEdit').onclick=()=>{
        try{action();close();}catch(e){$('editHint').textContent=e.message;}
      };
      $('editor').showModal();
    }
    function readFields() {
      const seconds=$('dwell').valueAsNumber;
      if(!Number.isFinite(seconds)||Math.abs(seconds*1000-Math.round(seconds*1000))>1e-6)
        throw Error('请输入停留秒数，最多三位小数');
      return A.normalize({name:$('pointName').value,q:inputs.map(el=>el.valueAsNumber),wait:Math.round(seconds*1000)});
    }
    function openPoint(i) {
      editIndex=i;
      const fresh=i===draft.points.length;
      const last=draft.points[i-1]||A.presets[0];
      select(fresh?{...last,name:'动作点 '+(i+1)}:draft.points[i]);
      $('editTools').hidden=fresh;
      $('earlier').disabled=i===0;$('later').disabled=i>=draft.points.length-1;
      $('duplicate').disabled=draft.points.length>=A.maxPoints;
      open(fresh?'添加动作点':'编辑第 '+(i+1)+' 点','point',()=>{
        draft.points[i]=readFields();changed();
      });
    }
    function alter(op) {
      const i=editIndex;
      if(op==='remove')draft.points.splice(i,1);
      else {
        let p;
        try{p=readFields();}catch(e){$('editHint').textContent=e.message;return;}
        if(op==='copy')draft.points.splice(i+1,0,p);
        else {draft.points.splice(i,1);draft.points.splice(i+op,0,p);}
      }
      close();changed();
    }
    $('earlier').onclick=()=>alter(-1);
    $('later').onclick=()=>alter(1);
    $('duplicate').onclick=()=>alter('copy');
    $('removePoint').onclick=()=>alter('remove');
    $('addPoint').onclick=()=>openPoint(draft.points.length);
    $('capture').onclick=()=>{
      const q=getPose();
      if(!q||locked||draft.points.length>=A.maxPoints)return;
      const number=draft.points.length+1;
      draft.points.push(A.normalize({name:'记录 '+number,q,wait:400}));
      changed('已追加第 '+number+' 点，只记录关节角度。');
      $('points').scrollTop=$('points').scrollHeight;
    };
    $('storePlan').onclick=()=>{
      $('planName').value=slot<A.templates.length&&slot>=0?draft.name+' 副本':draft.name;
      open('保存动作链','save',()=>{
        const p=copy({...draft,name:$('planName').value});
        const index=saved.findIndex(e=>e.name===p.name);
        const save=()=>{
          const list=[...saved];
          const target=index<0?list.length:index;
          list[target]=p;
          persist(list);
          choose(A.templates.length+target);
          notice('已保存到本机 · '+p.name);
        };
        if(index<0)return save();
        close();
        show('overwrite','替换同名存档？','将覆盖本机已保存的「'+p.name+'」。','确认替换',()=>{
          try{save();}catch(e){notice(e.message,true);}
        });
      });
    };
    $('managePlan').onclick=()=>{
      $('showReport').hidden=!report;
      $('json').value=draft.points.length?JSON.stringify(draft,null,2):'';
      $('deletePlan').disabled=dirty||slot<A.templates.length;
      open('导入与管理','manage',()=>{
        const p=A.parse($('json').value);
        slot=-1;draft=p;changed('已导入草稿。请核对各点后再预演和保存。');
      });
    };
    $('showReport').onclick=()=>{
      close();
      const peak=Math.max(...report.records.map(p=>p.fkDistanceMm));
      const settled=report.records.filter(p=>p.afterWait).map(p=>p.afterWait.fkDistanceMm);
      const after=settled.length?' · 停留后 '+Math.max(...settled).toFixed(2)+' mm（'+settled.length+' 点）':'';
      show('report','到位记录 · '+report.plan,report.reason+' · 含起点 '+report.records.length+
        ' / '+report.expectedPoints+' 点。\n末端最大计算差 · 到位时 '+peak.toFixed(2)+' mm'+after+
        '。\n仅由电机角度推算，不能测出实体绝对误差。记录保留到下次执行或退出，可全选复制。');
      const box=document.createElement('textarea');
      box.id='report';box.rows=9;box.readOnly=true;box.value=JSON.stringify(report,null,2);
      box.setAttribute('aria-label','到位记录 JSON');
      const select=document.createElement('button');select.textContent='全选记录';
      select.onclick=()=>{box.focus();box.select();};
      $('devices').append(box,select);
    };
    $('selectJson').onclick=()=>{$('json').focus();$('json').select();};
    $('newPlan').onclick=()=>{
      close();
      const start=()=>{slot=-1;draft={...copy(A.templates[0]),name:'自定义动作',points:[]};changed();};
      if(dirty)show('discard','放弃当前草稿？','新建会清除尚未保存的编辑。','新建空链',start);
      else start();
    };
    $('deletePlan').onclick=()=>{
      close();
      show('delete','删除本机存档？','将移除「'+draft.name+'」。','删除',()=>{
        try{persist(saved.filter((_,i)=>i!==slot-A.templates.length));choose(0);}
        catch(e){notice(e.message,true);}
      });
    };
    function update(busy,current=-1) {
      if(locked!==busy) {
        locked=busy;
        for(const id of buttons)$(id).disabled=busy;
        for(const b of $('points').querySelectorAll('button'))b.disabled=busy;
      }
      const full=draft.points.length>=A.maxPoints;
      $('capture').disabled=busy||full||!getPose();
      $('addPoint').disabled=busy||full;
      $('storePlan').disabled=busy||!draft.points.length;
      const index=current<0?selected:current;
      if(active!==index) {
        active=index;
        Array.from($('points').children).forEach((row,i)=>row.classList.toggle('current',i===index));
        if(current>=0) {
          const list=$('points'),row=list.children[current];
          if(row&&(row.offsetTop<list.scrollTop||row.offsetTop+row.offsetHeight>list.scrollTop+list.clientHeight))
            list.scrollTop=row.offsetTop-40;
        }
      }
      $('chainHint').textContent=current<0?'首点仅核对姿态':'第 '+(current+1)+' / '+draft.points.length+' 点';
    }
    refresh();
    return {update,close,clear(){selected=-1;},storeReport(value){report=value;},get selection(){return draft.points[selected]?.q;},
      get plan(){return plan;},get trail(){return trail;},get problem(){return problem;}};
  }
  return {create};
})();
