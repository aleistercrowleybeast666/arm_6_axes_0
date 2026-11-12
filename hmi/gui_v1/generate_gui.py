"""Generate inspectable 800x480 DWIN GUI designs and importable source artwork.

This does not create DWprj.hmi, ICL, 13.bin, 14.bin, or connect hardware.
Requires Pillow. Font files are read locally and are not redistributed.
"""
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont
from functools import lru_cache
import csv
import hashlib
import html
import json

ROOT = Path(__file__).resolve().parent
W, H = 800, 480
COL = {'bg':'#0D1623','sidebar':'#111E2E','panel':'#182638','line':'#2A3B50',
       'white':'#EEF4FC','muted':'#B0BFD1','dim':'#778BA3','blue':'#4D9DFF',
       'bluefill':'#203C5D','green':'#68D8B3','amber':'#FFCB7A','red':'#DF5661',
       'redfill':'#47262F','off':'#223144'}
PAGES = [('home','首页总览','总览'),('manual','手动点动','手动'),('paths','示教与路径','示教 / 路径'),
         ('run','运行监控','运行'),('parameters','参数与系统','参数'),('faults','故障与诊断','故障'),
         ('compatible','原有菜单','原有菜单'),('start-confirm','启动确认','启动确认'),
         ('delete-confirm','删除确认','删除确认')]
ALL = []
CURRENT = 'home'

def el(kind, x, y, w=0, h=0, **kw):
    e = dict(kind=kind, x=x, y=y, w=w, h=h, **kw)
    ALL.append(e)
    return e

def box(x,y,w,h,fill='panel',radius=12,line=None):
    return el('box',x,y,w,h,fill=COL.get(fill,fill),radius=radius,line=COL.get(line,line))

def text(x,y,value,size=16,color='white',weight=400,w=0,h=None,align='left',source=None):
    return el('text',x,y,w,h or size+7,text=value,size=size,color=COL.get(color,color),weight=weight,align=align,source=source)

def button(x,y,w,h,label,action=None,target=None,disabled=False,tone='secondary',event=None,note=None,default=False):
    return el('button',x,y,w,h,text=label,action=action,target=target,disabled=disabled,tone=tone,
              event=event,note=note,default=default,id=f'{CURRENT}-{len(ALL)}')

def line(x,y,w,color='line'):
    return el('line',x,y,w,1,color=COL.get(color,color))

def chip(x,y,w,label,color='amber'):
    box(x,y,w,26,'off',8)
    text(x,y+3,label,12,color,w=w,align='center')

def chrome(page,title):
    box(0,0,800,480,'bg',0)
    box(0,0,116,480,'sidebar',0)
    box(18,22,4,31,'blue',2)
    text(31,18,'ARM',23,weight=600)
    text(31,47,'六轴控制',12,'muted')
    for i,(key,label,short) in enumerate(PAGES[:6]):
        button(10,92+i*48,96,44,short,'nav',key,tone='nav-active' if page==key else 'nav')
    button(10,387,96,44,'原有菜单','nav','compatible',tone='nav-active' if page=='compatible' else 'nav')
    text(18,452,'GUI 设计 v1',11,'dim')
    text(140,17,title,24,weight=600)
    text(141,49,'PROTOTYPE 0  /  DGUSII',11,'dim')
    chip(608,20,172,'离线预览 · 未连接','amber')
    line(140,69,640)
    box(128,416,672,64,'sidebar',0)
    text(144,427,'输出锁定',15,'amber',weight=600)
    text(144,452,'屏幕软件停止不替代硬件急停',11,'muted')
    button(624,426,156,44,'软件停止','soft-stop',tone='danger',event=5,
           note='已有 HMI_KEY_SOFT_STOP 合同；屏端双词/CRC 桥接仍待实现')

def home():
    box(140,82,306,143)
    text(158,98,'机器人状态',14,'muted')
    text(158,124,'等待连接',29,weight=600,source='state-label')
    text(158,165,'没有来自设备的实时数据',13,'muted')
    chip(158,190,102,'输出已锁定')
    chip(271,190,151,'电机配置待完成')
    box(460,82,320,143)
    text(478,98,'关节位置',14,'muted')
    text(646,100,'位置未接入',12,'amber')
    for i in range(6):
        x=478+(i%3)*99; y=130+(i//3)*41
        text(x,y,'J'+str(i+1),12,'muted')
        text(x+29,y-2,'—°',20,'dim',source='unavailable-joint')
    box(140,239,306,160)
    text(158,255,'快速入口',16,weight=600)
    button(158,285,126,44,'手动点动','nav','manual')
    button(299,285,129,44,'示教 / 路径','nav','paths')
    button(158,341,270,44,'运行监控','nav','run',tone='primary')
    box(460,239,320,160)
    text(478,255,'启动前检查',16,weight=600)
    for i,(label,value) in enumerate([('六轴配置','未完成'),('反馈与限位','待读取'),('TF 卡与轨迹','待读取')]):
        text(478,292+i*33,label,14,'muted')
        text(681,292+i*33,value,14,'amber')

def manual():
    box(140,82,640,44)
    text(156,94,'输出使能',16,weight=600)
    text(288,95,'独立使能接口未接入',13,'amber')
    button(624,82,156,44,'使能 · 未接入',disabled=True)
    box(140,136,388,264)
    for i in range(6):
        y=136+i*44
        if i: line(154,y,360)
        text(158,y+11,'J'+str(i+1),17,weight=600)
        text(207,y+11,'—°',17,'dim')
        button(306,y,91,44,'−',disabled=True,note='点动未实现；不得映射为菜单确认')
        button(409,y,91,44,'+',disabled=True,note='点动未实现；不得映射为菜单确认')
    box(542,136,238,264)
    text(560,153,'点动控制',17,weight=600)
    chip(560,187,201,'整组禁用 · 尚未接入')
    text(560,232,'控制方式',13,'muted')
    text(560,256,'关节点动',17)
    text(560,299,'先使能 → 按住运动',14,'muted')
    text(560,326,'松手 / 失联 → 停止',14,'muted')
    text(560,373,'此页不会生成运动命令',12,'amber')

def paths():
    box(140,82,356,229)
    text(158,98,'轨迹目录',17,weight=600)
    text(385,101,'待 TF 读取',12,'amber')
    for i,label in enumerate(['小蛋糕 · 工厂配方','中蛋糕 · 工厂配方','大蛋糕 · 工厂配方']):
        y=132+i*43
        line(158,y+37,320)
        text(158,y,label,15)
        text(416,y+1,'需轨迹',12,'dim')
    text(158,270,'个人轨迹：等待读取真实目录',13,'muted')
    box(510,82,270,229)
    text(528,98,'轨迹操作',17,weight=600)
    text(528,136,'未选择个人轨迹',17,'muted')
    text(528,168,'现有功能可由原有菜单访问',12,'muted')
    button(528,199,234,44,'打开原有菜单','nav','compatible',tone='primary')
    button(528,254,234,44,'删除确认页预览','nav','delete-confirm')
    box(140,325,640,75)
    text(158,338,'手拖示教',17,weight=600)
    text(158,367,'录制框架已有，真实手拖后端未配置',13,'amber')
    button(493,340,127,44,'开始 · 未接入',disabled=True)
    button(633,340,129,44,'结束并保存',disabled=True,note='仅现有 OP_RECORDING 可接收 key 6')

def run():
    box(140,82,392,251)
    text(158,99,'当前动作',14,'muted')
    text(158,132,'未选择动作',25,weight=600,source='run-name')
    text(158,179,'执行进度',14,'muted')
    text(449,174,'—',24,'dim',source='progress-label')
    el('progress',158,213,356,10,value=0)
    text(158,248,'就绪检查   →   加载   →   执行   →   完成',13,'muted')
    text(158,290,'暂停 / 恢复尚未实现',13,'amber')
    box(546,82,234,251)
    text(564,99,'运行条件',17,weight=600)
    for i,(label,value) in enumerate([('控制状态','未就绪'),('输出状态','已锁定'),('轨迹文件','待读取'),('压力条件','待核验')]):
        text(564,145+i*40,label,13,'muted')
        text(689,145+i*40,value,13,'amber')
    button(140,349,183,44,'启动 · 条件未满足',disabled=True)
    button(337,349,96,44,'暂停',disabled=True)
    button(447,349,96,44,'恢复',disabled=True)
    button(557,349,223,44,'查看启动确认页','nav','start-confirm',tone='primary')

def parameters():
    box(140,82,309,218)
    text(158,98,'通信配置 · 只读',17,weight=600)
    for i,(label,value) in enumerate([('目标屏','DGUSII / 800×480'),('候选串口','USART1 / PA9·PA10'),('串口格式','115200 / 8N1'),('固件默认 CRC','开启'),('HMI 适配','默认关闭')]):
        text(158,139+i*31,label,12,'muted')
        text(263,139+i*31,value,12)
    box(463,82,317,218)
    text(481,98,'控制与存储 · 只读',17,weight=600)
    for i,(label,value) in enumerate([('控制周期','5 ms / 200 Hz'),('录制采样','50 Hz'),('录制容量','4096 点'),('轨迹存储','TF / BIN v1'),('实际参数','待设备校验')]):
        text(481,139+i*31,label,12,'muted')
        text(610,139+i*31,value,12)
    box(140,314,640,86)
    text(158,328,'屏端参数写入尚未接入',17,'amber',weight=600)
    text(158,358,'限位、零偏、增益与压力校准不在此页开放修改。',14,'muted')
    button(632,335,130,44,'保存 · 未接入',disabled=True)

def faults():
    box(140,82,640,94)
    text(158,98,'设备诊断',14,'muted')
    text(158,127,'无实时故障数据',24,weight=600,source='fault-title')
    chip(598,115,164,'未连接 ≠ 无故障','amber')
    box(140,190,393,210)
    text(158,207,'故障状态与处理',17,weight=600)
    text(158,246,'机器人状态：未读取',14,'muted',source='fault-state')
    text(158,278,'最近命令结果：未读取',14,'muted')
    text(158,312,'详细故障原因尚未接入',13,'amber')
    text(158,357,'先停止并排查；不提供自动恢复。',14)
    box(547,190,233,210)
    text(565,207,'停止后的操作',17,weight=600)
    button(565,248,197,44,'查看原有菜单','nav','compatible')
    button(565,304,197,44,'故障复位 · 未接入',disabled=True)
    text(565,365,'确认只返回，不自动续跑',12,'amber')

def compatible():
    box(140,82,640,47)
    text(158,96,'基础菜单 · 保留原有操作流程',16,weight=600)
    text(618,98,'设计预览 · 未连接',12,'amber')
    box(140,143,414,247)
    values=['主菜单[离线]  1/2','执行动作','记录轨迹','TF 卡']
    for i,value in enumerate(values):
        if i==1: box(154,155+i*49,385,44,'bluefill',8)['source']='selection-highlight'
        text(168,164+i*49,value,20 if i else 18,weight=600 if i==1 else 400,source=f'line-{i}')
    button(570,143,210,49,'上一个','menu-key',event=2)
    button(570,205,210,49,'下一个','menu-key',event=1)
    button(570,267,210,49,'确认','menu-key',event=3,tone='primary')
    button(570,329,210,49,'返回','menu-key',event=4)
    text(154,392,'仅菜单示意；文本和选中行以 MCU 返回为准',12,'muted')

def confirm(delete=False):
    box(171,91,577,305)
    text(198,113,'删除个人轨迹？' if delete else '启动前确认',24,weight=600)
    chip(587,111,134,'默认选择返回')
    text(198,166,'example_custom.bin  ·  示例文件' if delete else '动作：回待机  ·  页面样例',20)
    text(198,207,'仅允许删除个人轨迹，工厂配方不可删除。' if delete else '电机未配置，输出锁定；当前不允许启动。',15,'muted')
    text(198,245,'此页不操作任何文件。' if delete else '选择启动后，仍须一次新的触摸确认。',14,'amber')
    button(198,313,238,52,'返回 / 取消','nav','paths' if delete else 'run',tone='primary',default=True)
    button(454,313,264,52,'删除 · 未接入' if delete else '启动 · 条件未满足',disabled=True)

BUILDERS = {'home':home,'manual':manual,'paths':paths,'run':run,'parameters':parameters,
            'faults':faults,'compatible':compatible,'start-confirm':lambda:confirm(False),
            'delete-confirm':lambda:confirm(True)}

@lru_cache(None)
def font(size,weight=400):
    path=Path(r'C:\Windows\Fonts\NotoSansSC-VF.ttf')
    if not path.exists(): path=Path(r'C:\Windows\Fonts\msyh.ttc')
    f=ImageFont.truetype(str(path),size)
    try: f.set_variation_by_axes([weight])
    except (OSError,AttributeError): pass
    return f

TEXT_CHECKS=[]
def draw_page(items,background=False):
    im=Image.new('RGB',(W,H),COL['bg']); d=ImageDraw.Draw(im)
    for e in items:
        x,y,w,h=e['x'],e['y'],e['w'],e['h']
        if background and e.get('source'): continue
        if e['kind']=='box':
            d.rounded_rectangle((x,y,x+w-1,y+h-1),e['radius'],fill=e['fill'],outline=e.get('line'))
        elif e['kind']=='line': d.line((x,y,x+w,y),fill=e['color'])
        elif e['kind']=='progress':
            d.rounded_rectangle((x,y,x+w,y+h),5,fill=COL['off'])
        elif e['kind']=='text':
            if background and e.get('source'): continue
            f=font(e['size'],e['weight']); value=e['text']
            bounds=d.textbbox((0,0),value,font=f,anchor='lt'); tw=bounds[2]-bounds[0]
            tx=x+(w-tw)/2 if w and e['align']=='center' else x
            d.text((tx,y),value,font=f,fill=e['color'],anchor='lt')
            TEXT_CHECKS.append({'page':CURRENT,'text':value,'x':tx,'right':tx+tw,'y':y,'bottom':y+bounds[3]-bounds[1]})
        elif e['kind']=='button':
            tone=e['tone']; disabled=e['disabled']
            fill=COL['off'] if disabled else {'primary':COL['bluefill'],'danger':COL['redfill'],'nav-active':COL['bluefill'],'nav':COL['sidebar']}.get(tone,COL['panel'])
            fg=COL['dim'] if disabled else COL['red'] if tone=='danger' else COL['white']
            d.rounded_rectangle((x,y,x+w-1,y+h-1),8,fill=fill)
            if tone in ('danger','primary'): d.rounded_rectangle((x,y,x+w-1,y+h-1),8,outline=COL['red'] if tone=='danger' else COL['blue'])
            f=font(18 if tone=='danger' else 15,600 if tone in ('danger','primary') else 400)
            bb=d.textbbox((0,0),e['text'],font=f,anchor='lt'); tw=bb[2]-bb[0]; th=bb[3]-bb[1]
            assert tw<=w-10,(CURRENT,e['text'],tw,w)
            d.text((x+(w-tw)/2,y+(h-th)/2),e['text'],font=f,fill=fg,anchor='lt')
    return im

def item_html(e):
    x,y,w,h=e['x'],e['y'],e['w'],e['h']
    geometry=f'left:{x}px;top:{y}px;'+(f'width:{w}px;' if w else '')+(f'height:{h}px;' if h else '')
    if e['kind']=='box':
        source=f' data-source="{e["source"]}"' if e.get('source') else ''
        return f'<div class="shape"{source} style="{geometry}background:{e["fill"]};border-radius:{e["radius"]}px;"></div>'
    if e['kind']=='line': return f'<div class="shape" style="{geometry}background:{e["color"]}"></div>'
    if e['kind']=='progress': return f'<div class="progress-track" style="{geometry}"><div class="progress-value"></div></div>'
    if e['kind']=='text':
        source=f' data-source="{e["source"]}"' if e.get('source') else ''
        return f'<div class="label"{source} style="{geometry}font-size:{e["size"]}px;color:{e["color"]};font-weight:{e["weight"]};text-align:{e["align"]}">{html.escape(e["text"])}</div>'
    attrs=f'data-action="{e["action"] or ""}" data-target="{e["target"] or ""}" data-event="{e["event"] if e["event"] is not None else ""}" data-default="{str(e["default"]).lower()}"'
    return f'<button id="{e["id"]}" class="touch tone-{e["tone"]}" style="{geometry}" {attrs}{" disabled" if e["disabled"] else ""}>{html.escape(e["text"])}</button>'

def build():
    global ALL,CURRENT
    (ROOT/'previews').mkdir(exist_ok=True); (ROOT/'resources'/'backgrounds').mkdir(parents=True,exist_ok=True)
    screens=[]; buttons=[]; sections=[]; images=[]; glyphs=set(chr(x) for x in range(32,127))
    runtime_glyphs=ROOT/'resources/runtime_text_glyphs.txt'
    if runtime_glyphs.exists():glyphs.update(runtime_glyphs.read_text(encoding='utf-8'))
    for index,(key,title,short) in enumerate(PAGES):
        CURRENT=key; ALL=[]
        chrome(key,title); BUILDERS[key]()
        items=ALL.copy(); im=draw_page(items); images.append(im)
        preview=f'previews/{index:02d}_{key}.png'; im.save(ROOT/preview)
        bg=draw_page(items,True)
        for ext in ('bmp','jpg'):
            target=ROOT/f'resources/backgrounds/{index:02d}_{key}.{ext}'
            bg.save(target,quality=95) if ext=='jpg' else bg.save(target)
        screens.append({'design_id':index,'key':key,'name':title,'physical_page_id_status':'proposal_only',
                        'firmware_page_id':'not_equivalent','preview':preview,'elements':items})
        for e in items:
            if 'text' in e: glyphs.update(e['text'])
            if e['kind']=='button':
                buttons.append({'design_page':index,'page_key':key,'control_id':e['id'],'label':e['text'],
                                'x':e['x'],'y':e['y'],'width':e['w'],'height':e['h'],'disabled':e['disabled'],
                                'preview_action':e['action'] or '', 'preview_target':e['target'] or '',
                                'existing_key_code':'' if e['event'] is None else e['event'],
                                'wire_vp':'0x5000 (2 words)' if e['event'] is not None else '',
                                'binding_status':'existing_contract_bridge_missing' if e['event'] is not None else 'unimplemented' if e['disabled'] else 'preview_navigation_only',
                                'note':e['note'] or ''})
        sections.append(f'<section class="screen-page" id="page-{key}" data-page="{key}" aria-label="{title}"{" hidden" if index else ""}>'+''.join(map(item_html,items))+'</section>')
    data={'target':{'model':'DMG80480T070_09WTC','size':[800,480],'orientation':'landscape'},
          'source_commit':'c2681a1d88fa1f1a4f46a712d597bd4d47342e76','is_flashable':False,
          'connection':'none','pages':screens,'buttons':buttons}
    (ROOT/'design.json').write_text(json.dumps(data,ensure_ascii=False,indent=2),encoding='utf-8')
    with (ROOT/'touch_map.csv').open('w',encoding='utf-8-sig',newline='') as fp:
        writer=csv.DictWriter(fp,fieldnames=buttons[0].keys()); writer.writeheader(); writer.writerows(buttons)
    (ROOT/'resources'/'unicode_glyphs.txt').write_text(''.join(sorted(glyphs)),encoding='utf-8')
    template=(ROOT/'preview.template.html').read_text(encoding='utf-8')
    assert template.count('<!--SCREENS-->')==1
    (ROOT/'preview.html').write_text(template.replace('<!--SCREENS-->',''.join(sections)),encoding='utf-8')
    sheet=Image.new('RGB',(1600,1440),COL['bg'])
    for i,im in enumerate(images[:6]): sheet.paste(im,((i%2)*800,(i//2)*480))
    sheet.save(ROOT/'overview.png')
    geometry=[]
    for b in buttons:
        assert b['width']>=44 and b['height']>=44,(b['control_id'],'small touch target')
        assert b['x']>=0 and b['y']>=0 and b['x']+b['width']<=W and b['y']+b['height']<=H
    for t in TEXT_CHECKS:
        if t['x']<0 or t['right']>W or t['bottom']>H: geometry.append(t)
    assert not geometry,geometry
    files=[p for p in ROOT.rglob('*') if p.is_file() and p.name not in ('manifest.json','validation.json') and 'qa' not in p.relative_to(ROOT).parts and '__pycache__' not in p.parts]
    manifest={p.relative_to(ROOT).as_posix():{'bytes':p.stat().st_size,'sha256':hashlib.sha256(p.read_bytes()).hexdigest()} for p in files}
    (ROOT/'manifest.json').write_text(json.dumps(manifest,indent=2),encoding='utf-8')
    report={'pages':len(screens),'previews':len(images),'backgrounds_bmp':len(images),'backgrounds_jpg':len(images),
            'touch_targets':len(buttons),'min_target':[44,44],'text_out_of_bounds':geometry,
            'hardware_connected':False,'flashable_project':False,'firmware_files_modified':False}
    (ROOT/'validation.json').write_text(json.dumps(report,indent=2),encoding='utf-8')
    print(json.dumps(report,indent=2))

if __name__=='__main__': build()
