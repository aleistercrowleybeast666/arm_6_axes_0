from clearance import *
from bounds import *
import csv,time
# Candidate witnesses found by opt.py, rounded to .01 degree and checked against independent upper bound.
sets={
'empty':[[0,-74.19,-35.8,-74.2,-78.38,43.33],[0,-30,30.18,105.8,-78.38,43.86],[0,-30,19.29,163.51,-168.38,43.65],[0,15,-25.29,15.8,11.19,134.7],[0,-30,42.23,87.53,-131.87,-17.27]],
'mid':[[0,-74.19,-14.04,105.8,-78.38,44.52],[0,-30,30.16,105.8,-78.38,44.06],[0,-30,19.29,-124.81,11.62,43.79],[0,15,-16.45,15.8,2.35,134.89],[0,-30,42.01,87.62,-131.70,-17.5]],
'right':[[0,-74.19,-12.67,105.8,-78.38,68.51],[0,-30,31.53,105.8,-78.38,68.51],[0,-30,19.28,51.81,11.62,68.51],[0,15,-25.71,-166.04,2.63,-21.49],[0,-30,20.61,105.29,-147.43,-20.08]],
'left':[[0,-74.19,-12.67,105.8,-78.38,-111.48],[0,-15,22.04,-74.2,-78.38,-111.49],[0,-30,19.29,-128.19,11.62,-111.49],[0,15,-25.45,15.77,20.33,-21.49],[0,-30,29.56,100.28,-140.44,-9.84]]
}
loads={'empty':(0.,0.),'mid':(.1,0.),'right':(.1,77.49),'left':(.1,-77.49)}
def path(qmax,step=2):
 n=int(np.ceil(np.abs(qmax).max()/step))
 for q in np.linspace(np.zeros(6),qmax,n+1):
  yield q,collisions(q,True,screen)
if __name__=='__main__':
 outd=Path('tables');outd.mkdir(exist_ok=True)
 with (outd/'path_samples.csv').open('w',newline='',encoding='utf-8-sig') as f:
  wr=csv.writer(f);wr.writerow(['case','target','q1','q2','q3','q4','q5','q6','other contact (J6 cup-housing excluded)'])
  for name,qs in dict(sets,shoulder=[[0,-50,0,0,0,0]]).items():
   link=links(*loads.get(name,(0,0)))
   upper=envelope(link)[1]
   for j,q in enumerate(qs,1):
    seen=[]
    for index,(qq,hit) in enumerate(path(q)):
     wr.writerow([name,'J'+str(j+1),*qq.round(7),str(hit)])
     if hit:seen.append((index,hit))
    print(name,j+1,index+1,len(seen),seen[:1], 'gap',upper[j]-abs(batch(q,link)[0,j]), flush=True)
 with (outd/'J6_overlap.csv').open('w',newline='',encoding='utf-8-sig') as f:
  wr=csv.writer(f);wr.writerow(['q6_deg','EB673-504 vs 小臂顶部 mm3'])
  a=mot[0][-1].copy().apply_transform(BOM['708小米电机',6])
  for q in range(-180,181,10):
   t=fk([0,0,0,0,0,q])[-1]
   b=geo[affected[0]][1].copy().apply_transform(t)
   V=tm.boolean.intersection([a,b]).volume
   wr.writerow([q,V])
   print(q,round(V,3),flush=True)
