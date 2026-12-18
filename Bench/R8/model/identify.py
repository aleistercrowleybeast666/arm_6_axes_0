"""Fit stages 1..5 only. Stage 6 is an independent position-gain holdout."""
import csv, json, math
from pathlib import Path
import numpy as np
from scipy.optimize import least_squares
from cybergear import simulate, POSITION_KEYS

ROOT=Path(__file__).resolve().parent
def traces(mid):
    with (ROOT/'bench.csv').open() as f:
        rows=[r for r in csv.DictReader(f) if int(r['id'])==mid]
    for stage in range(1,7):
        for d in (1,-1):
            data=[r for r in rows if int(r['stage'])==stage and int(r['direction'])==d]
            assert len(data)==120
            a=data[0]
            t,q,w,i=np.array([[float(r[k]) for k in ('t_ms','q_rad','w_rad_s','iq_A')] for r in data]).T
            assert np.all(np.diff(t)>0) and t[-1]<400 and float(a['spd_ki'])==.002
            yield stage,dict(kp=float(a['loc_kp']),speed_kp=float(a['spd_kp']),
                             cap=float(a['cap_rad_s']),goal=float(a['goal_rad'])),t*.001,q,w,i

def windows(case,shift):
    _,_,t,q,w,iq=case
    # Integrate over overlapping ~15 ms windows to suppress differentiation noise.
    def integ(y):
        z=np.cumsum((y[1:]+y[:-1])*np.diff(t)*.5)
        return z[5:]-z[:-5]
    return np.array([integ(np.interp(t+shift*.001,t,iq)), -integ(w), -integ(np.tanh(w/.6)),
                     w[6:]-w[1:-5]]).T

def plant_fit(train,test):
    def residual(x,split):
        data=np.vstack([windows(c,x[3]) for c in split])
        return data[:,:3]@x[:3]-data[:,3]
    res=least_squares(residual,[290.,3.,45.,0.],bounds=([1.,0.,0.,-5.],[1200.,100.,500.,5.]),
                      loss='soft_l1',f_scale=.35,args=(train,),x_scale='jac')
    assert res.success
    print('plant',res.x,'dv RMSE',np.mean(residual(res.x,test)**2)**.5,flush=True)
    return dict(zip(('iq_gain','viscous_rate','coulomb_accel','sample_shift_ms'),res.x.tolist()))

def predict(p,case):
    _,args,t,q,w,i=case
    ts,qs,ws=np.array(simulate(p,**args)).T
    return np.interp(t,ts,qs)-q,np.interp(t,ts,ws)-w

def fit(train):
    def loss(p):
        values=[]
        for sample in train:
            q,w=predict(p.tolist(),sample)
            values.extend([q*40,w])
        return np.concatenate(values)
    x=[45,60,1900,22,3,1,1,50,900,20,4,65,140,1]
    lo=[10,10,0,0,.01,0,.6,5,300,0,0,0,10,0]
    hi=[150,250,5000,200,12,8,1.5,300,1800,80,40,200,500,1]
    result=least_squares(loss,x,bounds=(lo,hi),x_scale='jac',max_nfev=80,ftol=1e-5)
    print('fit',result.nfev,result.cost,result.message,result.x,flush=True)
    if not result.success:
        raise RuntimeError(result.message)
    return dict(zip(POSITION_KEYS,result.x.tolist(),strict=True))

def run():
    params={}
    for mid in ('generic',1,5):
        cases=[c for j in ((1,5) if mid=='generic' else (mid,)) for c in traces(j)]
        train=[c for c in cases if c[0]<6]
        test=[c for c in cases if c[0]==6]
        plant=plant_fit(train,test)
        p=fit(train)
        for stage in range(1,7):
            q,w=np.hstack([predict(p,c) for c in cases if c[0]==stage])
            print(mid,stage,'rmse',np.degrees(np.mean(q*q)**.5),np.mean(w*w)**.5,'max',np.degrees(abs(q).max()),flush=True)
        params[str(mid)]=dict(plant=plant,position=p)
    (ROOT/'parameters.json').write_text(json.dumps(params,indent=2)+'\n',newline='\n')
if __name__=='__main__':
    run()
