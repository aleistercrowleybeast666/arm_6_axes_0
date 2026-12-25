from mechanics import *
from scipy.optimize import differential_evolution,minimize
def optimize(link,j,seed=123,tol=1e-10):
 # yaw immaterial. J3-6 depend only on q3-q2, reduce to q2=0
 if j==0:return np.zeros(6)
 idx=1 if j==1 else 2
 def fn(x):
  q=np.zeros((x.shape[-1],6));q[:,idx:]=x.T
  return -np.abs(batch(q,link)[:,j])*([1,1,1,1,1,1e3][j])
 sol=differential_evolution(fn,[(-180,180)]*(6-idx),seed=seed,vectorized=True,updating='deferred',popsize=18,maxiter=220,tol=tol,polish=False)
 return np.r_[np.zeros(idx),sol.x]
def wrap(angle): return (angle+180)%360-180
def equivalent(q,j):
 for turn in [0,180]:
  if j<=1:
   new=q.copy();new[1]=wrap(q[1]+turn)
   yield new
  else:
   for shift in [0,-15,15,-30,30,-45,45,-60,60,-75,75,-90,90,105]:
    new=q.copy()
    new[1]=shift;new[2]=wrap(q[2]+turn+shift)
    yield new
if __name__=='__main__':
 from clearance import collisions,screen
 for load,x in [(0,0),(.1,0),(.1,77.49),(.1,-77.49)]:
  link=links(load,x)
  for j in range(1,6):
   q=optimize(link,j)
   t=abs(batch(q,link)[0,j])
   candidates=sorted(equivalent(q,j),key=lambda q:np.linalg.norm(q))
   for c in candidates:
    if not collisions(c,True,screen):break
   print(load,x,j+1,round(t,7),c.round(2),collisions(c,True,screen),flush=True)
