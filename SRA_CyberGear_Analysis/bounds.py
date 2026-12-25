from mechanics import *
def envelope(link,step=.5):
 # Gravity upper bound over unrestricted revolute angles, 1st moments kg mm.
 m,c,I=link
 A=m[1:,None]*(c[1:]-P)
 A[:-1]+=np.diff(P,axis=0)*m[:1:-1].cumsum()[::-1,None]
 assert abs(U[1]@U[2]+1)<1e-9 and all(abs(U[j]@U[j+1])<1e-9 for j in (2,3,4))
 vec=lambda k: np.cross(U[k],U[k+1])
 F6=np.linalg.norm(np.cross(U[5],A[5]))
 angles=np.radians(np.arange(0,360,step))
 R6=Rotation.from_rotvec(angles[:,None]*U[5]).as_matrix()
 W5=A[4]+R6@A[5]
 rho5=np.linalg.norm(np.cross(U[4],W5),axis=1)
 F5=max(rho5)
 # q5 orbits U5. Free phase t spans circle in the plane of U4 and U4 x U5.
 Y=A[3]@U[4]+W5@U[4]
 Z=A[3]@vec(3)+rho5[:,None]*np.sin(angles)
 X=A[3]@U[3]+rho5[:,None]*np.cos(angles)
 r4=np.hypot(Z,Y[:,None])
 F4=r4.max()
 # q4 orbits U4. Orient transverse projection in O3 plane.
 F3=np.hypot(A[2]@U[3]+X,abs(A[2]@vec(2))+r4).max()
 F2=F3+np.linalg.norm(np.cross(U[1],A[1]))
 h=np.radians(step)
 # Fixed q5 or q6 gives sinusoidal torque. Worst interpolation error <= h² sup |f''|/8.
 grid=np.array([0,F2,F3,F4,F5,F6])*G*.001
 err=G*.001*h**2/8*np.array([0]+[np.linalg.norm(A[4])+2*np.linalg.norm(A[5])]*3+[np.linalg.norm(A[5]),0])
 return grid,grid+err+1e-8
if __name__=='__main__':
 for a,b in [(0,0),(.1,0),(.1,77.49),(.1,-77.49)]:print(a,b,envelope(links(a,b)))
