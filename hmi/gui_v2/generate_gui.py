"""Two main pages, confirmations and in-place operation states; no device connection."""
from pathlib import Path
import csv,hashlib,json
from PIL import Image
import drawing as d

ROOT=Path(__file__).resolve().parent
VIEWS=[('operations','执行动作'),('files','设备与文件'),('start-confirm','启动确认'),
       ('delete-confirm','删除确认'),('running','执行中'),('recording','录制中'),('result','操作结果'),('files-populated','文件列表示例')]
def text(*a,**kw):return d.text(*a,**kw)
def box(*a,**kw):return d.box(*a,**kw)
def button(*a,command=None,**kw):
    action=a[5] if len(a)>5 else None
    target=a[6] if len(a)>6 else None
    events={'start':0x30,'start-yes':0x31,'cancel':0x32,'refresh':0x40,'file-prev':0x41,'file-next':0x42,
            'use-file':0x60,'delete':0x61,'delete-confirmed':0x62,'stop':5,'save-record':6,'cancel-record':4,'back-result':0x32}
    if action=='nav': event=0x10 if target=='operations' else 0x11
    elif action=='choose': event=0x20+['回待机','小蛋糕','中蛋糕','大蛋糕'].index(target)
    elif action=='file-row': event=0x50+int(target)
    else: event=events.get(action,kw.get('event'))
    kw['event']=event
    e=d.button(*a,**kw);e['business_command']=command or '';return e

def chrome(page):
    box(0,0,800,480,'bg',0)
    text(24,17,'六轴机械臂',23,weight=600)
    d.chip(566,19,210,'离线设计预览 · 未连接设备');d.ALL[-1]['source']='link-state'
    button(16,64,376,44,'执行动作','nav','operations',tone='primary' if page!='files' else 'secondary')
    button(408,64,376,44,'设备与文件','nav','files',tone='primary' if page=='files' else 'secondary')
    box(0,412,800,68,'sidebar',0)
    text(24,425,'当前输出已锁定',15,'amber',weight=600,source='output-state')
    text(24,453,'软件停止不替代硬件急停，停止后不会自动继续',12,'muted')
    button(608,422,176,46,'软件停止','stop',tone='danger',event=5,command='CMD_SOFT_STOP')

def operations():
    box(16,124,480,272)
    text(32,138,'选择要执行的动作',18,weight=600)
    for i,name in enumerate(['回待机','小蛋糕','中蛋糕','大蛋糕']):
        button(32,171+i*47,448,44,name,'choose',name,tone='primary' if i==0 else 'secondary',
               command=['CMD_GO_HOME','CMD_EXEC_FACTORY_SMALL','CMD_EXEC_FACTORY_MEDIUM','CMD_EXEC_FACTORY_LARGE'][i])
    text(32,371,'个人轨迹可在“设备与文件”中选择',12,'muted')
    box(512,124,272,272)
    text(528,140,'已选择的动作',14,'muted')
    text(528,172,'回待机',18,weight=600,source='chosen-short')
    text(528,197,'',16,source='chosen-continuation')
    text(528,217,'启动条件未满足，请检查设备',13,'amber',source='message')
    button(528,255,240,48,'开始执行','start',tone='primary')
    text(528,330,'轨迹录制暂不开放',15,'amber')
    text(528,361,'需要先完成真实手拖适配',12,'muted')

def files(populated=False):
    box(16,124,768,70)
    for x,label,value,source in [(32,'控制状态','未就绪','control'),(232,'在线电机','未配置 0/6','motors'),
                               (424,'压力状态','尚未校准','pressure'),(616,'存储卡状态','已就绪（示例）' if populated else '未读取','storage')]:
        text(x,135,label,12,'muted');text(x,158,value,15,weight=600,source=source)
    box(16,210,480,186)
    text(32,216,'个人轨迹文件',18,weight=600)
    text(330,220,'第 1 / 11 页' if populated else '第 1 / 1 页',12,'muted',source='file-page')
    names=['personal_track_00.bin','personal_track_01.bin','personal_track_02.bin']
    for i in range(3):
        button(32,246+i*46,448,44,names[i] if populated else '','file-row',str(i),disabled=not populated,
               tone='primary' if populated and i==0 else 'secondary')
        d.ALL[-1]['source']='file-'+str(i)
    if not populated:text(86,302,'尚无个人轨迹，请刷新列表',16,'muted',source='file-empty')
    box(512,210,272,186)
    button(528,214,240,44,'刷新文件列表','refresh',command='CMD_SCAN_TRACKS')
    button(528,260,240,44,'使用所选轨迹','use-file',disabled=not populated,command='CMD_EXEC_CUSTOM')
    button(528,306,240,44,'删除所选轨迹','delete',disabled=not populated,command='CMD_DELETE_CUSTOM')
    button(528,352,114,44,'上一页','file-prev',disabled=True)
    button(654,352,114,44,'下一页','file-next',disabled=not populated)

def confirmation(delete=False):
    operations() if not delete else files()
    box(0,112,800,298,'bg',0)
    box(120,133,560,255)
    text(144,151,'确认删除这条轨迹？' if delete else '确认开始执行？',24,weight=600)
    text(144,199,'personal_track_00.bin' if delete else '回待机',20,source='delete-name' if delete else 'chosen-name')
    text(144,244,'此操作会删除个人轨迹文件。' if delete else '启动条件未满足，动作不会开始。',14,'amber',source='message')
    button(144,311,244,52,'返回','cancel','files' if delete else 'operations',tone='primary',default=True)
    button(412,311,244,52,'确认删除' if delete else '确认开始', 'delete-confirmed' if delete else 'start-yes',
           disabled=not delete,tone='danger' if delete else 'secondary',command='CMD_DELETE_CUSTOM' if delete else '')

def active(record=False):
    box(16,124,768,272)
    text(32,141,'轨迹录制状态' if record else '操作状态',22,weight=600)
    text(32,188,'以实际关节反馈记录，完成后再保存。' if record else '小蛋糕',18,'muted',source='message' if record else 'chosen-name')
    if not record:text(32,222,'动作执行中，请留意设备状态',18,source='message')
    text(32,230 if record else 260,'已记录 1200 / 4096 点' if record else '执行进度 42%',18,source='samples' if record else 'progress')
    d.el('progress',32,272 if record else 294,736,12,value=29 if record else 42)
    text(32,307 if record else 326,'取消或软件停止将丢弃本次录制。' if record else '执行结束后保持当前位置，不会自动续播。',14,'muted')
    if record:
        button(32,343,350,44,'结束并保存','save-record',tone='primary',event=6,command='CMD_RECORD_FINISH')
        button(418,343,350,44,'取消本次录制','cancel-record',event=4,command='CMD_RECORD_CANCEL')
    else:text(32,367,'软件停止不会撤销已经受理的文件操作。',16,'amber')

def result():
    box(16,124,768,272)
    text(32,143,'操作结果',24,weight=600)
    text(32,190,'Example.bin',18,source='chosen-name')
    text(32,232,'软件停止已请求，文件已删除',18,source='message')
    text(32,275,'停止状态与文件结果分别显示；这里是示例数据。',14,'muted')
    button(32,329,736,48,'返回操作','back-result',tone='primary',default=True,command='CMD_ACKNOWLEDGE')

def build():
    (ROOT/'previews').mkdir(exist_ok=True);(ROOT/'resources/backgrounds').mkdir(parents=True,exist_ok=True)
    screens=[];touch=[];markup=[];images=[]
    for n,(key,title) in enumerate(VIEWS):
        d.CURRENT=key;d.ALL=[];chrome('files' if key in ('files','files-populated','delete-confirm') else 'operations')
        if key=='operations':operations()
        elif key in ('files','files-populated'):files(key=='files-populated')
        elif key.endswith('confirm'):confirmation(key=='delete-confirm')
        elif key=='result':result()
        else:active(key=='recording')
        # Modal content masks earlier body controls; exclude those from interaction/coordinate export.
        items=d.ALL.copy()
        if key.endswith('confirm'):
            cover=next(i for i,e in enumerate(items) if e['kind']=='box' and e['x']==0 and e['y']==112)
            for e in items[:cover]:
                if e['kind']=='button' and e['action']!='stop':e['disabled']=True;e['action']=None
        for e in items:
            if e['kind']=='button':touch.append(dict(view=key,id=e['id'],label=e['text'],x=e['x'],y=e['y'],width=e['w'],height=e['h'],disabled=e['disabled'],action=e['action'] or '',target=e['target'] or '',existing_key='' if e['event'] is None else e['event'],business_command=e['business_command'],wire_status='MCU implemented; native screen token/touch bridge required' if e['event'] is not None else 'display only'))
        im=d.draw_page(items);images.append(im);im.save(ROOT/f'previews/{n:02d}_{key}.png')
        bg=d.draw_page(items,True);bg.save(ROOT/f'resources/backgrounds/{n:02d}_{key}.bmp');bg.save(ROOT/f'resources/backgrounds/{n:02d}_{key}.jpg',quality=95)
        screens.append(dict(key=key,title=title,is_main=key in ('operations','files'),elements=items))
        markup.append(f'<section data-view="{key}" id="view-{key}" class="screen"{" hidden" if n else ""}>'+''.join(d.item_html(e) for e in items)+'</section>')
    data=dict(resolution=[800,480],main_pages=2,views=screens,wire_contract='VP 5020 token/action; status 5500 protocol 0200',is_flashable=False,firmware_gui_adapter_implemented=True)
    (ROOT/'design.json').write_text(json.dumps(data,ensure_ascii=False,indent=2),encoding='utf-8')
    with (ROOT/'touch_map.csv').open('w',encoding='utf-8-sig',newline='') as fp:
        w=csv.DictWriter(fp,fieldnames=touch[0]);w.writeheader();w.writerows(touch)
    (ROOT/'preview.html').write_text((ROOT/'preview.template.html').read_text(encoding='utf-8').replace('<!--SCREENS-->',''.join(markup)),encoding='utf-8')
    overview=Image.new('RGB',(1600,480),d.COL['bg']);overview.paste(images[0],(0,0));overview.paste(images[1],(800,0));overview.save(ROOT/'overview.png')
    states=Image.new('RGB',(1600,1440),d.COL['bg'])
    for i,im in enumerate(images[2:]):states.paste(im,((i%2)*800,(i//2)*480))
    states.save(ROOT/'flow_states.png')
    print(json.dumps({'main_pages':2,'state_templates':6,'preview_images':8,'no_hardware':True}))
if __name__=='__main__':build()
