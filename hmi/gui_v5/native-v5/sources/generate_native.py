"""Generate DGUS native editable source from a real editor-created NRBF sample.

This does NOT compile 13/14.bin, a font, or an ICL. Open DWprj.hmi in DGUS
V7.651, inspect all pages, and use the actual editor's Generate command.
No vendor DLLs are loaded or executed by this script.
"""
from __future__ import annotations
import argparse
import csv
import hashlib
import json
from pathlib import Path
import shutil
import importlib.util
from nrbf import Reader, Writer, Cloner

PAGES=['operations','files','start-confirm','delete-confirm','running','recording','result','developer','single-axis']
ACTION_SET={*range(0x70,0x7C),4,6,16,17,*range(32,36),*range(48,51),*range(64,67),*range(80,83),*range(96,99)}


def copy_file(source,destination):
    if source.resolve()!=destination.resolve(): shutil.copy2(source,destination)


def read_csv(path):
    with path.open(encoding='utf-8-sig',newline='') as f: return list(csv.DictReader(f))


def config_class(p, rectangle):
    c=p.resolve(p.fields(rectangle)['ConfigVar'])
    return p.metadata[c['metadata']]['name'] if c['record']==1 else c['name']


def templates(p):
    out={}
    for r in list(p.objects.values()):
        meta=p.metadata[r['metadata']] if r['record']==1 else r
        if meta.get('name')!='BizDraw.Objects.DrawRectangle': continue
        cls=config_class(p,r)
        if cls.endswith('.Key_DO_Ret'): out['touch']=r
        elif cls.endswith('.TextShow'): out['text']=r
        elif cls.endswith('.DataTextShow'):
            out['number']=r
        elif 'number' not in out and cls.startswith('BizDraw.ConfigShow.'):
            f=p.fields(p.resolve(p.fields(r)['ConfigVar']))
            if 'Integer_Digits' in f or 'Integer' in f or 'V_Int' in f or 'Data_Type' in f or 'Data_Type' in f:
                out['number']=r
    if 'touch' not in out or 'text' not in out:
        raise ValueError('sample must contain real FE08 and Unicode TextShow controls')
    return out


def set_point(p,r,x,y):
    fields=p.fields(r)
    p.set_field(r,'X' if 'X' in fields else 'x',x)
    p.set_field(r,'Y' if 'Y' in fields else 'y',y)


def set_rect(p,r,x,y,w,h):
    for k,v in zip(('x','y','width','height'),(x,y,w,h)): p.set_field(r,k,v)


def placement(p,r,x,y,w,h):
    if min(x,y,w,h)<0 or x+w>800 or y+h>480 or w==0 or h==0:
        raise ValueError(('invalid control bounds',x,y,w,h))
    fields=p.fields(r)
    set_rect(p,p.resolve(fields['Rectangle']),x,y,w,h)
    cfg=p.resolve(fields['ConfigVar'])
    cf=p.fields(cfg)
    if 'AreaStart' in cf:
        set_point(p,p.resolve(cf['AreaStart']),x,y)
        set_point(p,p.resolve(cf['AreaEnd']),x+w,y+h)
    if 'DrawRect' in cf: set_rect(p,p.resolve(cf['DrawRect']),x,y,w,h)
    if 'Var_Position' in cf: set_point(p,p.resolve(cf['Var_Position']),x,y)
    if 'Text_Start' in cf:
        set_point(p,p.resolve(cf['Text_Start']),x,y)
        set_point(p,p.resolve(cf['Text_End']),x+w,y+h)
    return cfg


def rgb565(text):
    r,g,b=bytes.fromhex(text.lstrip('#'))
    return ((r>>3)<<11)|((g>>2)<<5)|(b>>3)


def add_native(p, cloner, template, records):
    r,extra=cloner.control(template)
    records.extend([r,*extra])
    return r


def find_element(design,view,source,x,y):
    vs=next(v for v in design['views'] if v['key']==view)
    choices=[e for e in vs['elements'] if e.get('source')==source]
    if choices: return min(choices,key=lambda e:abs(e['x']-x)+abs(e['y']-y))
    return {}


def text_box(row):
    x,y=int(row['x']),int(row['y']); w,h=int(row['width']),int(row['height'])
    src=row['source']
    if not w:
        if src=='control': w=184
        elif src=='motors': w=176
        elif src=='pressure': w=176
        elif src=='storage': w=160
        elif src=='output-state': w=560
        elif src in ('chosen-short','chosen-continuation'): w=256
        elif x>=512: w=768-x
        elif row['view'] in ('start-confirm','delete-confirm') and x==144: w=512
        else: w=752-x
    if src=='message':
        # 32 Unicode code points must fit without overlaying the next button.
        # The 240px operation panel permits two 16px lines before y=255.
        h=34 if x>=512 else (20 if row['view'] in ('running','recording','result') else 48)
    elif src.startswith('file-') and src[-1:].isdigit():
        # No half-width ASCII guarantee is stated for Unicode mode5. Keep
        # two full 16px lines inside the unchanged 44px touch target.
        x+=8; y+=4; w-=16; h=36
    return x,y,w,h


def build_page(sample:bytes, page:int, touches, widgets, design, font:int, fontsize:int):
    p=Reader(sample).parse(); ts=templates(p); cloner=Cloner(p); new=[]; active=[]; manifest=[]; skipped=[]
    page_name=PAGES[page]
    page_touches=[row for row in touches if row['view']==page_name and row['exclude_from_native']=='False']
    for index,row in enumerate(page_touches):
        action=int(row['existing_key'])
        if action!=5 and action not in ACTION_SET: raise ValueError(('unsupported action',action,row))
        r=add_native(p,cloner,ts['touch'],new)
        x,y,w,h=(int(row[k]) for k in ('x','y','width','height'))
        c=placement(p,r,x,y,w,h)
        source=0x60A0 if action==5 else 0x6000+action*0x20
        on=source if action==5 else source+0x10
        for k,v in {'Pic_Id':page,'Pic_Next':-1,'Pic_On':-1,'tp_code':0xFE08,
                    'TP_ON':1,'TP_ON_C':0,'TP_OFF':1,
                    'VP1S':on,'VP1T':0x5600,'LEN1':24,
                    'VP2S':0,'VP2T':0x5600,'LEN2':0,
                    'VP3S':source,'VP3T':0x5600,'LEN3':24}.items(): p.set_field(c,k,v)
        p.set_field(c,'VarName',cloner.string(row['id']))
        # Never persist a valid session/permit in 22.bin. MCU populates source.
        p.set_field(c,'DataConfig',cloner.string(''))
        for k in ('ini1','ini2','ini3'): p.set_field(c,k,{'record':10})
        active.append(r)
        # Actual V7.651 compiler emits same-page touch Items in reverse order.
        manifest.append({'kind':'touch','id':row['id'],'action':action,'touch_ordinal':len(page_touches)+1-index,
                         'source_on':f'{on:04X}','source_off':f'{source:04X}','target':'5600',
                         'length_bytes':24,'hold_mode':0,'control_bit':row['control_bit'],
                         'requires_runtime_permission':action!=5})
    # Non-business keyed helper. Ordinary system VP copy is documented via the
    # shared RAM map and FE08/D4 interfaces; physical behaviour remains an
    # explicit screen acceptance assumption, never a software-only guarantee.
    r=add_native(p,cloner,ts['touch'],new)
    c=placement(p,r,0,0,2,2)
    for k,v in {'Pic_Id':page,'Pic_Next':-1,'Pic_On':-1,'tp_code':0xFE08,
                'Keying':True,'KeyCode':0xE0,'TP_ON':1,'TP_ON_C':0,'TP_OFF':0,
                'VP1S':0x0014,'VP1T':0x574A,'LEN1':4,
                'VP2S':0,'VP2T':0x574A,'LEN2':0,
                'VP3S':0,'VP3T':0x574A,'LEN3':0}.items():p.set_field(c,k,v)
    p.set_field(c,'VarName',cloner.string(f'page-proof-{page}'))
    p.set_field(c,'DataConfig',cloner.string(''))
    for k in ('ini1','ini2','ini3'):p.set_field(c,k,{'record':10})
    active.append(r)
    manifest.append({'kind':'page_proof_helper','id':f'page-proof-{page}','touch_ordinal':1,
                     'key_control':'E0','source':'0014','target':'574A','length_bytes':4,
                     'press_mode':1,'hold_mode':0,'release_mode':0,'business_event':False})
    for row in widgets:
        if row['view']!=page_name: continue
        if page_name in ('start-confirm','delete-confirm') and row['source'] not in ('link-state','output-state'):
            if not (int(row['x'])==144 and row['source'] in ('chosen-name','delete-name','message')):
                skipped.append({'source':row['source'],'reason':'under modal artwork; omit underlying native display to prevent painting over modal'})
                continue
        numeric=[]
        if row['source']=='slider-value':
            numeric=[(0x5800,636,258,80,24,4)]
        elif row['source']=='link-state':
            numeric=[(0x7527,646,22,24,19,1)]
        elif row['source']=='file-page':
            numeric=[(0x7514,382,220,40,20,3),(0x7515,440,220,40,20,3)]
        elif row['source']=='progress':
            numeric=[(0x7516,206,260,64,25,3)]
        elif row['source']=='samples':
            numeric=[(0x7517,168,230,96,25,5)]
        if numeric:
            if 'number' not in ts: raise ValueError('numeric binding requires editor-created DataTextShow sample')
            for vp,x,y,w,h,digits in numeric:
                r=add_native(p,cloner,ts['number'],new); c=placement(p,r,x,y,w,h)
                for k,v in {'Var_Point':vp,'Desc_Point':0xFFFF,'Sp_Mode':True,
                            'Lib_Id':0,'FontSize':16,'Align':0,'N_Int':digits,'N_Dot':0,
                            'VarType':5,'V_Len':0,'Color':rgb565('#EEF4FC')}.items(): p.set_field(c,k,v)
                p.set_field(c,'Var_Name',cloner.string(page_name+'-'+row['source']+'-'+f'{vp:04X}'))
                p.set_field(c,'DataConfig',cloner.string('0'))
                p.set_field(c,'String_Uint',cloner.string(''))
                sc=p.resolve(p.fields(c)['ShowColor'])
                p.set_field(sc,'value',0xFFEEF4FC);p.set_field(sc,'knownColor',0);p.set_field(sc,'state',2)
                active.append(r)
                manifest.append({'kind':'uint16_number','source':row['source'],'vp':f'{vp:04X}',
                                 'font_id':0,'font_size':16,'digits':digits,'bounds':[x,y,w,h]})
            continue
        if not row['vp'].startswith('0x'):
            skipped.append({'source':row['source'],'reason':'derived expression requires explicit native/MCU mapping'})
            continue
        vp=int(row['vp'],16)
        if vp>=0x5500:
            skipped.append({'source':row['source'],'reason':'numeric VP requires actual numeric native sample','vp':row['vp']})
            continue
        # Production v0301 display blocks prepend a 10-word session/permit
        # marker and use a 0x30-word stride. Legacy GUI CSV remains a logical
        # v0200 fixture; native controls must never display marker words.
        if 0x5300<=vp<=0x5480 and (vp-0x5300)%0x20==0:
            vp=0x700A+((vp-0x5300)//0x20)*0x30
        else: raise ValueError(('unsupported production text VP',row))
        r=add_native(p,cloner,ts['text'],new)
        x,y,w,h=text_box(row); c=placement(p,r,x,y,w,h)
        el=find_element(design,page_name,row['source'],int(row['x']),int(row['y']))
        color=rgb565(el.get('color','#EEF4FC'))
        for k,v in {'Var_Point':vp,'Desc_Point':0xFFFF,'Sp_Mode':True,'Text_Length':64,'DataLen':64,
                    'Font0_Id':0,'Font1_Id':font,'FontX_Dot':fontsize,'FontY_Dot':fontsize,
                    'Encode_Mode':5,'Hor_Dis':0,'Ver_Dis':0,'Color':color,
                    'duiqi':0,'verticalDuiqi':0,'IsAdjust':False}.items(): p.set_field(c,k,v)
        p.set_field(c,'Var_Name',cloner.string(page_name+'-'+row['source']))
        p.set_field(c,'DataConfig',cloner.string(''))
        # Sync editor foreground colour to the runtime RGB565 colour.
        sc=p.resolve(p.fields(c)['ShowColor'])
        p.set_field(sc,'value',int(el.get('color','#EEF4FC').replace('#','FF'),16))
        p.set_field(sc,'knownColor',0); p.set_field(sc,'state',2)
        active.append(r)
        manifest.append({'kind':'unicode_text','source':row['source'],'vp':f'{vp:04X}',
                         'font_id':font,'font_size':fontsize,'length_bytes':64,'bounds':[x,y,w,h]})
    if page_name=='single-axis':
        r=add_native(p,cloner,ts['touch'],new)
        c=placement(p,r,64,225,672,60)
        # Official editor discriminator: 4=DragManager; 11 forces Key_DO_Ret cast.
        p.set_field(r,'f13Type',4)
        m=p.metadata[c['metadata']] if c['record']==1 else c
        # InputBase.GetObjectData first 15 fields, then DragManager.GetObjectData.
        names=m['names'][:15]+['Var_Point','Adj_Mode','Adj_Area_Start','Adj_Area_End','V_Begin','V_End','FEorFD']
        types=m['types'][:15]+[0,0,4,4,0,0,0]
        infos=m['infos'][:15]+[14,2,['BizDraw.ConfigInput.Cpoint',2],['BizDraw.ConfigInput.Cpoint',2],7,7,1]
        point_meta=next(k for k,v in p.metadata.items() if v['name']=='BizDraw.ConfigInput.Cpoint')
        def point(x,y):
            return {'record':1,'id':cloner.allocate(-1),'metadata':point_meta,'values':[x,y]}
        values=c['values'][:15]+[0x5800,0,point(64,225),point(736,285),0,1000,False]
        ident=c['id'];c.clear();c.update(record=5,id=ident,name='BizDraw.ConfigInput.DragManager',library=2,names=names,types=types,infos=infos,values=values)
        p.metadata[ident]=c
        for k,v in {'Pic_Id':page,'Pic_Next':-1,'Pic_On':-1,'tp_code':0xFD03,'Keying':False,'DataLen':2}.items():p.set_field(c,k,v)
        p.set_field(c,'VarName',cloner.string('axis-target-draft-5800'))
        p.set_field(c,'DataConfig',cloner.string('0'))
        active.append(r)
        for entry in manifest:
            if 'touch_ordinal' in entry:entry['touch_ordinal']+=1
        manifest.append({'touch_ordinal':1,'kind':'drag_input','id':'axis-target-slider','class':'BizDraw.ConfigInput.DragManager','code':'FD03','vp':'5800','range':[0,1000],'unit':'normalized','mode':0,'bounds':[64,225,672,60],'no_direct_motion_authority':True,'source_evidence':'vendor DwinTerminal.dll DragManager.GetObjectData/GetByte static IL'})
    root=p.objects[p.records[0]['root']]; rf=p.fields(root)
    p.set_field(root,'ImageIndex',page)
    graphics=p.resolve(rf['Items']); gf=p.fields(graphics)
    items=p.resolve(gf['List`1+_items'])
    items['lengths']=[len(active)]; items['values']=[{'record':9,'ref':r['id']} for r in active]
    p.set_field(graphics,'List`1+_size',len(active)); p.set_field(graphics,'List`1+_version',len(active))
    p.records[-1:-1]=new
    data=Writer(p).write()
    check=Reader(data).parse()
    require_ids=[abs(i) for i in check.objects]
    assert len(require_ids)==len(set(require_ids)), 'NRBF object ID magnitudes must be unique'
    cg=check.resolve(check.fields(check.objects[check.records[0]['root']])['Items'])
    assert check.fields(cg)['List`1+_size']==len(active)
    return data,{'page':page,'name':page_name,'controls':manifest,'skipped':skipped}


def caption_background(source, destination, page, drawing):
    from PIL import Image,ImageDraw
    im=Image.open(source).convert('RGB'); d=ImageDraw.Draw(im)
    if page>=7:
        im.save(destination); return
    # This is a last-known handshake result, never a claim of live RX watchdog.
    d.rounded_rectangle((566,19,775,45),8,fill=drawing.COL['off'])
    d.text((574,22),'最近握手',font=drawing.font(12),fill=drawing.COL['muted'],anchor='lt')
    d.text((677,22),'0未完成 1已完成',font=drawing.font(11),fill=drawing.COL['muted'],anchor='lt')
    if page==1:
        d.text((330,220),'页码',font=drawing.font(12),fill=drawing.COL['muted'],anchor='lt')
        d.text((427,220),'/',font=drawing.font(14),fill=drawing.COL['muted'],anchor='lt')
    if page==4:
        d.text((32,260),'执行进度（百分比）',font=drawing.font(16),fill=drawing.COL['white'],anchor='lt')
    if page==5:
        d.text((32,230),'已记录采样数',font=drawing.font(16),fill=drawing.COL['white'],anchor='lt')
    im.save(destination)


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--sample',type=Path,required=True)
    ap.add_argument('--blank',type=Path,required=True)
    ap.add_argument('--gui-root',type=Path,required=True)
    ap.add_argument('--output',type=Path,required=True)
    ap.add_argument('--font-id',type=int,default=23)
    ap.add_argument('--font-size',type=int,default=16)
    args=ap.parse_args()
    if args.output.resolve() in (args.sample.parent.resolve(),args.gui_root.resolve()):
        raise ValueError('output must not overwrite template/source GUI directory')
    sample=args.sample.read_bytes()
    test=Reader(sample).parse()
    assert Reader(Writer(test).write()).parse().summary()==test.summary()
    design=json.loads((args.gui_root/'design.json').read_text(encoding='utf-8'))
    touches=read_csv(args.gui_root/'touch_map.csv'); widgets=read_csv(args.gui_root/'widget_bindings.csv')
    spec=importlib.util.spec_from_file_location('arm_gui_drawing',args.gui_root/'drawing.py')
    drawing=importlib.util.module_from_spec(spec);spec.loader.exec_module(drawing)
    for d in ('TFT','DWIN_SET','ICON','image','sources/templates'):
        (args.output/d).mkdir(parents=True,exist_ok=True)
    copy_file(args.sample,args.output/'sources/templates/00_fe08_unicode_numeric.tft')
    copy_file(args.blank,args.output/'sources/templates/DWprj.tft')
    copy_file(Path(__file__),args.output/'sources/generate_native.py')
    copy_file(Path(__file__).with_name('nrbf.py'),args.output/'sources/nrbf.py')
    copy_file(args.blank,args.output/'DWprj.tft')
    pages=[]
    for i,name in enumerate(PAGES):
        data,manifest=build_page(sample,i,touches,widgets,design,args.font_id,args.font_size)
        filename=f'{i:02d}_{name}.bmp'
        (args.output/'TFT'/f'{filename}.tft').write_bytes(data)
        caption_background(args.gui_root/'resources/backgrounds'/filename,args.output/'DWIN_SET'/filename,i,drawing)
        pages.append(manifest)
    ini='[INIT]\r\nPICFIX=1\r\nVARCount=64\r\nVersion=0\r\nProVersion=651\r\nSCREENDSIZE=800X480\r\nSPADDRESS=5000\r\n[IMG]\r\n'
    ini+=''.join(f'{i:02d}={i:02d}_{name}.bmp\r\n' for i,name in enumerate(PAGES))
    (args.output/'DWprj.hmi').write_bytes(ini.encode('ascii'))
    report={'generated_source_only':True,'native_compile_verified':False,
            'sample_sha256':hashlib.sha256(sample).hexdigest(),'target_vp':'5600','protocol':'0301',
            'source_off_formula':'6000+action*20h','source_on_formula':'source_off+10h',
            'stop_source':'60A0','font_id':args.font_id,'font_size':args.font_size,
            'page_proof_assumptions':['FE08 reads live system RAM at0014/0015','D4 keyed E0 dispatches the active page helper','No physical screen proof yet; unsupported/missing/busy must deny permission'],
            'pages':pages,'missing':['Actual DGUS Generate + reopen QA','Unicode font BIN','ICL image library','T5LCFG configuration + memory audit']}
    (args.output/'NATIVE_SOURCE_MANIFEST.json').write_text(json.dumps(report,ensure_ascii=False,indent=2),encoding='utf-8')
    (args.output/'README.md').write_text('''# 六轴机械臂 DGUS 原生工程

目标：DMG80480T070_09WTC，800×480，DGUSII，RS232/UART2。此目录包含实际 DGUS V7.651 保存的模板，以及按该模板的 NRBF 格式生成的可编辑页面源。脚本不加载或运行供应商 DLL。

## 已有源与诚实验收范围

- `DWprj.hmi`、根模板 `DWprj.tft`、`TFT/*.tft`：7张实际图片模板，逻辑主页面仍为“执行动作 / 设备与文件”。
- 37个有效业务 FE08 控件，以及每页1个只读页面证明helper（共7个，合计44个触控描述），26个 Unicode 文本和11个数值显示。未生成28个底图重复或预览触控。确认框遮住的底层动态文字也不再绘制，避免覆盖弹窗。
- `NATIVE_SOURCE_MANIFEST.json` 记录逐控件映射。生成器总将 `native_compile_verified` 设为false；只有实际官方编译与独立13/14核验后才可改true。即使该项true，也只证明配置二进制，不表示字库/ICL/CFG整套资源或实屏验收完成。
- `sources/templates` 是实际编辑器保存的二进制模板；`sources/generate_native.py` 与 `sources/nrbf.py` 可复现这些页面，不执行 .NET 反序列化。

## 本轮协议接线

FE08 target均为VP5600，按下和松手独立回传24字节/12word，持续按压模式为0。普通动作OFF source=0x6000+action*0x20，ON=OFF+0x10。STOP两端均指向0x60A0。所有控件无自行跳页；MCU控制当前页面和许可。需要CFG05.4自动上传=1，UART CRC模式必须与MCU构建一致。

生产版本0301的显示区为文本VP=0x700A+row*0x30、状态VP=0x750A+offset。每块之前10word为MCU写入的会话128bit与许可32bit标记；显示控件不能读到标记区。原`gui_v2` CSV里的5300/5500是0200历史逻辑夹具，不能直接作为本生产工程地址；本生成器明确执行转换，manifest记录最终地址。

### 页面证明helper的依据与实屏假设

7个helper都启用Key CT=E0；首次触发从只读系统VP0014复制4字节（PIC_Now、GUI_Status）到VP574A，持续/松手均不返回，无跳页和按下特效。它们不写VP5600，也不触发任何业务动作。MCU需先用同一帧把新nonce128+permit32以及FFFF/FFFF写入5740，再以D4 `[5AA5,0004,FFE0,0001]` 触发，最后完整读取5740的12word。旧应答tag、不匹配页、GUI忙、未触发或不支持读值都必须保持许可无效。

依据：[迪文官方T5L DGUSII指南V2.921](https://ecdn6.globalso.com/upload/p/1355/source/2026-03/T5L_DGUSII-Application-Development-Guide-V2.921.pdf)，§2.6（印刷16页）统一RAM与系统变量地址空间，§5.1（印刷50页）0014/0015定义，§5.1（印刷65页）D4键控模拟，§6.8（印刷107至109页）源VP复制。该方案是上述文档能力的组合推导；官方没有在所读材料直接给出0014→用户VP的实物示例。**FE08读取实时系统值、E0只调度当前页以及虚拟触控时序仍须实屏确认，不能用离线mock代替。** 不支持时应拒绝发放运动许可，而不是退回无tag的0014应答。该helper不能声称是硬件急停或电机安全认证。

不要在22.bin持久化有效会话/许可。此源不伪造22.bin；上电变量默认零，MCU建立会话后才填充事件源。屏幕先于MCU上电时，STOP源也暂时为零，必须等MCU写入合法常量；这只是软件停止请求，不是硬件急停。链路丢包时无法保证软件停止送达。

右上角显示“最近握手”及0未完成/1已完成，反映最后写入结果，**不是**屏端自主运行的实时RX失联看门狗。MCU的会话/许可/超时和默认输出禁用仍是执行校验。屏幕无法仅靠这个数值证明当前连线完整。

## 字库与资源

动态中文使用标准0x11文本，Unicode编码5、64字节长度、Font1=23、16×16点阵。0号字库仅用于数字。静态中文已在背景图中。

**Font23对应的实际Unicode字库仍需官方工具生成/确认。** 16×16完整Unicode单色库理论2MiB（23至30号槽）；以实际字库大小核算，不能覆盖13/14/22或背景库32。未附字库时，不应声称中文动态显示已可用。

尚需在实际DGUS工具生成13/14.bin、背景ICL、CFG并核验。此脚本不会生成伪造的13/14/ICL下载文件。CFG须保持正确屏幕型号/方向/电容触摸设置，不应将通用默认CFG不加核对地当作成品。下载或内核升级不在本轮自动执行范围。

## 复现源（编辑器必须关闭）

在此目录执行：

```powershell
python sources/generate_native.py --sample sources/templates/00_fe08_unicode_numeric.tft --blank sources/templates/DWprj.tft --gui-root ../gui_v2 --output .
```

需要本机Python/Pillow及现有 `gui_v2/drawing.py` 的字体读取路径。不要在有未保存编辑器修改时运行。生成后，用DGUS打开 `DWprj.hmi`，逐页检查，再在实际工具执行生成配置/ICL。不要把设计PNG或NRBF源误称为已验收的屏幕烧录固件。

重新生成源后必须重新在官方工具Generate并核验，不能继续使用目录中残留的旧13/14.bin。实际V7.651会把同页触控按源Items逆序写入13.bin，manifest的touch_ordinal已据真实输出校准。

## 实屏剩余

独立按下/松手回传、拖出按钮边界/长按、多点电容触摸、两端分别重启、丢包与重连、字体实际字形/裁切、整屏资源容量及MCU/屏幕CRC一致性，都需用户实屏验证。工程不自动连接串口、不烧录、不启动电机。
''',encoding='utf-8')
    template = Path(__file__).with_name('README.template.md')
    if template.exists(): (args.output/'README.md').write_text(template.read_text(encoding='utf-8'),encoding='utf-8')
    print(json.dumps({'output':str(args.output),'pages':len(pages),
                      'touches':sum(sum(c['kind']=='touch' for c in p['controls']) for p in pages),
                      'page_helpers':sum(sum(c['kind']=='page_proof_helper' for c in p['controls']) for p in pages),
                      'unicode_texts':sum(sum(c['kind']=='unicode_text' for c in p['controls']) for p in pages),
                      'numeric_fields':sum(sum(c['kind']=='uint16_number' for c in p['controls']) for p in pages),
                      'skipped':sum(len(p['skipped']) for p in pages),'compiled':False},ensure_ascii=True))


if __name__=='__main__': main()
