from mesh_sw import *
import xml.etree.ElementTree as ET
import collections
from functools import lru_cache
C=ET.parse('assembly.xml')
models={m.get('id'):m for m in C.findall('.//{*}swModel')}
def children(mid='2'):
 for b in models[mid].findall('{*}swReference'):
  if b.get('swSuppressed')=='YES':continue
  t=np.fromstring(b.get('swTransform'),sep=' ').reshape(4,4).T
  t[:3,3]*=1000
  assert np.allclose(t[:3,:3].T@t[:3,:3],np.eye(3))
  yield b.get('swName'),int(b.get('swReferenceNumber')),t,b.get('swModelRef')
BOM={(n,i):t for n,i,t,_ in children()}
def leaves(mid='8',T=np.eye(4)):
 for n,i,t,cid in children(mid):
  if len(models[cid])==0: yield n,i,T@t
  else:yield from leaves(cid,T@t)
def motorparts():
 d=sldkit.decode_display_mesh_file(str(next(base.glob('708*'))),profile='service')
 v=np.frombuffer(d.positions,'<f4').reshape(-1,3)
 t=np.frombuffer(d.indices,'<u4').reshape(-1,3)
 for ii,a in enumerate(d.mesh.instances):
  n,i=a.path.split('/')[-1].split('@')[0].rsplit('-',1)
  T=next(T for name,idx,T in leaves() if name==n and idx==int(i))
  f=np.vstack([t[b.triangle_start:b.triangle_start+b.triangle_count] for b in d.mesh.parts if b.instance_index==a.tables_from])
  m=tm.Trimesh(v,f,process=True)
  m.remove_unreferenced_vertices()
  yield n,i,T,m.apply_transform(T)
@lru_cache(None)
def local(n):
 return tm.load_mesh(out/(n+'.stl'))
def glob(n,i):
 return local(n).copy().apply_transform(BOM[n,i])
if __name__=='__main__':
 np.set_printoptions(precision=3,suppress=True)
 print(collections.Counter(n for n,i in BOM))
 for n,i,T,m in motorparts():print(n,i,m.bounds.flatten(),m.center_mass,m.volume,m.is_volume)
 for n,i in BOM:
  if '铜' in n or '708' in n: continue
  m=glob(n,i)
  print(n,i,m.bounds.flatten(),m.center_mass)
 for i in range(1,7):
  n='M2.5x5铜柱' if i==1 else 'M3x10铜柱'
  pts=np.array([glob(a,j).center_mass for a,j in BOM if a==n and (i==1 or (j+3)//6==i-1)])
  print(i,pts.mean(0),BOM['708小米电机',i][:3,2],(np.linalg.inv(BOM['708小米电机',i])@np.r_[pts.mean(0),1]))
 print('tool trans',BOM['小臂顶部',1])
 for f in base.glob('*顶*.SLDPRT'):
  Path(f.stem+'.png').write_bytes(dict(entries(f))['PreviewPNG'])
