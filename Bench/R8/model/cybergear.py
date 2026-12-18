"""Offline, SI units at the output shaft. No device or network dependencies."""
from pathlib import Path
from math import tanh, isfinite
import json

POSITION_KEYS = ('drive_gain','brake_gain','integral_gain','integral_leak',
                 'lag_ms','delay_ms','outer_scale','speed_rolloff','accel_at_30',
                 'accel_per_kp','speed_loss','brake_slope','integral_limit','wind_reduction')

def parameters(motor_id='generic'):
    return json.loads(Path(__file__).with_name('parameters.json').read_text())[str(motor_id)]

def plant_acceleration(plant, speed, iq, *, kt=None, load_nm=0., load_inertia=0.):
    """Effective iq -> shaft acceleration. Positive load opposes positive motion.
    Torque-domain loads require calibrated Nm / A of reported iq at the output.
    """
    a,b,c=plant['iq_gain'],plant['viscous_rate'],plant['coulomb_accel']
    free=a*iq-b*speed-c*tanh(speed/.6)
    if not (load_nm or load_inertia):
        return free
    if kt is None or kt<=0 or load_inertia<0:
        raise ValueError('Provide a calibrated positive kt and nonnegative reflected inertia')
    return (free-a*load_nm/kt)/(1+a*load_inertia/kt)

class Drive:
    """Discrete 1 ms closed-loop surrogate. Position and speed are shaft-side.
    Instantiate a fresh drive for a step starting from rest, or advance an
    existing drive one tick at a time. Only isolated steps have been validated.
    """
    def __init__(self, p, *, kp=47., speed_kp=1.15, cap=30., q0=0.):
        if not all(map(isfinite,(kp,speed_kp,cap,q0))) or not (
                12<=cap<=30 and 30<=kp<=53 and 1<=speed_kp<=1.15):
            raise ValueError('Parameters outside bench range')
        self.p=tuple(p[key] for key in POSITION_KEYS) if isinstance(p,dict) else tuple(p)
        self.kp,self.speed_kp,self.cap=kp,speed_kp,cap
        self.q=q0
        self.w=self.z=self.u=0.
        self.k=0

    def step(self,goal):
        """Advance a powered drive. Returns (position_rad, speed_rad_s)."""
        if not isfinite(goal):
            raise ValueError('Nonfinite position')
        acc,brake,ki,leak,tau,delay,scale,ceiling,rise,offset,drag,slope,imax,wind=self.p
        kp,speed_kp,cap=self.kp,self.speed_kp,self.cap
        q,w,z,u=self.q,self.w,self.z,self.u
        self.k+=1
        h=min(.001,max(0.,self.k*.001-delay*.001))
        err=goal-q
        ref=min(cap,max(-cap,kp*err*scale))
        e=ref-w
        # Effective speed regulator with separate drive and braking slopes.
        gain=brake+slope*abs(w)/30 if e*w<0 else acc
        # Reduce integral accumulation when the speed cap approaches no-load speed.
        fade=1.-wind*max(0.,(abs(ref)-20.)/10.) if e*ref>0 else 1.
        z=min(imax,max(-imax,z+h*(ki*e*fade-leak*z)))
        demand=gain*speed_kp*e+z-drag*w
        peak=rise+offset*(kp-30)
        if demand*w>=0:
            demand=min(peak,max(-peak,demand))
        demand=min(2300.,max(-2300.,demand))
        u+=h/(tau*.001+h)*(demand-u) if h else 0.
        a=min(ceiling*(29.5-w),max(-ceiling*(29.5+w),u))
        q+=h*(w+.5*h*a)
        w+=h*a
        self.q,self.w,self.z,self.u=q,w,z,u
        return q,w

def simulate(p, goal, *, kp=47., speed_kp=1.15, cap=30., duration=.4, q0=0.):
    """Isolated position step. Returns rows of (seconds, rad, rad/s)."""
    if not 0.001<=duration<=60:
        raise ValueError('Invalid duration')
    drive=Drive(p,kp=kp,speed_kp=speed_kp,cap=cap,q0=q0)
    rows=[(0.,q0,0.)]
    for k in range(1,round(duration*1000)+1):
        rows.append((k*.001,*drive.step(goal)))
    return rows
