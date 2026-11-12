from pathlib import Path
from PIL import Image,ImageDraw,ImageFont
import json,hashlib
P=Path(__file__).parent
for sub in ['backgrounds','previews']: (P/sub).mkdir(exist_ok=True)
FONT='C:/Windows/Fonts/msyh.ttc'; BOLD='C:/Windows/Fonts/msyhbd.ttc'
T={'dark':dict(bg='#111820',side='#0B1118',card='#1A2632',button='#243647',line='#354758',text='#F2F6FA',muted='#A5B5C5',accent='#36C9B6',ink='#082B27',danger='#B63D50'),'light':dict(bg='#F2F5F8',side='#E5EBF1',card='#FFFFFF',button='#E6EDF5',line='#C6D1DE',text='#1B2B3B',muted='#5E7185',accent='#007F78',ink='#FFFFFF',danger='#BB344A')}
pages=[]
for v in range(4):
 en=v>=2; theme='light' if v%2 else 'dark';c=T[theme]
 def tr(z,e):return e if en else z
 def pid(l):return v*10+l if l<10 else 40+v*2+l-10
 for l in range(12):
  n=pid(l); im=Image.new('RGB',(800,480),c['bg']);d=ImageDraw.Draw(im)
  pg=dict(page=n,logical=l,variant=v,bmp=f'backgrounds/{n:02d}_{theme}_{"en" if en else "zh"}_{l}.bmp',controls=[],texts=[],numbers=[],static_texts=[],theme=theme,language='en' if en else 'zh',text_color=c['text'],muted_color=c['muted'],background_color=c['bg'])
  def text(s,x,y,size=18,col=None,bold=False):
   f=ImageFont.truetype(BOLD if bold else FONT,size);d.text((x,y),s,font=f,fill=col or c['text']);a,b,X,Y=d.textbbox((x,y),s,font=f);pg['static_texts'].append(dict(text=s,bounds=[a,b,X-a,Y-b]))
  def box(b,fill=None,outline=None):
   x,y,w,h=b;d.rounded_rectangle((x,y,x+w,y+h),radius=10,fill=fill or c['card'],outline=outline)
  def btn(id,b,s,action=None,to=None,style='',size=17):
   fill=c['accent'] if style=='primary' else c['danger'] if style=='danger' else c['button'];box(b,fill,c['line'] if not style else None)
   f=ImageFont.truetype(BOLD,size);a,z,X,Y=d.textbbox((0,0),s,font=f);text(s,b[0]+(b[2]-X+a)/2,b[1]+(b[3]-Y+z)/2-z,size,c['ink'] if style=='primary' else '#FFFFFF' if style=='danger' else c['text'],True)
   q=dict(kind='action' if action is not None else 'local_nav',id=id,bounds=b)
   if action is not None:q['action']=action
   else:q['target_page']=pid(to)
   pg['controls'].append(q)
  def dyn(row,b,max_chars=32):pg['texts'].append(dict(row=row,bounds=b,max_chars=max_chars))
  def num(vp,b,digits=5):pg['numbers'].append(dict(vp=vp,bounds=b,digits=digits))
  d.rectangle((0,0,147,480),fill=c['side']);text(tr('机械臂','ARM'),22,30,25,c['accent'],True);text(tr('控制台','CONTROL'),22,66,13,c['muted'])
  active=7 if l in (7,8,10,11) else 9 if l==9 else 0
  for dest,y,z,e in [(0,126,'动作库','Library'),(7,196,'调试','Tuning'),(9,266,'设置','Settings')]:
   b=[12,y,124,50];box(b,c['button'] if active==dest else c['side']);text(tr(z,e),27,y+13,18,c['text'] if active==dest else c['muted'],active==dest);pg['controls'].append(dict(kind='local_nav',id=f'nav-{dest}',bounds=b,target_page=pid(dest)))
  btn('global-stop',[12,382,124,48],tr('停止','Stop'),action=5,style='danger');text('6 AXES',22,450,11,c['muted'])
  text('麟巧',694,18,32,bold=True)
  titles={0:('动作库','Action library'),1:('动作库','Action library'),2:('执行确认','Confirm action'),3:('删除确认','Delete track'),4:('执行中','Running'),5:('轨迹采样','Record a track'),6:('执行结果','Result'),7:('开发者工具','Developer tools'),8:('电机状态','Motor status'),9:('显示设置','Display settings'),10:('串级 PID','Cascade PID'),11:('单轴试验','Single-axis trial')}
  if l in (0,1,7,9): text(tr(*titles[l]),172,23,27,bold=True)
  else:
   back=11 if l in (8,10) else 7 if l==11 else 1 if l in (3,5) else 0
   btn('back-browse',[172,20,96,48],tr('返回','Back'),to=back,size=17);text(tr(*titles[l]),288,22,25,bold=True)
  subtitles={0:('内置与自定义动作，统一选择后执行','Built-in and saved actions in one place'),1:('从主控存储卡读取，自定义轨迹可继续增加','Saved tracks are loaded from the controller card'),7:('先完成单电机配置，再调参数和试运动','Commission one motor before tuning or motion'),9:('切换仅改变屏幕外观，不启动机械臂','Appearance changes do not start motion')}
  if l in subtitles:text(tr(*subtitles[l]),172,65,13,c['muted'])
  elif l in (8,10,11):dyn(0,[288,56,386,32])
  else:text(tr('先核对选择，再确认操作','Review your selection before confirming'),288,66,12,c['muted'])
  d.line((172,94,776,94),fill=c['line'])
  if l in (0,1):
   btn('tab-built-in',[172,108,286,44],tr('内置动作','Built-in'),to=0,style='primary' if l==0 else '')
   btn('tab-custom',[478,108,298,44],tr('我的轨迹','My tracks'),to=1,style='primary' if l==1 else '')
  if l==0:
   for i,(z,e) in enumerate([('回待机','Return home'),('小蛋糕','Small cake'),('中蛋糕','Medium cake'),('大蛋糕','Large cake')]):btn(f'choose-{i}',[172,172+i*59,270,48],tr(z,e),action=32+i)
   box([462,172,314,293]);text(tr('已选动作','Selected action'),482,188,16,c['muted']);dyn(11,[482,220,274,36]);dyn(12,[482,256,274,36]);dyn(1,[482,298,274,54]);btn('request-start',[482,390,274,54],tr('查看并执行','Review & start'),action=48,style='primary')
   text(tr('内置 4 项 · 更多动作在“我的轨迹”','4 built-in actions · more in My tracks'),172,430,12,c['muted']);text('1 / 1',172,451,12,c['muted'])
  elif l==1:
   for i in range(3):
    b=[172,173+i*56,388,48];box(b,c['button'],c['line']);dyn(6+i,[184,181+i*56,364,32]);pg['controls'].append(dict(kind='action',id=f'file-{i}',bounds=b,action=80+i))
   btn('refresh',[580,173,196,48],tr('刷新列表','Refresh'),action=64)
   btn('use',[580,229,196,48],tr('选中此轨迹','Use selected'),action=96,style='primary',size=16)
   btn('delete',[580,285,196,48],tr('删除轨迹','Delete track'),action=97,size=16)
   text(tr('已选','Selected'),172,350,13,c['muted']);dyn(9,[252,342,524,32])
   btn('previous',[172,383,186,44],tr('上一页','Previous'),action=65);btn('next',[374,383,186,44],tr('下一页','Next'),action=66)
   btn('recording-info',[580,383,196,44],tr('轨迹采样说明','About recording'),to=5,size=15)
   text(tr('页','Page'),172,445,13,c['muted']);num(0x7514,[224,445,48,20],3);text('/',281,445,13,c['muted']);num(0x7515,[300,445,48,20],3)
  elif l in (2,3):
   box([172,118,604,264]);text(tr('请核对当前选择','Check the selected item'),196,141,21,bold=True);dyn(0 if l==2 else 9,[196,190,552,54]);dyn(1,[196,258,552,54]);btn('cancel',[172,407,282,50],tr('取消','Cancel'),action=50);btn('confirm',[474,407,302,50],tr('确认执行' if l==2 else '确认删除','Confirm & start' if l==2 else 'Delete track'),action=49 if l==2 else 98,style='primary' if l==2 else 'danger')
  elif l in (4,6):
   box([172,118,604,264]);text(tr('当前任务','Current task'),196,139,16,c['muted']);dyn(0,[196,174,552,54]);dyn(1,[196,244,552,72]);
   if l==4:text(tr('进度','Progress'),196,337,15,c['muted']);num(0x7516,[290,337,90,24],3)
   else:btn('acknowledge',[172,407,604,50],tr('返回动作库','Back to library'),action=50,style='primary')
   if l==4:text(tr('左侧“停止”可请求停止当前动作','Use Stop on the left to request a stop'),172,422,15,c['muted'])
  elif l==5:
   box([172,118,604,264]);text(tr('采样功能尚未开放','Recording is not available yet'),196,141,24,bold=True);text(tr('已保存的自定义轨迹可在动作库中选择。','Saved custom tracks are available in the library.'),196,202,17,c['muted']);text(tr('保存位置：主控存储卡 /tracks/custom/','Save location: controller card /tracks/custom/'),196,248,16,c['muted']);text(tr('不是屏幕升级卡的 DWIN_SET 目录。','Not the screen update card / DWIN_SET folder.'),196,291,15,c['muted']);btn('recording-back-files',[172,407,604,50],tr('返回我的轨迹','Back to My tracks'),to=1,style='primary')
  elif l==7:
   box([172,118,604,256]);text(tr('单轴调试','Single-axis tuning'),196,147,29,bold=True)
   text(tr('选择一个电机，检查状态，再进行小范围试验。','Select a motor, inspect it, then run a small trial.'),196,204,16,c['muted'])
   text(tr('先通过串口配置当前电机，再从这里准备。','Configure the motor by serial, then prepare here.'),196,245,16,c['muted'])
   btn('single-axis-entry',[196,304,556,48],tr('进入单轴调试','Open single-axis tuning'),to=11,style='primary',size=20)
   text(tr('通信更新计数','Link update counter'),172,402,14,c['muted']);num(0x5900,[350,403,120,24],5);text(tr('持续变化表示通信正在更新','Changing values indicate fresh link updates'),172,440,12,c['muted'])
  elif l==8:
   text(tr('当前仅查看串口已配置的这一台电机','Only the motor configured by serial is shown'),172,119,16,c['muted'])
   for row,y in [(6,176),(7,222),(8,268),(9,314)]:box([172,y-7,604,40]);dyn(row,[188,y,572,32])
   dyn(12,[188,367,572,32]);btn('open-trial',[172,410,604,46],tr('前往单轴试验','Go to single-axis trial'),to=11,style='primary')
  elif l==9:
   box([172,118,604,142]);text(tr('主题','Theme'),194,136,21,bold=True)
   btn('dark',[194,185,270,50],tr('深色','Dark'),to=9,style='primary' if not v%2 else '');pg['controls'][-1]['target_page']=(2 if en else 0)*10+9
   btn('light',[484,185,270,50],tr('浅色','Light'),to=9,style='primary' if v%2 else '');pg['controls'][-1]['target_page']=(3 if en else 1)*10+9
   box([172,280,604,142]);text(tr('语言','Language'),194,298,21,bold=True)
   btn('chinese',[194,347,270,50],'简体中文',to=9,style='' if en else 'primary');pg['controls'][-1]['target_page']=(1 if v%2 else 0)*10+9
   btn('english',[484,347,270,50],'English',to=9,style='primary' if en else '');pg['controls'][-1]['target_page']=(3 if v%2 else 2)*10+9
  elif l==10:
   btn('motor-status',[552,23,122,38],tr('电机状态','Status'),to=8,size=14)
   btn('field-prev',[172,108,286,44],tr('上一参数','Previous parameter'),action=0x72,size=16);btn('field-next',[478,108,298,44],tr('下一参数','Next parameter'),action=0x73,size=16)
   text(tr('位置环','Position loop'),190,169,18,bold=True);text(tr('速度环','Velocity loop'),492,169,18,bold=True)
   for i in range(3):box([172,199+i*44,292,38]);dyn(6+i,[184,202+i*44,268,32]);box([484,199+i*44,292,38]);dyn(9+i,[496,202+i*44,268,32])
   dyn(12,[184,337,364,36]);btn('gain-minus',[584,331,80,44],'-',action=0x74,size=23);btn('gain-plus',[696,331,80,44],'+',action=0x75,size=23)
   btn('apply-gains',[172,389,286,44],tr('应用六项 PID 参数','Apply all six gains'),action=0x78,style='primary',size=16);btn('clear-drafts',[478,389,298,44],tr('清空参数草稿','Clear gain draft'),action=0x79,size=16)
   dyn(1,[172,445,604,32])
  elif l==11:
   btn('open-pid',[552,23,122,38],tr('PID 参数','PID gains'),to=10,size=14)
   btn('mode-position',[172,108,286,44],tr('位置步进','Position step'),action=0x72);btn('mode-speed',[478,108,298,44],tr('定时速度','Timed speed'),action=0x73)
   dyn(6,[184,174,364,36]);btn('parameter-minus',[584,166,80,44],'-',action=0x74,size=23);btn('parameter-plus',[696,166,80,44],'+',action=0x75,size=23)
   dyn(7,[184,228,364,36]);btn('time-minus',[584,220,80,44],'-',action=0x76,size=23);btn('time-plus',[696,220,80,44],'+',action=0x77,size=23)
   dyn(8,[184,277,282,36]);dyn(9,[492,277,282,36]);dyn(10,[184,320,282,36]);dyn(12,[492,320,282,36]);dyn(11,[184,361,590,32])
   btn('trial-prepare',[172,401,139,42],tr('准备','Prepare'),action=0x70,size=17);btn('trial-confirm',[327,401,139,42],tr('确认净空','Confirm'),action=0x7A,size=17);btn('trial-arm',[482,401,139,42],tr('使能','Enable'),action=0x7B,size=17);btn('trial-start',[637,401,139,42],tr('运行','Run'),action=0x78,style='primary',size=17)
   dyn(1,[172,445,604,32])
  im.save(P/pg['bmp']);im.save(P/'previews'/f'{n:02d}.png');pages.append(pg)
# Validate touch geometry and dynamic text capacity independent from firmware values.
def overlap(a,b):
 x,y,w,h=a;X,Y,W,H=b;return min(x+w,X+W)>max(x,X) and min(y+h,Y+H)>max(y,Y)
errors=[]
for pg in pages:
 for q in pg['controls']+pg['texts']+pg['numbers']:
  x,y,w,h=q['bounds'];assert 0<=x<x+w<=800 and 0<=y<y+h<=480,(pg['page'],q)
 for i,a in enumerate(pg['controls']):
  for b in pg['controls'][i+1:]:
   if overlap(a['bounds'],b['bounds']):errors.append((pg['page'],'touch',a['id'],b['id']))
 for i,a in enumerate(pg['static_texts']):
  for b in pg['static_texts'][i+1:]:
   if overlap(a['bounds'],b['bounds']):errors.append((pg['page'],'static',a['text'],b['text']))
  for b in pg['texts']+pg['numbers']:
   if overlap(a['bounds'],b['bounds']):errors.append((pg['page'],'dynamic',a['text'],b))
 for t in pg['texts']:
  capacity=(t['bounds'][2]//16)*(t['bounds'][3]//16);assert capacity>=t['max_chars'],(pg['page'],t,capacity)
assert not errors,errors
assert len(pages)==48 and sorted(p['page'] for p in pages)==list(range(48))
for pg in pages:
 assert any(q['id']=='global-stop' and q['action']==5 for q in pg['controls'])
 if pg['logical']==7:assert {q['action'] for q in pg['controls'] if q['kind']=='action'}=={5}
 if pg['logical']==8:assert 'slider' not in pg and not any(q.get('action') in (120,121) for q in pg['controls'])
layout=dict(schema='sra.gui.layout.v1',resolution=[800,480],variant_order=['dark_zh','light_zh','dark_en','light_en'],page_formula='0..39 variant*10+logical; logical10=40+variant*2; logical11=41+variant*2',pages=pages,firmware_contract='single-pid-gui-20261112',physical_tested=False,limitations=['Recording is not implemented; information only','Built-in recipes and custom tracks share one library with two tabs; firmware storage directories remain separated','Motor configuration is staged by CLI; GUI prepare creates an independent GUI owner, confirm-enable-run remain separate actions'])
for name in ['layout.json','design.json']:(P/name).write_text(json.dumps(layout,ensure_ascii=False,indent=2),encoding='utf8')
(P/'V5_VALIDATION.json').write_text(json.dumps(dict(pages=48,geometry_errors=errors,legacy_pd_controls_removed=True,stop_on_every_page=True,status_page_read_only=True,physical_tested=False),indent=2),encoding='utf8')
(P/'BACKGROUND_SHA256.json').write_text(json.dumps({f.name:hashlib.sha256(f.read_bytes()).hexdigest() for f in sorted((P/'backgrounds').glob('*.bmp'))},indent=2),encoding='utf8')
print('48 v5 pages generated and audited')
