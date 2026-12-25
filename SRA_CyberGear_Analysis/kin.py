from geometry import *
from scipy.spatial.transform import Rotation
import json
P=np.array([(BOM['708小米电机',i]@np.r_[93.91607813,79.99660704,-30.25001119,1])[:3] for i in range(1,7)])
U=np.array([BOM['708小米电机',i][:3,2]*s for i,s in enumerate([-1,-1,1,-1,1,-1],1)])
tip=lambda x:(BOM['小臂顶部',1]@np.r_[x,-60.,0,1])[:3]
xs=[0,77.49,-77.49]
pcs={('底座',1):0,('底座转轴托',1):1,('底座垂直固定件',1):1,('大臂底部连接件',2):2,('大臂顶部连接件',1):3,('中臂底部连接件',2):4,('大臂顶部连接件',2):5,('小臂顶部',1):6}
cases=[0,1,3,3,5,5]
rotors=[1,2,2,4,4,6]
def idlink(n,i):
 if '铜柱' not in n:return pcs[n,i]
 if n.startswith('M2'):return 0
 return cases[(i-1)//6+1] if i<=4 else cases[(i-3)//6+1]
def fk(q):
 T=np.tile(np.eye(4),(7,1,1))
 R=Rotation.from_rotvec(U*np.radians(q)[:,None]).as_matrix()
 for j in range(6):
  T[j+1,:3,:3]=T[j,:3,:3]@R[j]
  T[j+1,:3,3]=T[j,:3,3]+(T[j,:3,:3]-T[j+1,:3,:3])@P[j]
 return T
def apply(T,v):
 return np.einsum('...ij,...j->...i',T[...,:3,:3],v)+T[...,:3,3]
def axes(T):
 return apply(T[:-1],P),np.einsum('...ij,...j->...i',T[:-1,:3,:3],U)
if __name__=='__main__':
 print(P,U,np.array([tip(x) for x in xs]))
 print(collections.Counter((n,idlink(n,i)) for n,i in BOM if not n.startswith('708')))
