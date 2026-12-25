from mechanics import *
def dynamics(q,link):
 # Torque to drive: H + B[:,j]*omega_j² + D[:,j]*alpha_j (one moving axis).
 M,C,I=link
 T=fk(q);p,u=axes(T);R=T[:,:3,:3]
 c=apply(T,C);ip=R@I@R.transpose((0,2,1))
 B=np.zeros((6,6));D=np.zeros_like(B)
 H,m,ctr,J,_,_=calc(q,link)
 for j in range(6):
  for k in range(j+1,7):
   r=(c[k]-p[j])*.001
   Ft=M[k]*np.cross(u[j],r)
   Fr=np.cross(u[j],Ft)
   Mt=ip[k]@u[j]
   Mr=np.cross(u[j],Mt)
   rr=(c[k]-p[:k])*.001
   D[:k,j]+=np.sum(u[:k]*(Mt+np.cross(rr,Ft)),axis=1)
   B[:k,j]+=np.sum(u[:k]*(Mr+np.cross(rr,Fr)),axis=1)
 assert np.allclose(D,D.T) and np.allclose(D.diagonal(),J) and np.max(abs(B.diagonal()))<1e-9
 return -H,B,D
def support(H,B,j,cap=4.):
 if abs(H).max()>cap:return 0.,int(np.argmax(abs(H)))
 b=B[:,j]
 limits=(cap-np.sign(b)*H)/np.maximum(abs(b),1.e-16)
 k=limits.argmin()
 return np.sqrt(limits[k])*30/np.pi,k
def mlimit(T0,T1,cap):
 cap=np.broadcast_to(cap,(6,))
 if np.any(np.abs(T0)>cap+1.e-9):return None
 d=T1-T0
 cut=(cap-np.sign(d)*T0)/np.maximum(abs(d),1.e-16)
 return cut.min(),cut.argmin()+1
if __name__=='__main__':
 from scipy.optimize import brentq
 from bounds import envelope
 np.set_printoptions(precision=6,suppress=True)
 q=np.zeros(6)
 for a,x in [(0,0),(.1,0),(.1,77.49),(.1,-77.49)]:
  l=links(a,x)
  H,B,D=dynamics(q,l)
  print(a,x,H,[(round(n,1),int(k)+1) for n,k in [support(H,B,j) for j in range(6)]])
  print('only q2 threshold',brentq(lambda ang:abs(batch([0,ang,0,0,0,0],l)[0,1])-4,-40,0), 'at -10,-50',batch([[0,-10,0,0,0,0],[0,-50,0,0,0,0]],l)[:,1])
 h,b,_=dynamics(q,links())
 h1,b1,_=dynamics(q,links(1,0))
 print(b)
 for rpm,cap in [(0,4.),(30,4.),(60,4.),(120,4.),(180,4.),(240,4.),(250,3.58),(260,2.69)]:
  w=rpm*np.pi/30
  lim=np.ones(6)*4;lim[1]=cap
  print(rpm,mlimit(h+b[:,1]*w**2,h1+b1[:,1]*w**2,lim))
 for opt in (dict(),dict(rho=1.04),dict(motor=314,rho=1.04,extra=0,rotor=50),dict(motor=320,extra=2,rotor=20,harness=10)):
  l=links(**opt)
  print(opt,l[0].sum(),envelope(l)[0],abs(batch([0,-10,0,0,0,0],l)[0,1]))
