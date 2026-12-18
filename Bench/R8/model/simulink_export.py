"""Export a flat Simulink MDL and a native MATLAB builder from the same signal graph."""
from pathlib import Path
import csv
import math
import re
from cybergear import parameters, Drive

OUT=Path(__file__).resolve().parent/'simulink'
p=parameters('generic')['position']
def f(k):
    return format(p[k],'.14g')
def clip(x,lim):
    return f'(abs(({x})+({lim}))-abs(({x})-({lim})))*0.5'

# All block expressions operate on muxed scalar doubles. The tags in each
# input list give the exact order of u(1), u(2), ... in the Simulink Fcn.
sources={'Target_rad':('cmd','pi'),'Position_Kp':('kp','47'),
         'Speed_Kp':('ks','1.15'),'Limit_rad_s':('vmax','30'),'Tick_seconds':('dt','0.001')}
state={'q':('qNext','0'),'w':('wNext','0'),'integral':('zNext','0'),
       'lag':('lagNext','0'),'h':('dt',format(.001*(1-p['delay_ms']),'.16g'))}
functions=[
    ('Speed_reference','cmd q kp vmax','ref',clip(f"(u(1)-u(2))*u(3)*{f('outer_scale')}",'u(4)')),
    ('Speed_error','ref w','err','u(1)-u(2)'),
    ('Anti_windup','ref err','fade',f"1-{f('wind_reduction')}*(u(1)*u(2)>0)*(abs(u(1))>20)*(abs(u(1))-20)/10"),
    ('Integral_update','integral h err fade','zNext',
     clip(f"u(1)+u(2)*({f('integral_gain')}*u(3)*u(4)-{f('integral_leak')}*u(1))",f('integral_limit'))),
    ('Drive_or_brake','err w','reg',f"{f('drive_gain')}+(u(1)*u(2)<0)*({f('brake_gain')}+{f('brake_slope')}*abs(u(2))/30-{f('drive_gain')})"),
    ('Speed_control','reg ks err zNext w','req',f"u(1)*u(2)*u(3)+u(4)-{f('speed_loss')}*u(5)"),
    ('Accel_bound','req w kp','amax',f"2300+(u(1)*u(2)>=0)*({f('accel_at_30')}+{f('accel_per_kp')}*(u(3)-30)-2300)"),
    ('Limit_accel','req amax','bounded',clip('u(1)','u(2)')),
    ('Actuator_lag','lag h bounded','lagNext',f"u(1)+u(2)/({f('lag_ms')}*0.001+u(2))*(u(3)-u(1))"),
    ('Speed_rolloff','lagNext w','accel',
     clip(f"u(1)+{f('speed_rolloff')}*u(2)",f"{f('speed_rolloff')}*29.5")+f"-{f('speed_rolloff')}*u(2)"),
    ('Position_update','q h w accel','qNext','u(1)+u(2)*(u(3)+0.5*u(2)*u(4))'),
    ('Velocity_update','w h accel','wNext','u(1)+u(2)*u(3)')]

blocks={}
lines=[]
def block(name,kind,x,y,width,height,**params):
    assert name not in blocks
    blocks[name]=(kind,[x,y,x+width,y+height],params)
    return name
def wire(a,b,k=1):
    lines.append((a,b,k))
def tag(a,label,x,y):
    wire(a,block('put_'+label,'Goto',x,y-10,77,20,ShowName='off',GotoTag=label,TagVisibility='local'))
def get(label,dest,x,y):
    return block(dest+'_from_'+label,'From',x,y-9,76,18,ShowName='off',GotoTag=label)
def mux(name,labels,x,y):
    labels=labels.split()
    n=len(labels)
    m=block(name+'_mux','Mux',x+96,y-11*n,5,22*n,ShowName='off',Inputs=str(n))
    for i,label in enumerate(labels):
        wire(get(label,name,x,y+11*(2*i+1-n)),m,i+1)
    return m

def graph():
    for j,(name,(signal,value)) in enumerate(sources.items()):
        y=40+61*j
        wire(block(name,'Constant',27,y-12,85,24,Value=value,SampleTime='0.001'),
             block('put_'+signal,'Goto',147,y-10,77,20,ShowName='off',GotoTag=signal,TagVisibility='local'))
    for j,(signal,(feed,ic)) in enumerate(state.items()):
        y=362+62*j
        z=block('Memory_'+signal,'UnitDelay',113,y-13,44,26,InitialCondition=ic,SampleTime='0.001')
        wire(get(feed,z,12,y),z)
        tag(z,signal,180,y)
    for i,(name,feeds,dest,expr) in enumerate(functions):
        x,y=292+392*(i//6),70+119*(i%6)
        n=block(name,'Fcn',x+122,y-20,144,40,Expr=expr)
        wire(mux(name,feeds,x,y),n)
        tag(n,dest,x+287,y)
    for j,(signal,title) in enumerate([('q','Position_rad'),('w','Speed_rad_s')]):
        y=63+68*j
        wire(get(signal,title,1073,y),block(title,'Scope',1181,y-18,48,36))
    sink=block('Log_q_w','ToWorkspace',1184,204,78,37,VariableName='cg_state',
               MaxDataPoints='inf',SaveFormat='Array',SampleTime='-1')
    wire(mux('Log','q w',1055,222),sink)
    assert len({(b,k) for a,b,k in lines})==len(lines)
    assert len({a for a,b,k in lines})==len(lines)
    for n,(kind,_,opts) in blocks.items():
        if kind=='From':
            assert 'put_'+opts['GotoTag'] in blocks
        nin=int(opts.get('Inputs',0 if kind in {'From','Constant'} else 1))
        assert sorted(k for a,b,k in lines if b==n)==list(range(1,nin+1))

def emit():
    name='CyberGearOffline'
    mdl=['Model {',f'  Name "{name}"','  Version 5.0','  StartTime "0.0"','  StopTime "0.4"',
         '  Solver "FixedStepDiscrete"','  FixedStep "0.001"','  System {',f'    Name "{name}"',
         '    Location [20, 40, 1330, 830]','    ZoomFactor "85"']
    matlab=['function [model,out] = make_cybergear()',
            '% Offline simulation only. Generates a separate SLX without opening the MDL.',
            "model = 'CyberGearGeneric';","folder = fileparts(mfilename('fullpath'));",
            "file = fullfile(folder,[model '.slx']);",
            "assert(~bdIsLoaded(model) && ~isfile(file),'Close the model and move the previous SLX before rebuilding.');",
            "load_system('simulink');","new_system(model);",
            "set_param(model,'SolverType','Fixed-step','Solver','FixedStepDiscrete', ...",
            "    'FixedStep','0.001','StartTime','0','StopTime','0.4','ReturnWorkspaceOutputs','on');"]
    for n,(kind,pos,opts) in blocks.items():
        loc='['+' '.join(map(str,pos))+']'
        mdl+=['    Block {',f'      BlockType {kind}',f'      Name "{n}"',f'      Position {loc}']
        src='simulink/User-Defined Functions/Fcn' if kind=='Fcn' else 'built-in/'+kind
        params=[f"'{key}','{val}'" for key,val in opts.items()]
        matlab.append(f"add_block('{src}',[model '/{n}'],'Position',{loc}"+''.join(','+v for v in params)+');')
        for key,val in opts.items():
            literal=val if key=='ShowName' else '"'+val+'"'
            mdl.append(f'      {key} {literal}')
        mdl.append('    }')
    for a,b,k in lines:
        mdl+=['    Line {',f'      SrcBlock "{a}"','      SrcPort 1',f'      DstBlock "{b}"',f'      DstPort {k}','    }']
        matlab.append(f"add_line(model,'{a}/1','{b}/{k}','autorouting','on');")
    mdl+=['  }','}']
    matlab+=["set_param(model,'SimulationCommand','update');","save_system(model,file);",
             "out = sim(model);","x = out.get('cg_state');",
             "ref = readmatrix(fullfile(folder,'reference.csv'));",
             "assert(isequal(size(x),[401 2]),'Expected 401 position and speed samples.');",
             "delta = abs(x-ref(:,2:3));","assert(max(delta(:)) < 1e-6,'Reference trajectory mismatch.');",
             "open_system(model);","set_param(model,'ZoomFactor','FitSystem');",
             "figure('Name','CyberGear offline');","subplot(2,1,1); plot(ref(:,1),x(:,1)*180/pi); ylabel('Angle (deg)'); grid on;",
             "subplot(2,1,2); plot(ref(:,1),x(:,2)); ylabel('Speed (rad/s)'); xlabel('Time (s)'); grid on;","end"]
    for dest,code in [('CyberGearOffline.mdl',mdl),('make_cybergear.m',matlab)]:
        (OUT/dest).write_text('\n'.join(code)+'\n',encoding='ascii',newline='\n')

def audit():
    # Evaluate the same scalar expressions used by the exported blocks with
    # old-state reads and simultaneous unit-delay updates. Never load user code.
    def compile_expr(expr):
        assert re.fullmatch(r'[0-9e.+*/()<>aubs= -]+',expr)
        return compile(re.sub(r'u\(([0-9]+)\)',r'v[\1]',expr),'<Fcn>','eval')
    funcs=[(inputs.split(),result,compile_expr(expr)) for _,inputs,result,expr in functions]
    largest=0.
    reference=[]
    for kp,ks,cap in [(47,1.15,30),(30,1.,12),(30,1.15,12),(30,1.15,30),(45,1.15,30),(53,1.15,30)]:
        for cmd in (math.pi,-math.pi):
            drive=Drive(p,kp=kp,speed_kp=ks,cap=cap)
            signals=dict(cmd=cmd,kp=kp,ks=ks,vmax=cap,dt=.001)
            signals.update({k:float(init) for k,(_,init) in state.items()})
            for i in range(401):
                if kp==47 and cmd>0:
                    reference.append((i*.001,drive.q,drive.w))
                largest=max(largest,abs(drive.q-signals['q']),abs(drive.w-signals['w']))
                for feed,dest,expr in funcs:
                    v=[None]+[signals[k] for k in feed]
                    signals[dest]=eval(expr,{'__builtins__':{},'abs':abs,'v':v})
                signals.update({k:signals[feed] for k,(feed,_) in state.items()})
                drive.step(cmd)
    assert largest<1e-7, largest
    with (OUT/'reference.csv').open('w',newline='') as file:
        csv.writer(file,lineterminator='\n').writerows(reference)
    print(len(blocks),'blocks',len(lines),'lines',len(reference),'reference ticks, max difference',largest)
if __name__=='__main__':
    graph()
    audit()
    emit()
