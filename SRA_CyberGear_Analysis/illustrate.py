from check_paths import *
from PIL import Image,ImageDraw,ImageFont
W,H=1700,780
im=Image.new('RGB',(W*2,H*2),'#f4f7f9');d=ImageDraw.Draw(im)
ink='#153550';teal='#067d78';red='#bd442a';sub='#4d6778'
def txt(x,y,t,size=24,clr=ink,b=False,anc='lm'):
 f=ImageFont.truetype('C:/Windows/Fonts/msyh'+('bd' if b else '')+'.ttc',size*2)
 d.text((2*x,2*y),t,font=f,fill=clr,anchor=anc)
def ln(x1,y1,x2,y2,color=ink,w=2):
 d.line((2*x1,2*y1,2*x2,2*y2),fill=color,width=w*2)
def draw(q,ox,oy,s,mark):
 T=fk(q);p,u=axes(T)
 v=np.array([*np.cross([0,0,1],U[1])]);basis=np.array([v,[0,0,-1],-U[1]])
 screen=lambda a: (a-P[0]+[0,0,P[0,2]+62.5])@basis.T*s+[ox,oy,0]
 polys=[];colors=[]
 for k,(j,m) in geo.items():
  a=screen(m.vertices@T[j,:3,:3].T+T[j,:3,3]);f=m.faces
  n=m.face_normals@T[j,:3,:3].T@basis.T
  light=np.clip(n@np.array([-.32,-.52,.79]),-.4,1)
  col=[65,105,140] if k[0]=='P' else [18,155,145] if k[0]!='C' else [177,120,65]
  if k.startswith('P6'):col=[228,126,50]
  keep=n[:,2]>-0.01
  polys.append(a[f[keep]])
  colors.append((np.array(col)[None,:]*(.68+.32*light[keep,None])+np.maximum(light[keep,None]-.87,0)*260).clip(0,255).astype('uint8'))
 tris=np.concatenate(polys);rgb=np.vstack(colors)
 ln(ox-95,oy,ox+(375 if not mark else 970),oy,'#728ea1',2)
 pix=np.round(tris[:,:,:2]*2).astype(int).reshape(-1,6)
 for i in np.argsort(tris[:,:,2].mean(1)):
  d.polygon(pix[i].tolist(),tuple(rgb[i]))
 for j,(x,y,_) in enumerate(screen(p)):
  rad=20
  d.ellipse(((x-rad)*2,(y-rad)*2,(x+rad)*2,(y+rad)*2),fill=red if j==1 else ink,outline='white',width=3)
  txt(x,y-1,'J'+str(j+1),17,'white',True,'mm')
 cm=screen(calc(q,links())[2][1]);x,y=cm[:2]
 for a in np.arange(oy-22,y,-15):ln(x,a,x,a-8,red,2)
 d.ellipse(((x-8)*2,(y-8)*2,(x+8)*2,(y+8)*2),fill=red,outline='white',width=3)
 yy=oy-20
 ln(ox,yy,x,yy,red,2)
 for xx in (ox,x):ln(xx,yy-6,xx,yy+6,red,2)
 txt((x+ox)/2,yy-18,'439 mm' if mark else '182 mm',20,red,True,'mm')
 txt(x+8 if not mark else x-7,y+22 if not mark else y-83,'下游重心',19,red,True,'lm' if not mark else 'rm')
 if mark:ln(x-3,y-11,x-23,y-68,red)
txt(40,44,'存档装配姿态',30,ink,True)
txt(40,92,'J2 需 3.40 N·m',26,teal,True)
txt(40,131,'空角尺  /  肩轴侧视',20,sub)
ln(535,30,535,745,'#c8d7df')
txt(590,44,'J2 最不利姿态  ·  空角尺',30,ink,True)
txt(590,110,'8.20 N·m',46,red,True)
txt(880,113,'超过持续额定 4.20 N·m',25,red,True)
txt(590,170,'力臂由 182 mm 增至 439 mm。空角尺只占约 40 g，肩部还要托住其余电机和结构。',22,sub)
txt(590,220,'下游质量 1.905 kg    ×    重力加速度 9.807 m/s²    ×    0.439 m',23,ink,True)
draw(np.zeros(6),115,714,.80,False)
draw(sets['empty'][0],682,714,1.22,True)
txt(40,747,'投影比例不同，标注值为实际等效重力臂。',17,sub)
txt(590,747,'几何条件示例，未计摩擦和线束。J6 干涉需另行排除。',17,sub)
im.resize((W,H),Image.Resampling.LANCZOS).save('tables/poses.png')
