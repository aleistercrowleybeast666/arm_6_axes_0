"""Generate editable DGUS NRBF sources only; official editor generates binaries."""
from pathlib import Path
import json,shutil,hashlib
from nrbf import Reader,Writer,Cloner
from generate_native import templates,add_native,placement,rgb565
ROOT=Path(__file__).resolve().parents[1]; DESIGN=ROOT.parent/'design-v5'
def build(spec,sample):
 p=Reader(sample).parse();ts=templates(p);cl=Cloner(p);new=[];active=[];manifest=[];page=spec['page'];fg=spec.get('foreground','#EEF4FC' if spec['variant'] in (0,2) else '#17243A')
 def control(template,bounds):
  r=add_native(p,cl,ts[template],new);c=placement(p,r,*bounds);active.append(r);return r,c
 def setf(c,d):
  for k,v in d.items():p.set_field(c,k,v)
 def strf(c,k,v):p.set_field(c,k,cl.string(v))
 for item in spec['controls']:
  r,c=control('touch',item['bounds']);d={'Pic_Id':page,'Pic_Next':-1,'Pic_On':-1,'tp_code':0xFE08,'TP_ON':0,'TP_ON_C':0,'TP_OFF':0,'VP1S':0,'VP1T':0,'LEN1':0,'VP2S':0,'VP2T':0,'LEN2':0,'VP3S':0,'VP3T':0,'LEN3':0,'Keying':False}
  if item['kind']=='local_nav':d['Pic_Next']=item['target_page']
  else:
   a=item['action'];s=0x60A0 if a==5 else 0x6000+a*0x20;d.update(TP_ON=1,TP_OFF=1,VP1S=s if a==5 else s+16,VP1T=0x5600,LEN1=24,VP3S=s,VP3T=0x5600,LEN3=24)
  setf(c,d);strf(c,'VarName',item['id']);strf(c,'DataConfig','')
  for k in ('ini1','ini2','ini3'):p.set_field(c,k,{'record':10})
  manifest.append(dict(item,fields=d))
 # Read-only live-page proof helper. Never authorizes a move by itself.
 r,c=control('touch',[0,0,2,2]);d={'Pic_Id':page,'Pic_Next':-1,'Pic_On':-1,'tp_code':0xFE08,'Keying':True,'KeyCode':0xE0,'TP_ON':1,'TP_ON_C':0,'TP_OFF':0,'VP1S':0x14,'VP1T':0x574A,'LEN1':4,'VP2S':0,'VP2T':0,'LEN2':0,'VP3S':0,'VP3T':0,'LEN3':0};setf(c,d);strf(c,'VarName',f'page-proof-{page}');strf(c,'DataConfig','')
 for k in ('ini1','ini2','ini3'):p.set_field(c,k,{'record':10})
 manifest.append(dict(kind='helper',bounds=[0,0,2,2],fields=d))
 for item in spec.get('texts',[]):
  r,c=control('text',item['bounds']);vp=0x700A+item['row']*0x30;color=rgb565(fg);setf(c,{'Var_Point':vp,'Desc_Point':0xFFFF,'Sp_Mode':True,'Text_Length':2*item.get('max_chars',32),'DataLen':2*item.get('max_chars',32),'Font0_Id':0,'Font1_Id':23,'FontX_Dot':16,'FontY_Dot':16,'Encode_Mode':5,'Hor_Dis':0,'Ver_Dis':0,'Color':color,'duiqi':0,'verticalDuiqi':0,'IsAdjust':False});strf(c,'Var_Name',f'p{page}-text{item["row"]}');strf(c,'DataConfig','');sc=p.resolve(p.fields(c)['ShowColor']);setf(sc,{'value':int(fg.replace('#','FF'),16),'knownColor':0,'state':2});manifest.append(dict(item,kind='text',vp=vp))
 for item in spec.get('numbers',[]):
  r,c=control('number',item['bounds']);vp=item['vp'];setf(c,{'Var_Point':vp,'Desc_Point':0xFFFF,'Sp_Mode':True,'Lib_Id':0,'FontSize':item.get('font_width',8),'Align':0,'N_Int':item.get('digits',4),'N_Dot':0,'VarType':5,'V_Len':0,'Color':rgb565(fg)});strf(c,'Var_Name',f'p{page}-number{vp:04x}');strf(c,'DataConfig','0');strf(c,'String_Uint','');sc=p.resolve(p.fields(c)['ShowColor']);setf(sc,{'value':int(fg.replace('#','FF'),16),'knownColor':0,'state':2});manifest.append(dict(item,kind='number'))
 if spec.get('slider'):
  x,y,w,h=spec['slider'];r,c=control('touch',[x,y,w,h]);p.set_field(r,'f13Type',4);m=p.metadata[c['metadata']] if c['record']==1 else c;names=m['names'][:15]+['Var_Point','Adj_Mode','Adj_Area_Start','Adj_Area_End','V_Begin','V_End','FEorFD'];types=m['types'][:15]+[0,0,4,4,0,0,0];infos=m['infos'][:15]+[14,2,['BizDraw.ConfigInput.Cpoint',2],['BizDraw.ConfigInput.Cpoint',2],7,7,1];pm=next(k for k,v in p.metadata.items() if v['name']=='BizDraw.ConfigInput.Cpoint')
  def point(a,b):return dict(record=1,id=cl.allocate(-1),metadata=pm,values=[a,b])
  vals=c['values'][:15]+[0x5800,0,point(x,y),point(x+w,y+h),0,1000,False];ident=c['id'];c.clear();c.update(record=5,id=ident,name='BizDraw.ConfigInput.DragManager',library=2,names=names,types=types,infos=infos,values=vals);p.metadata[ident]=c;setf(c,{'Pic_Id':page,'Pic_Next':-1,'Pic_On':-1,'tp_code':0xFD03,'Keying':False,'DataLen':2});strf(c,'VarName',f'p{page}-draft-only-5800');strf(c,'DataConfig','0');manifest.append(dict(kind='slider',bounds=[x,y,w,h],vp=0x5800))
 root=p.objects[p.records[0]['root']];p.set_field(root,'ImageIndex',page);g=p.resolve(p.fields(root)['Items']);items=p.resolve(p.fields(g)['List`1+_items']);items['lengths']=[len(active)];items['values']=[{'record':9,'ref':r['id']} for r in active];setf(g,{'List`1+_size':len(active),'List`1+_version':len(active)});p.records[-1:-1]=new;data=Writer(p).write();r=Reader(data).parse();assert len({abs(k) for k in r.objects})==len(r.objects)
 return data,dict(page=page,logical=spec['logical'],variant=spec['variant'],controls=manifest)
def main():
 layout=json.loads((DESIGN/'layout.json').read_text(encoding='utf8'));sample=(ROOT/'sources/templates/00_fe08_unicode_numeric.tft').read_bytes();reports=[]
 for sub in ('TFT','DWIN_SET','image','ICON'):(ROOT/sub).mkdir(exist_ok=True)
 imgs=[]
 for s in sorted(layout['pages'],key=lambda x:x['page']):
  data,rep=build(s,sample);name=Path(s['bmp']).name;src=DESIGN/s['bmp'];(ROOT/'TFT'/f'{name}.tft').write_bytes(data);shutil.copy2(src,ROOT/'DWIN_SET'/name);imgs.append(f'{s["page"]:02d}={name}\r\n');reports.append(rep)
 shutil.copy2(ROOT/'sources/templates/DWprj.tft',ROOT/'DWprj.tft');(ROOT/'DWprj.hmi').write_bytes(('[INIT]\r\nPICFIX=1\r\nVARCount=64\r\nVersion=0\r\nProVersion=651\r\nSCREENDSIZE=800X480\r\nSPADDRESS=5000\r\n[IMG]\r\n'+''.join(imgs)).encode('ascii'))
 (ROOT/'NATIVE_MANIFEST.json').write_text(json.dumps(dict(pages=reports,protocol='0301',official_compiled=False,physical_tested=False),indent=2),encoding='utf8');print('SOURCE BUILT',len(reports))
if __name__=='__main__':main()
