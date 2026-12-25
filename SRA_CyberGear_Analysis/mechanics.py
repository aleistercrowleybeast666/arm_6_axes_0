from kin import *
G=9.80665
parts=json.loads(Path('slice/parts.json').read_text(encoding='utf-8-sig'))
def parallel(m,r):
 r=np.asarray(r)
 return m*(np.dot(r,r)*np.eye(3)-np.outer(r,r))
def items(rho=1.20,motor=317.,extra=1.,rotor=35.,harness=0):
 # mass in kg, position in mm, inertia kg m² at component centroid
 for (n,i),L in pcs.items():
  b=parts[n];t=BOM[n,i];R=t[:3,:3]
  yield (n+f'-{i}',L,b['mass_g']*rho/1.2e3,apply(t,b['com_mm']),R@b['I_kgm2']@R.T*rho/1.2)
 for n,i in BOM:
  if '铜柱' in n:
   L=idlink(n,i)
   m=glob(n,i);den=8.5e-6
   yield (n+f'-{i}',L,m.volume*den,m.center_mass,m.moment_inertia*den*1.e-6)
   yield (f'壳侧估算螺钉-{n}-{i}',L,extra*(0.0005 if L==0 else 0.001),m.center_mass,np.zeros((3,3)))
 for i,(p,u,h,r) in enumerate(zip(P,U,cases,rotors)):
  a=BOM['708小米电机',i+1][:3,2]
  for desc,L,m,d,R,t in [('壳体',h,motor-rotor,14*rotor/(motor-rotor),.039,.0365),('输出件',r,rotor,-14,.017,.009)]:
   transverse=m/1000*(3*R**2+t**2)/12
   yield ('J%d'%(i+1)+desc,L,m/1000,p+d*a,transverse*np.eye(3)+(m/1000*R**2/2-transverse)*np.outer(a,a))
  yield ('J%d输出端估算螺钉'%(i+1),r,extra*(.006 if i==0 else .004),p-18.25*a,np.zeros((3,3)))
  if harness:yield ('J%d线束假设'%(i+1),h,harness*.001,p,np.zeros((3,3)))
def combine(items):
 rows=list(items)
 m=sum(x[2] for x in rows)
 c=sum(x[2]*x[3] for x in rows)/m
 I=sum(x[4]+parallel(x[2],(x[3]-c)*.001) for x in rows)
 return m,c,I
def links(load=0,x=0,**opts):
 rows=list(items(**opts))
 if load:rows.append(('载荷',6,load,tip(x),np.zeros((3,3))))
 return tuple(map(np.array,zip(*(combine(t for t in rows if t[1]==k) for k in range(7)))))
def calc(q,link):
 M,C,I=link;T=fk(q);R=T[:,:3,:3]
 p,u=axes(T);c=apply(T,C)
 m=M[::-1].cumsum()[::-1][1:]
 ctr=(M[:,None]*c)[::-1].cumsum(0)[::-1][1:]/m[:,None]
 arm=np.cross(ctr-p,[0,0,-1])
 tau=(u*arm).sum(1)*m*G*.001
 ip=R@I@R.transpose((0,2,1))
 J=np.array([sum(a@ip[k]@a+M[k]*np.linalg.norm(np.cross(a,c[k]-o))**2*1e-6 for k in range(j+1,7)) for j,(a,o) in enumerate(zip(u,p))])
 return tau,m,ctr,J,p,u
def batch(q,link):
 q=np.array(q).reshape(-1,6)
 M,C,I=link
 rot=Rotation.from_rotvec((np.radians(q)[:,:,None]*U).reshape(-1,3)).as_matrix().reshape(-1,6,3,3)
 R=np.tile(np.eye(3),(len(q),1,1))
 g=np.empty_like(q,dtype=float);V=np.empty_like(rot); a=np.empty((len(q),6,3))
 for j in range(6):
  a[:,j]=R@U[j]
  R=R@rot[:,j]
  V[:,j]=R
 # first moments wrt each joint axis
 S=np.zeros((len(q),3));mt=0
 for j in range(5,-1,-1):
  S+=V[:,j]@(M[j+1]*(C[j+1]-P[j]))
  mt+=M[j+1]
  g[:,j]=(a[:,j,1]*S[:,0]-a[:,j,0]*S[:,1])*G*.001
  if j:S+=V[:,j-1]@(mt*(P[j]-P[j-1]))
 return g
if __name__=='__main__':
 print('PC',sum(parts[n]['mass_g'] for n,i in pcs))
 rng=np.random.default_rng(1)
 for load in (0.,.1):
  link=links(load);print('M',link[0],link[0].sum(),'C',link[1]);print('ref',calc(np.zeros(6),link)[:4])
  q=rng.uniform(-180,180,(10000,6));t=batch(q,link)
  for i in range(8): assert np.allclose(t[i],calc(q[i],link)[0])
  print('rand peak',abs(t).max(0))
  print('q2flat',batch([[0,-74.2,0,0,0,0]],link))
