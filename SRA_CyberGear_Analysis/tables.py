from check_paths import *
from coupled import *
from scipy.optimize import brentq
outd=Path('tables'); outd.mkdir(exist_ok=True)
names={'empty':'空角尺','mid':'加100g 刃中','right':'加100g 刃端+X','left':'加100g 刃端−X'}
def save(name,headers,rows):
 with Path(name).open('w',encoding='utf-8-sig',newline='') as f:
  w=csv.writer(f)
  w.writerow(headers)
  for row in rows:w.writerow([round(float(v),9) if isinstance(v,(float,np.floating)) else v for v in row])
def chart(t):
 if t>4:return ('持续不足','','')
 if t<.7:return ('图尾附近或之外，精确最大值未知', '240 额定核算点','1440 额定核算点')
 n=round(np.interp(t,[.7,1,1.5,2,2.5,3,3.5,4],[280,277.1,272.2,267.3,262.2,256.5,250.9,245.2])/5)*5
 return ('单轴重力等效的官网图估值，非整机限速',n,n*6)
def build():
 xyz=list('XYZ')
 save(outd/'components.csv',['零部件或估算项','连杆号','质量_kg',*['质心'+c+'_mm' for c in xyz],*['I'+x+y+'_kgm2' for x in xyz for y in xyz]],[[n,k,m,*c,*I.ravel()] for n,k,m,c,I in items()])
 save(outd/'axes.csv',['关节','壳侧连杆','输出侧连杆','中心X_mm','中心Y_mm','中心Z_mm','ux','uy','uz','假定外传动比'],[[f'J{i+1}',cases[i],rotors[i],*P[i],*U[i],1] for i in range(6)])
 save(outd/'links.csv',['连杆号','质量_kg',*['参考总装质心'+c+'_mm' for c in xyz],*['I'+x+y+'_kgm2' for x in xyz for y in xyz]],[[j,m,*c,*I.ravel()] for j,(m,c,I) in enumerate(zip(*links()))])
 save(outd/'pc.csv',['STL名称','数量','单件实体网格体积_cm3','切片净挤出_cm3','预设单件_g','TDS单件_g','TDS合计_g','质心局部X_mm','质心局部Y_mm','质心局部Z_mm'],[[n,2 if n=='大臂顶部连接件' else 1,local(n).volume/1000,b['volume_cm3'],b['profile_mass_g'],b['mass_g'],b['mass_g']*(2 if n=='大臂顶部连接件' else 1),*b['com_mm']] for n,b in parts.items()])
 rows=[];dyn=[];ref=[];peak=[]
 for key,(load,x) in loads.items():
  link=links(load,x)
  grid,ub=envelope(link)
  h,b,d=dynamics(np.zeros(6),link)
  for j in range(6):
   q=np.array(sets[key][max(0,j-1)])
   g,m,c,J,p,u=calc(q,link);t=abs(g[j]);loc=apply(fk(q)[6],tip(x))
   assert -1e-8<ub[j]-t<1e-5
   H,B,D=dynamics(q,link)
   r=abs(np.cross(c[j]-p[j],[0,0,-1])@u[j])
   note,n,vel=chart(t)
   if j==5:note+='；J6 有干涉，未认可动作';n='';vel=''
   if j==0:note+='；J1 重力矩恒为零，姿态选 J2 最不利例'
   rows.append([names[key],f'J{j+1}',*q,m[j],*c[j],J[j],r,t,ub[j],4-t,'不满足' if t>4 else '重力项通过',n,vel,note,*loc,*p[j],*u[j],t+J[j],t+2*J[j],abs(g).max(),int(np.argmax(abs(g)))+1])
   nref,k=support(h,b,j)
   for axis in range(6):dyn.append([names[key],f'J{j+1}',f'J{axis+1}',h[axis],b[axis,j],d[axis,j]])
   ref.append([names[key],f'J{j+1}',abs(h[j]),d[j,j],(nref if nref<=280 else '图示范围内未受其他轴约束'),(nref*6 if nref<=280 else ''),(f'J{k+1}' if nref<=280 else ''),'单一参考姿态，零加速度；全姿态不能持续，J6有干涉'])
  peak.append([names[key],*grid])
 save('逐轴持续能力.csv',['工况','关节',*[f'q{k+1}_deg' for k in range(6)],'下游_kg','CoM_x_mm','CoM_y_mm','CoM_z_mm','轴惯量_kgm2','等效重力臂_mm','不利静矩_Nm','全角度上界_Nm','持续余量_Nm','单轴电机判定','模组rpm_读图或核算值','关节deg_s_读图或核算值','速度含义_整机全姿态均不通过','刃口载荷点X_mm','刃口载荷点Y_mm','刃口载荷点Z_mm','该姿态轴X_mm','轴Y_mm','轴Z_mm','ux','uy','uz','同向需求含1rad_s2_Nm','顺重力制动含2rad_s2_Nm','该姿态六轴最大重力矩_Nm','其轴号'],rows)
 save(outd/'worst.csv',['工况',*['J%d_Nm'%(k+1) for k in range(6)]],peak)
 save(outd/'reference_dynamics.csv',['工况','运动轴','受力轴','H_Nm','B_Nm_per_rad2s2','D_Nm_per_rads2'],dyn)
 save(outd/'reference.csv',['工况','运动轴','参考姿态重力矩_Nm','轴惯量_kgm2','耦合边界_rpm','耦合边界_deg_s','限制轴','注意'],ref)
 rows=[]
 for x in xs:
  h,b,d=dynamics(np.zeros(6),links());h1,b1,d1=dynamics(np.zeros(6),links(1,x))
  for rpm in [0,30,60,90,98,100,101,102,105,108,110,120,180,240]:
   w=rpm*np.pi/30
   lim=mlimit(h+b[:,1]*w*w,h1+b1[:,1]*w*w,4)
   rows.append([x,rpm,rpm*6,lim[0]*1000 if lim else '空角尺也不满足',f'J{lim[1]}' if lim else f'J{1+np.argmax(abs(h+b[:,1]*w*w))}','仅总装参考点，J2单动；全姿态均不满足'])
 save(outd/'load_speed.csv',['刃口x_mm','J2_rpm','J2_deg_s','参考点最大额外_g','限制关节','条件'],rows)
 row=[]
 for title,opt in [('切片预设',dict(rho=1.04)),('较轻',dict(motor=314,rho=1.04,extra=0,rotor=50)),('主值',dict()),('较重',dict(motor=320,extra=2,rotor=20,harness=10))]:
  for a,x in loads.values():
   l=links(a,x,**opt)
   row.append([title,a,x,l[0].sum(),*envelope(l)[0],abs(batch([0,-10,0,0,0,0],l)[0,1])])
 save(outd/'sensitivity.csv',['设定','载荷kg','位置x_mm','全质量kg',*['J%d_Nm'%(k+1) for k in range(6)],'只转J2负10度_Nm'],row)
if __name__=='__main__':build()
