"""Read-only independent DGUS 48-page source/native verifier. Never generates binaries."""
import argparse,hashlib,json,struct
from pathlib import Path
from collections import Counter
from nrbf import Reader

def req(v,msg):
 if not v:raise AssertionError(msg)
def word(b,n):return struct.unpack_from('>H',b,n)[0]
def rgb(s):
 r,g,b=bytes.fromhex(s.lstrip('#'));return (r>>3)<<11|(g>>2)<<5|(b>>3)
def bounds(b):
 x,y,w,h=b;req(0<=x<x+w<=800 and 0<=y<y+h<=480,'bounds outside 800x480');return (x,y,x+w,y+h)
def overlap(a,b):
 a=bounds(a);b=bounds(b);return min(a[2],b[2])>max(a[0],b[0]) and min(a[3],b[3])>max(a[1],b[1])
def info(f):return {'file':str(f),'bytes':f.stat().st_size,'sha256':hashlib.sha256(f.read_bytes()).hexdigest()}
def read_source(project):
 out={}
 for f in sorted((project/'TFT').glob('*.tft')):
  r=Reader(f.read_bytes()).parse();root=r.objects[r.records[0]['root']];page=r.fields(root)['ImageIndex'];req(page not in out,'duplicate source page');g=r.resolve(r.fields(root)['Items']);gf=r.fields(g);items=r.resolve(gf['List`1+_items'])['values'][:gf['List`1+_size']];rows=[]
  for item in items:
   o=r.resolve(item);of=r.fields(o);c=r.resolve(of['ConfigVar']);cf=r.fields(c);meta=r.metadata[c['metadata']] if c['record']==1 else c;rect=r.fields(r.resolve(of['Rectangle']));b=[rect[k] for k in ('x','y','width','height')];bounds(b)
   def val(v):
    v=r.resolve(v)
    return v['value'] if isinstance(v,dict) and v.get('record')==6 else v
   rows.append(dict(cls=meta['name'].split('.')[-1],f13Type=of['f13Type'],bounds=b,fields={k:val(v) for k,v in cf.items()}))
  out[page]=rows
 return out

def check_source(project,manifest,layout):
 actual=read_source(project);pages=manifest['pages'];req(sorted(actual)==list(range(48)),'source must contain exactly pages0..47');req([p['page'] for p in pages]==list(range(48)),'manifest pages/order');specs={p['page']:p for p in layout['pages']};req(sorted(specs)==list(range(48)) and len(layout['pages'])==48,'layout exact48 pages');counts=Counter()
 for p in pages:
  page=p['page'];spec=specs[page];req((p['variant'],p['logical'])==((page//10,page%10) if page<40 else ((page-40)//2,10+(page-40)%2)),'variant/logical mapping');req((spec['logical'],spec['variant'])==(p['logical'],p['variant']),'layout mapping');es=p['controls'];rs=actual[page];req(len(es)==len(rs),'source manifest count');fg=spec.get('foreground','#EEF4FC' if p['variant'] in (0,2) else '#17243A');touch=[]
  expected_design=[(c['kind'],c['bounds'],c.get('action'),c.get('target_page')) for c in spec['controls']]
  manifest_design=[(c['kind'],c['bounds'],c.get('action'),c.get('target_page')) for c in es if c['kind'] in ('local_nav','action')]
  req(expected_design==manifest_design,'manifest differs from design controls')
  expected_texts=[(c['row'],c['bounds'],c.get('max_chars',32)) for c in spec.get('texts',[])];actual_texts=[(c['row'],c['bounds'],c.get('max_chars',32)) for c in es if c['kind']=='text'];req(expected_texts==actual_texts,'manifest differs from layout text contracts')
  req(sum(c['kind']=='helper' for c in es)==1,'one helper per page')
  for e,a in zip(es,rs):
   k=e['kind'];counts[k]+=1;f=a['fields'];req(a['bounds']==e['bounds'],f'page{page} geometry {k}');bounds(e['bounds'])
   cls,typ={'local_nav':('Key_DO_Ret',11),'action':('Key_DO_Ret',11),'helper':('Key_DO_Ret',11),'text':('TextShow',107),'number':('DataTextShow',106),'slider':('DragManager',4)}[k];req((a['cls'],a['f13Type'])==(cls,typ),f'page{page} class/outer type {k}')
   if k in ('action','local_nav','helper'):
    for key,v in e['fields'].items():req(f[key]==v,f'page{page} {k} {key}')
    req(f['tp_code']==0xFE08 and f['Pic_Id']==page and f['Pic_On']==-1,'FE08 page/type')
    if k=='local_nav':
     req(0<=e['target_page']<48 and f['Pic_Next']==e['target_page'],'navigation target');req(not f['Keying'],'local nav keying');req(all(f[z]==0 for z in ('TP_ON','TP_ON_C','TP_OFF','LEN1','LEN2','LEN3','VP1S','VP1T','VP2S','VP2T','VP3S','VP3T')),'local navigation must never copy into action or challenge VP')
    elif k=='action':
     action=e['action'];req(action==5 or action in (4,6,16,17,32,33,34,35,48,49,50,64,65,66,80,81,82,96,97,98,*range(112,124)),'unknown action');off=0x60A0 if action==5 else 0x6000+action*32;on=off if action==5 else off+16
     req((f['VP1S'],f['VP3S'],f['VP1T'],f['VP3T'],f['LEN1'],f['LEN3'],f['TP_ON'],f['TP_ON_C'],f['TP_OFF'],f['Pic_Next'],f['Keying'])==(on,off,0x5600,0x5600,24,24,1,0,1,-1,False),'secure action contract');req(f['LEN2']==0,'hold cannot transmit')
    else:req(f['Keying'] and f['KeyCode']==0xE0 and (f['VP1S'],f['VP1T'],f['LEN1'],f['TP_ON'],f['TP_ON_C'],f['TP_OFF'])==(0x14,0x574A,4,1,0,0),'page proof contract')
   elif k=='slider':
    req(page%10==8,'slider must only be single-axis page')
    for key,v in {'tp_code':0xFD03,'FEorFD':False,'Var_Point':0x5800,'Adj_Mode':0,'V_Begin':0,'V_End':1000,'Pic_Next':-1,'Keying':False}.items():req(f[key]==v,'slider '+key)
   else:
    req(f['Var_Point']==e['vp'] and not 0x5801<=f['Var_Point']<=0x580B,'display VP/challenge overlap');req(f['Color']==rgb(fg),'text/number foreground wrong theme');req(f['Desc_Point']==0xFFFF and f['Sp_Mode'],'SP runtime collision')
    if k=='text':
     req(f['Var_Point']==0x700A+e['row']*0x30 and 0<=e['row']<13,'text row VP');req((f['Font1_Id'],f['FontX_Dot'],f['FontY_Dot'],f['Text_Length'],f['Encode_Mode'])==(23,16,16,2*e.get('max_chars',32),5),'Unicode font/encoding');req(f['DataLen']==2*e.get('max_chars',32),'text declared length');req((e['bounds'][2]//16)*(e['bounds'][3]//16)>=e.get('max_chars',32),'runtime text capacity')
    else:req((f['Lib_Id'],f['FontSize'],f['N_Dot'],f['VarType'])==(0,e.get('font_width',8),0,5),'number format')
   if k in ('action','local_nav','slider'):touch.append(e)
  for i,a in enumerate(touch):
   for b in touch[i+1:]:req(not overlap(a['bounds'],b['bounds']),f'page{page} overlapping touch: {a.get("id",a["kind"])} / {b.get("id",b["kind"])}')
 req(counts['slider']==0 and counts['helper']==48,'slider/helper count');return dict(counts)

def findbin(project,prefix):
 fs=list((project/'DWIN_SET').glob(prefix+'*.bin'));req(len(fs)==1,f'exactly one {prefix} binary');return fs[0]
def check13(file,manifest):
 b=file.read_bytes();off=0;actual=[];wire_regions={}
 while off<len(b) and not all(v in (0,255) for v in b[off:]):
  req(off+16<=len(b),'truncated touch');code=word(b,off+14);n=32 if code==0xFD03 else 48;req(code in (0xFE08,0xFD03),'unknown touch code');r=b[off:off+n];req(len(r)==n,'truncated record');actual.append((word(r,0)&0xFFF,code,r));off+=n
 expected=[(p['page'],e) for p in manifest['pages'] for e in reversed(p['controls']) if e['kind'] in ('local_nav','action','helper','slider')];req(len(actual)==len(expected),'compiled13 exact control count')
 for (page,code,r),(ep,e) in zip(actual,expected):
  req(page==ep,'compiled13 exact page/order');k=e['kind'];coords=tuple(word(r,i) for i in (2,4,6,8));
  if k!='helper':
   wb=[coords[0],coords[1],coords[2]-coords[0],coords[3]-coords[1]]
   for old in wire_regions.get(page,[]):req(not overlap(wb,old),'compiled touch regions overlap incl FD03 expanded hitbox')
   wire_regions.setdefault(page,[]).append(wb)
  req(word(r,12)>=0xFF00,'unexpected pressed picture')
  if k=='slider':
   x,y,x2,y2=bounds(e['bounds']);req(code==0xFD03 and word(r,10)==0xFF00 and coords==(max(0,x-32),y,min(800,x2+32),y2),'FD03 official touch area/page');req(word(r,17)==0x5800 and r[19]==0,'FD03 VP/mode');req(tuple(word(r,i) for i in (20,22,24,26))==bounds(e['bounds']) and (word(r,28),word(r,30))==(0,1000),'FD03 range')
  else:
   f=e['fields'];req(code==0xFE08,'FE08 code');req(coords==((0xFFDF,0,0xFFE0,page+1) if k=='helper' else bounds(e['bounds'])),'FE08 area or helper key region');req(word(r,10)==(f['Pic_Next'] if f['Pic_Next']>=0 else 0xFF00),'navigation mismatch')
   for start,num in ((16,1),(24,2),(32,3)):
    req(r[start]==0xFE,'FE08 prefix');req(r[start+1]==f[('TP_ON','TP_ON_C','TP_OFF')[num-1]],'event mode');req(word(r,start+2)==f[f'VP{num}S'] and word(r,start+4)==f[f'VP{num}T'] and r[start+7]==f[f'LEN{num}'],'event data copied mismatch')
 return dict(info(file),controls=len(actual))
def check14(file,manifest,layout):
 b=file.read_bytes();req(len(b)%32==0 and b[:8]==bytes.fromhex('14444755535F3210'),'14 header/size');req(word(b,8)==47,'14 maximum page47');end=0x4000;count=0
 specs={s['page']:s for s in layout['pages']}
 for p in manifest['pages']:
  page=p['page'];e=b[0x10+4*page:0x14+4*page];n=e[0];start=int.from_bytes(e[1:],'big');req(start==end,'14 noncontiguous index');end=start+n*32;req(end<=len(b),'14 index beyond file');expected=[c for c in reversed(p['controls']) if c['kind'] in ('text','number')];req(len(expected)==n<=64,'display count');fg=specs[page].get('foreground','#EEF4FC' if p['variant'] in (0,2) else '#17243A')
  for i,c in enumerate(expected):
   r=b[start+i*32:start+(i+1)*32];req(r[0]==0x5A and word(r,2)==0xFFFF,'14 header/SP');req(word(r,6)==c['vp'] and tuple(word(r,k) for k in (8,10))==tuple(c['bounds'][:2]),'14 exact VP/position/order');req(word(r,12)==rgb(fg),'14 theme color')
   if c['kind']=='text':req(r[1]==0x11 and tuple(word(r,k) for k in (14,16,18,20))==bounds(c['bounds']) and word(r,22)==2*c.get('max_chars',32) and r[25:28]==bytes([23,16,16]) and r[28]&15==5 and r[29]==r[30]==0,'14 Unicode/textbox')
   else:req(r[1]==0x10 and r[14]==0 and r[15]==c.get('font_width',8) and r[17]==c.get('digits',4) and r[18:20]==bytes([0,5]),'14 numeric format')
   count+=1
 req(b[end:] and all(v==255 for v in b[end:]),'14 end sentinel');return dict(info(file),controls=count)
def check22(file,manifest):
 b=file.read_bytes();req(len(b)>=0x20000,'22 incomplete VP init');vps={0x5600,0x5700,0x5710,0x5720,0x5730,0x5740}
 for p in manifest['pages']:
  for e in p['controls']:
   if e['kind']=='action':vps.update([e['fields']['VP1S'],e['fields']['VP3S']])
 for vp in vps:req(b[vp*2:vp*2+24]==bytes(24),'preinitialized authorization '+hex(vp))
 for vp in [0x7500,*[0x7000+i*0x30 for i in range(13)]]:req(b[vp*2:vp*2+20]==bytes(20),'precommitted text/status')
 req(b[0x5801*2:0x580C*2]==bytes(22),'preinitialized slider challenge');return dict(info(file),authorization_regions_zero=len(vps))
def main():
 a=argparse.ArgumentParser();a.add_argument('--project',type=Path,default=Path(__file__).resolve().parents[1]);a.add_argument('--compiled',action='store_true');a.add_argument('--out',type=Path);args=a.parse_args();p=args.project;m=json.loads((p/'NATIVE_MANIFEST.json').read_text());l=json.loads((p.parent/'design-v5/layout.json').read_text(encoding='utf8'));r={'source':check_source(p,m,l),'compiled':args.compiled,'physical_tested':False}
 if args.compiled:r.update({'13':check13(findbin(p,'13'),m),'14':check14(findbin(p,'14'),m,l),'22':check22(findbin(p,'22'),m)})
 r['result']='PASS';s=json.dumps(r,indent=2);(args.out or p/('COMPILED_VALIDATION.json' if args.compiled else 'SOURCE_VALIDATION.json')).write_text(s,encoding='utf8');print(s)
if __name__=='__main__':main()
