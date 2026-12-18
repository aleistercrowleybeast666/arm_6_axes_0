"""Compare entirely held-out stage 6 to a simulation started from rest."""
import csv
import math
from pathlib import Path
import json
import numpy as np
from cybergear import parameters,simulate,Drive,plant_acceleration
from identify import traces, windows, ROOT

def evaluate(mid):
    cfg=parameters('generic')
    cases=[c for c in traces(mid) if c[0]==6]
    assert len(cases)==2 and all(c[1]['kp']==47 for c in cases)
    table=[]
    for _,args,t,q,w,iq in cases:
        ts,qs,ws=np.asarray(simulate(cfg['position'],**args)).T
        qp,wp=np.interp(t,ts,qs),np.interp(t,ts,ws)
        for row in zip(t*1000,np.degrees(q),np.degrees(qp),w,wp,iq):
            table.append([mid,1 if args['goal']>0 else -1,*row])
    _,_,t,q,qp,w,wp,iq=np.array(table).T
    plant=cfg['plant']
    data=np.vstack([windows(c,plant['sample_shift_ms']) for c in cases])
    dv=data[:,:3]@np.array([plant[k] for k in ('iq_gain','viscous_rate','coulomb_accel')])-data[:,3]
    rmse=lambda x: math.sqrt(np.mean(x*x))
    metrics=dict(position_rmse_deg=rmse(qp-q),position_max_deg=float(abs(qp-q).max()),
                 speed_rmse_rad_s=rmse(wp-w),speed_max_rad_s=float(abs(wp-w).max()),
                 delta_speed_window_rmse_rad_s=rmse(dv))
    return table,metrics

def check(mid):
    cfg=parameters('generic')
    assert plant_acceleration(cfg['plant'],0,0)==0
    assert plant_acceleration(cfg['plant'],0,1)==cfg['plant']['iq_gain']
    try:
        plant_acceleration(cfg['plant'],0,1,load_nm=.1)
    except ValueError:
        pass
    else:
        raise AssertionError('Load conversion must require calibrated torque constant')
    for kp in (30,45,47,53):
        for cap in (12,30):
            a=Drive(cfg['position'],kp=kp,cap=cap)
            b=Drive(cfg['position'],kp=kp,cap=cap)
            for k in range(1500):
                q,w=a.step(math.pi)
                q2,w2=b.step(-math.pi)
                assert abs(q+q2)<1e-9 and abs(w+w2)<1e-9 and abs(w)<32
            assert abs(q-math.pi)<.012 and abs(w)<.1,(mid,kp,cap,q,w)
    _,m=evaluate(mid)
    assert m['position_rmse_deg']<1.5 and m['speed_rmse_rad_s']<.7
    assert m['delta_speed_window_rmse_rad_s']<.9

def plot(rows,metrics):
    import matplotlib
    matplotlib.use('Agg')
    import matplotlib.pyplot as plt
    plt.rcParams.update({'font.sans-serif':['Microsoft YaHei','DejaVu Sans'],'axes.unicode_minus':False,
                         'axes.spines.top':False,'axes.spines.right':False,'axes.spines.left':False,
                         'axes.edgecolor':'#cfd8da','text.color':'#17374c','axes.labelcolor':'#405666',
                         'xtick.color':'#53697b','ytick.color':'#53697b','font.size':10})
    fig,axes=plt.subplots(3,2,figsize=(12,7.8),sharex=True,sharey='row')
    fig.subplots_adjust(left=.095,right=.975,bottom=.105,top=.81,hspace=.26,wspace=.1)
    fig.text(.06,.94,'CyberGear   /   通用模型与 180° 空载往返实测',fontsize=18,weight='bold')
    fig.text(.06,.893,'独立验证组     位置 Kp 47     速度 Kp 1.15     Ki 0.002     上限 30 rad/s     首轮正反向各 120 个采样点',fontsize=10)
    for col,mid in enumerate((1,5)):
        axes[0,col].set_title(f"ID {mid}     角度 RMSE {metrics[mid]['position_rmse_deg']:.2f}°",loc='left',pad=12)
        for d,color in [(1,'#1662ad'),(-1,'#c45814')]:
            _,_,t,q,qp,w,wp,iq=np.array([r for r in rows if r[0]==mid and r[1]==d]).T
            for ax,y,yp in [(axes[0,col],q,qp),(axes[1,col],w,wp)]:
                ax.plot(t,d*y,color=color,lw=1.8,label='正向实测' if d==1 else '反向实测')
                if d==1:
                    ax.plot(t,d*yp,color='#202f3a',lw=1.4,ls=(0,(4,3)),zorder=5,label='正向仿真')
            axes[2,col].plot(t,d*(qp-q),color=color,lw=1.65)
        axes[2,col].axhline(0,color='#98a8af',lw=.8)
        axes[2,col].set_xlabel('距目标帧发送时间 (ms)')
        for ax in axes[:,col]:
            ax.grid(axis='y',color='#e6edef',linewidth=.8)
            ax.tick_params(length=0,pad=6)
            ax.set_xlim(0,360)
            ax.set_xticks(range(0,361,60))
    for ax,title in zip(axes[:,0],('行程 (°)','转速 (rad/s)','仿真减实测 (°)')):
        ax.set_ylabel(title)
    axes[0,0].set_yticks([0,45,90,135,180])
    axes[2,0].set_ylim(-2.6,2.6)
    axes[2,0].set_yticks([-2,-1,0,1,2])
    handles,labels=axes[0,0].get_legend_handles_labels()
    fig.legend(handles,labels,loc='upper right',bbox_to_anchor=(.985,.974),ncol=3,frameon=False)
    fig.text(.06,.023,'反向按行程方向取正。误差图分别使用各自方向的仿真值。回程目标采用去程结束时的实测行程。',fontsize=9,color='#53697b')
    fig.savefig(ROOT/'validation.png',dpi=122)
    plt.close(fig)

if __name__=='__main__':
    import sys
    rows=[]
    metrics={}
    for mid in (1,5):
        check(mid)
        samples,metrics[mid]=evaluate(mid)
        rows.extend(samples)
    print(json.dumps(metrics,indent=2))
    if '--export' in sys.argv:
        path=ROOT/'validation.csv'
        with path.open('w',newline='') as f:
            writer=csv.writer(f,lineterminator='\n')
            writer.writerow(['id','direction','t_ms','meas_deg','sim_deg','meas_rad_s','sim_rad_s','meas_iq_A'])
            for row in rows:
                writer.writerow([round(x,6) for x in row])
        plot(rows,metrics)
