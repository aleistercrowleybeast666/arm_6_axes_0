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
        if background and e.get('preview_only'): continue
        if e['kind']=='box':
            d.rounded_rectangle((x,y,x+w-1,y+h-1),e['radius'],fill=e['fill'],outline=e.get('line'))
        elif e['kind']=='line': d.line((x,y,x+w,y),fill=e['color'])
        elif e['kind']=='progress':
            d.rounded_rectangle((x,y,x+w,y+h),5,fill=COL['off'])
            if not background and e.get('value',0)>0:d.rounded_rectangle((x,y,x+w*e['value']/100,y+h),5,fill=COL['blue'])
        elif e['kind']=='text':
            if background and e.get('source'): continue
            f=font(e['size'],e['weight']); value=e['text']
            bounds=d.textbbox((0,0),value,font=f,anchor='lt'); tw=bounds[2]-bounds[0]
            tx=x+(w-tw)/2 if w and e['align']=='center' else x
            d.text((tx,y),value,font=f,fill=e['color'],anchor='lt')
            TEXT_CHECKS.append({'page':CURRENT,'text':value,'x':tx,'right':tx+tw,'y':y,'bottom':y+bounds[3]-bounds[1]})
        elif e['kind']=='button':
            if e.get('source','').startswith('file-') and (background or not e['text']): continue
            tone=e['tone']; disabled=e['disabled']
            fill=COL['off'] if disabled else {'primary':COL['bluefill'],'danger':COL['redfill'],'nav-active':COL['bluefill'],'nav':COL['sidebar']}.get(tone,COL['panel'])
            fg=COL['dim'] if disabled else COL['red'] if tone=='danger' else COL['white']
            d.rounded_rectangle((x,y,x+w-1,y+h-1),8,fill=fill)
            if tone in ('danger','primary'): d.rounded_rectangle((x,y,x+w-1,y+h-1),8,outline=COL['red'] if tone=='danger' else COL['blue'])
            if background and e.get('source'): continue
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
    if e['kind']=='progress': return f'<div class="progress-track" style="{geometry}"><div class="progress-value" style="width:{e.get("value",0)}%"></div></div>'
    if e['kind']=='text':
        source=f' data-source="{e["source"]}"' if e.get('source') else ''
        return f'<div class="label"{source} style="{geometry}font-size:{e["size"]}px;color:{e["color"]};font-weight:{e["weight"]};text-align:{e["align"]}">{html.escape(e["text"])}</div>'
    if not e['text'] and e.get('source','').startswith('file-'): geometry+='opacity:0;'
    attrs=f'data-action="{e["action"] or ""}" data-target="{e["target"] or ""}" data-event="{e["event"] if e["event"] is not None else ""}" data-default="{str(e["default"]).lower()}"'
    return f'<button id="{e["id"]}" class="touch tone-{e["tone"]}" style="{geometry}" {attrs}{" disabled" if e["disabled"] else ""}>{html.escape(e["text"])}</button>'

