from pathlib import Path
import shutil,csv,json,sys,subprocess
from PIL import Image,ImageDraw,ImageFont
R=Path(r'D:\stm32_project\arm_6_axes_0'); out=R/'hmi/dgus_developer'; src=R/'hmi/dgus_secure'; gui=out/'source_design'
out.mkdir(exist_ok=True); (out/'sources').mkdir(exist_ok=True);gui.mkdir(exist_ok=True)
for n in ['generate_native.py','nrbf.py','verify_native_resources.py']:
 shutil.copy2(src/'sources'/n,out/'sources'/n)
shutil.copytree(src/'sources/templates',out/'sources/templates',dirs_exist_ok=True)
for n in ['design.json','touch_map.csv','widget_bindings.csv','drawing.py']:
 shutil.copy2(R/'hmi/gui_v2'/n,gui/n)
shutil.copytree(R/'hmi/gui_v2/resources/backgrounds',gui/'resources/backgrounds',dirs_exist_ok=True)
gen=out/'sources/generate_native.py';s=gen.read_text('utf8');s=s.replace("'recording','result']","'recording','result','developer']");s=s.replace('ACTION_SET={4,6,16,17,','ACTION_SET={*range(0x70,0x7A),4,6,16,17,');gen.write_text(s,'utf8')
def read(n):
 with (gui/n).open(encoding='utf-8-sig',newline='') as f:r=csv.DictReader(f);return r.fieldnames,list(r)
def save(n,keys,rows):
 with (gui/n).open('w',encoding='utf8',newline='') as f:w=csv.DictWriter(f,keys);w.writeheader();w.writerows(rows)
keys,t=read('touch_map.csv')
def touch(view,id,label,a,x,y,w,h):
 row={k:'' for k in keys};row.update(view=view,id=id,label=label,existing_key=str(a),x=x,y=y,width=w,height=h,disabled='False',action='developer',event_vp='0x5600',control_bit=str(20+a-0x70),exclude_from_native='False',picture_template=str(7 if view=='developer' else 0));t.append(row)
touch('operations','developer-open','开发者模式',0x70,390,422,200,46)
buttons=[('返回',0x71,24,64,160,42),('上一轴',0x72,200,64,132,42),('下一轴',0x73,348,64,132,42),('Kp -1',0x74,24,185,105,42),('Kp +1',0x75,375,185,105,42),('Kd -0.1',0x76,24,247,105,42),('Kd +0.1',0x77,375,247,105,42),('暂存到 RAM',0x78,24,363,216,46),('丢弃草稿',0x79,264,363,216,46)]
for label,a,x,y,w,h in buttons:touch('developer',f'dev-{a:02x}',label,a,x,y,w,h)
save('touch_map.csv',keys,t)
keys,w=read('widget_bindings.csv')
# keep 32-char status text to at most two lines in diagnostics panel
positions={0:(24,124,456,24),1:(24,313,456,38),2:(512,128,264,34),3:(512,178,264,34),4:(512,228,264,34),5:(512,278,264,34),6:(145,185,215,30),7:(145,247,215,30),8:(24,157,456,20),9:(24,220,456,20),10:(24,425,752,20),11:(512,328,264,34),12:(512,378,264,34)}
for i,(x,y,b,h) in positions.items():w.append(dict(view='developer',source=f'dev-text-{i}',vp=f'0x{0x5300+i*32:04X}',x=x,y=y,width=b,height=h,visible_when='always'))
save('widget_bindings.csv',keys,w)
design=json.loads((gui/'design.json').read_text('utf8'));design['views'].append({'key':'developer','elements':[]});(gui/'design.json').write_text(json.dumps(design,ensure_ascii=False),'utf8')
font=lambda n:ImageFont.truetype('C:/Windows/Fonts/msyh.ttc',n)
bg='#0D1623';white='#EEF4FC';muted='#B0BFD1'
im=Image.new('RGB',(800,480),bg);d=ImageDraw.Draw(im)
d.text((24,18),'开发者模式 · CyberGear Kp / Kd',font=font(22),fill=white)
d.rounded_rectangle((500,64,784,412),12,fill='#182638');d.text((516,82),'通信与设备诊断',font=font(18),fill=white)
for label,a,x,y,b,h in buttons:
 d.rounded_rectangle((x,y,x+b,y+h),9,fill='#203C5D',outline='#4D9DFF');d.text((x+b/2,y+h/2),label,font=font(18),fill=white,anchor='mm')
d.text((24,452),'仅 RAM 参数草稿 · 不驱动电机 · 不写 Flash · 无 Ki',font=font(15),fill='#FFCB7A')
im.save(gui/'resources/backgrounds/07_developer.bmp')
im=Image.open(gui/'resources/backgrounds/00_operations.bmp');d=ImageDraw.Draw(im);d.rounded_rectangle((390,422,590,468),9,fill='#203C5D',outline='#4D9DFF');d.text((490,445),'开发者模式',font=font(18),fill=white,anchor='mm');im.save(gui/'resources/backgrounds/00_operations.bmp')
subprocess.run([sys.executable,str(gen),'--sample',str(out/'sources/templates/00_fe08_unicode_numeric.tft'),'--blank',str(out/'sources/templates/DWprj.tft'),'--gui-root',str(gui),'--output',str(out)],check=True)
shutil.copy2(src/'DWIN_SET/23_Unicode16.bin',out/'DWIN_SET/23_Unicode16.bin')
print('SOURCE GENERATED. No previous bins copied.')
