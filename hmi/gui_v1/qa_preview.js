// Exercise the actual preview application with a small offline DOM simulation.
// This is not a browser, renderer, serial interface or hardware test.
const fs=require('fs'), path=require('path'), vm=require('vm'), assert=require('assert');
const rootDir=__dirname, data=JSON.parse(fs.readFileSync(path.join(rootDir,'design.json'),'utf8'));
const markup=fs.readFileSync(path.join(rootDir,'preview.html'),'utf8');
const code=markup.match(/<script>([\s\S]*?)<\/script>/)[1];
const listeners={};let focused=null;
function node(id){return {id,style:{},dataset:{},handlers:{},textContent:'',value:'',hidden:false,
  addEventListener(event,fn){this.handlers[event]=fn;},focus(){focused=this;}};}
const nodes={}, pages=[], sources=[], buttons=[];
for(const id of ['viewport','page-picker','scenario','announcement','trace','canvas-holder','reset-preview'])nodes[id]=node(id);
nodes['canvas-holder'].clientWidth=1000;
Object.defineProperty(nodes['page-picker'],'selectedOptions',{get(){return [{textContent:data.pages.find(p=>p.key===this.value)?.name||'首页总览'}];}});
nodes['scenario'].value='offline';
for(const page of data.pages){const n=node('page-'+page.key);n.dataset.page=page.key;n.hidden=page.key!=='home';pages.push(n);nodes[n.id]=n;
  for(const e of page.elements){const item=node(e.id||page.key+'-'+sources.length);item.page=page.key;item.textContent=e.text||'';item.disabled=!!e.disabled;
    if(e.source){item.dataset.source=e.source;sources.push(item);}
    if(e.kind==='progress'){item.progress=true;sources.push(item);}
    if(e.kind==='button'){item.dataset={action:e.action||'',target:e.target||'',event:e.event===null?'':String(e.event),default:String(e.default)};item.closest=()=>item;buttons.push(item);}
  }}
const document={getElementById:id=>{assert(nodes[id],id);return nodes[id];},querySelectorAll(selector){
  if(selector==='.screen-page')return pages;if(selector==='.progress-value')return sources.filter(s=>s.progress);
  const m=selector.match(/^\[data-source="([^"]+)"\]$/);assert(m,selector);return sources.filter(s=>s.dataset.source===m[1]);
},querySelector(selector){const m=selector.match(/^#page-([^ ]+) \[data-(source|default)="([^"]+)"\]$/);assert(m,selector);
  return [...sources,...buttons].find(s=>s.page===m[1]&&s.dataset[m[2]]===m[3])||null;}};
const window={addEventListener(event,fn){listeners[event]=fn;}};
vm.runInNewContext(code,{document,window,console},{timeout:1000});
function visible(){return pages.filter(p=>!p.hidden).map(p=>p.dataset.page);}
function press(label){const b=buttons.find(b=>b.page===visible()[0]&&b.textContent===label);assert(b,label);nodes.viewport.handlers.click({target:b});return b;}
assert.deepStrictEqual(visible(),['home']);
for(const p of data.pages){nodes['page-picker'].value=p.key;nodes['page-picker'].handlers.change();assert.deepStrictEqual(visible(),[p.key]);}
nodes['reset-preview'].handlers.click();
press('手动');assert.deepStrictEqual(visible(),['manual']);
const before=nodes.trace.textContent;press('+');assert.strictEqual(nodes.trace.textContent,before);
assert(buttons.filter(b=>b.page==='manual'&&['+','−'].includes(b.textContent)).every(b=>b.disabled));
press('示教 / 路径');assert.deepStrictEqual(visible(),['paths']);
press('删除确认页预览');assert.deepStrictEqual(visible(),['delete-confirm']);assert.strictEqual(focused.textContent,'返回 / 取消');
press('返回 / 取消');assert.deepStrictEqual(visible(),['paths']);
press('运行');press('查看启动确认页');assert.deepStrictEqual(visible(),['start-confirm']);assert.strictEqual(focused.textContent,'返回 / 取消');
press('返回 / 取消');assert.deepStrictEqual(visible(),['run']);
nodes.scenario.value='running';nodes.scenario.handlers.change();
assert.strictEqual(sources.find(s=>s.dataset.source==='progress-label').textContent,'42%');
assert(buttons.find(b=>b.page==='run'&&b.textContent==='启动 · 条件未满足').disabled);
nodes.scenario.value='fault';nodes.scenario.handlers.change();assert(sources.find(s=>s.dataset.source==='fault-title').textContent.includes('状态样例'));
press('软件停止');assert(nodes.announcement.textContent.includes('未发送任何串口报文'));
nodes['reset-preview'].handlers.click();assert.deepStrictEqual(visible(),['home']);
press('原有菜单');press('确认');assert(nodes.trace.textContent.includes('5A A5 0A 83 50 00 02 00 02 00 03 C0 7A'));
assert(sources.find(s=>s.page==='compatible'&&s.dataset.source==='line-0').textContent.startsWith('执行动作'));
press('返回');press('下一个');assert.strictEqual(sources.find(s=>s.page==='compatible'&&s.dataset.source==='selection-highlight').style.top,'253px');
nodes['canvas-holder'].clientWidth=360;listeners.resize();assert.strictEqual(nodes['canvas-holder'].style.height,'216px');
const report={offline_dom_simulation:'PASS',checks:['nine-page navigation','disabled jog/enable/start/write','default cancel focus','running sample','software stop remains local','CRC reference frame','menu selection','responsive preview scale'],browser_tested:false};
fs.mkdirSync(path.join(rootDir,'qa'),{recursive:true});fs.writeFileSync(path.join(rootDir,'qa/interaction-report.json'),JSON.stringify(report,null,2));console.log(JSON.stringify(report,null,2));
