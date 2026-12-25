from kin import *
import fcl
from itertools import combinations
def shapeobj(m):
 b=fcl.BVHModel()
 b.beginModel(len(m.faces),len(m.vertices))
 b.addSubModel(np.ascontiguousarray(m.vertices,dtype=float),np.ascontiguousarray(m.faces,dtype=np.int32))
 b.endModel()
 return fcl.CollisionObject(b)
geo={}
for (n,i),j in pcs.items():
 geo[f'P{j}_{i}_{n}']=(j,glob(n,i))
mot=list(motorparts())
for j in range(6):
 for label,indices,L in [('H',[0,5,6,7,8,9,10],cases[j]), ('O',[1,2,3,4],rotors[j])]:
  geo[label+str(j+1)]=(L,tm.util.concatenate([mot[k][-1] for k in indices]).apply_transform(BOM['708小米电机',j+1]))
 posts=[glob(n,i) for n,i in BOM if '铜柱' in n and (j==0 and n.startswith('M2') or j==1 and n.startswith('M3') and i<=8 or j>=2 and n.startswith('M3') and 6*j-3<=i<=6*j+2)]
 assert len(posts)==(6 if j else 9)
 geo['C'+str(j+1)]=(cases[j],tm.util.concatenate(posts))
objs={k:shapeobj(m) for k,(L,m) in geo.items()}
pairs=[(a,b) for a,b in combinations(geo,2) if geo[a][0]!=geo[b][0] and not(a[0] in 'OHC' and b[0] in 'OHC' and a[1:]==b[1:])]
request=fcl.CollisionRequest(num_max_contacts=1)
hull={k:m.vertices[np.unique(__import__('scipy').spatial.ConvexHull(m.vertices).vertices)] for k,(L,m) in geo.items() if L}
def collisions(q,checkfloor=True,plist=pairs):
 T=fk(q)
 tf=[fcl.Transform(np.ascontiguousarray(t[:3,:3]),t[:3,3].copy()) for t in T]
 for k,o in objs.items():o.setTransform(tf[geo[k][0]])
 hit=[(a,b) for a,b in plist if fcl.collide(objs[a],objs[b],request,fcl.CollisionResult())>0]
 if checkfloor:
  for k,v in hull.items():
   t=T[geo[k][0]]
   if (v@t[2,:3]).min()+t[2,3]<-62.50:hit.append((k,'floor'))
 return hit
affected=('P6_1_小臂顶部','H6')
screen=[ab for ab in pairs if ab!=affected]
def scans():
 print('initial',collisions(np.zeros(6)),flush=True)
 for j in range(1,6):
  for s in (1,-1):
   for x in range(1,181):
    q=np.eye(6)[j]*s*x
    hit=collisions(q,False,screen)
    if hit:
     print(j+1,x*s,hit,flush=True)
     break
   else:print(j+1,s*180,'full',flush=True)
if __name__=='__main__':scans()
