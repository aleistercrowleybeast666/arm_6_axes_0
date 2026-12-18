"""Four local pairs. Only a fresh, explicit start is signed. Monitoring is read-only."""
import argparse,struct,time,json,math
from wifi import transact
from identity import credentials,UID
from pulse import EXPECTED

def sense(ip,preflight=False,position=False):
    st,b=transact(ip,b'C')
    if not st['live'] or st['error'] or not st['fk_ok'] or len(b)!=256:
        raise RuntimeError(('No sequence telemetry',st,len(b)))
    ident,serial,tries,psr,ecr,mask,mode,v,pos,speed,iq,limit,limspd=struct.unpack_from('<I8sIIIII6f',b)
    labels='stamp spent code drive_ms disabled samples feedback completed p0 pos peak_rad_s peak_A min_V max_V temp_C post_speed post_A post_pos'.split()
    values=struct.unpack_from('<8I26f',b,120)
    r=dict(zip(labels,values))
    r['feedback']=hex(r['feedback'])
    if position:r['end_deg']=[round(math.degrees(v),4) for v in values[18:26]]
    else:r['rpm']=[round(v*30/math.pi,3) for v in values[18:26]]
    r['max_abs_iq_A']=[round(v,4) for v in values[26:34]]
    live=ident!=0
    state=dict(boot=st['boot'],version=st['version'],busy=not live,record=r)
    if live:state.update(id=ident>>8,mode=mode&255,V=v,rad=pos,rad_s=speed,iq_A=iq,limit_A=limit,limit_rad_s=limspd,can_errors=ecr)
    print(json.dumps(state),flush=True)
    if preflight:
        if (not st['locked'] or ident!=0x05fe or serial!=EXPECTED or st['state']!=0 or ecr&0xffff or psr&0xe0 or
            mask!=127 or mode&255 or not 20<v<25.5 or not abs(iq)<.12 or not abs(speed)<.25 or
            not math.isfinite(pos) or r['spent'] or not r['stamp']):
            raise RuntimeError('Preflight interlock closed')
    return st,r,live

def issue(ip,fire,position=False):
    st,rep,_=sense(ip,True,position)
    if fire and (not rep['disabled'] or rep['code'] or not 1999<=rep['completed']<=2001):
        raise RuntimeError('Require dry timer test and stop acknowledgement')
    base={'A':0x08040800,'B':0x08008800}[st['slot']]
    body=struct.pack('<8s8s6I24x',b'POS4PAIR' if position else b'SPD4PAIR',EXPECTED,int(st['boot'],16),rep['stamp'],
                     (180 if position else 200) if fire else 0,2000 if fire else 0,st['version'],5)
    message=struct.pack('<8sIII12s',b'LQR8G474',st['version']|0x80000000,base,64,UID)+body
    command=credentials()[0].sign(message)+message
    print(('Signed position test, 4 pairs' if position else 'Signed speed test, 4 pairs') if fire else 'Dry checks, no enable',flush=True)
    try:
        reply,_=transact(ip,b'S',command)
        print('ack',reply['error'],flush=True)
    except (OSError,EOFError) as ex:
        print('Lost ACK, inspecting only',repr(ex),flush=True)
    deadline=time.monotonic()+58
    while time.monotonic()<deadline:
        time.sleep(.24)
        try:st2,r,idle=sense(ip,position=position)
        except (OSError,EOFError) as ex:
            print('Read error',str(ex),flush=True)
            continue
        if st['boot']!=st2['boot']:raise RuntimeError('Rebooted')
        if not idle:continue
        if r['code'] or not r['disabled'] or r['spent']!=int(fire):raise RuntimeError('Check the report; no retry')
        if fire:
            if r['completed']!=8 or (not position and abs(r['drive_ms']-16000)>16):raise RuntimeError('Incomplete')
            if position and any(abs(val-(0 if i%2 else 180))>1.44 for i,val in enumerate(r['end_deg'])):
                raise RuntimeError('Position outside tolerance')
            print('Completed all eight legs; disabled')
        elif not 1999<=r['completed']<=2001:raise RuntimeError('Dry test failed')
        return
    raise TimeoutError('Check state before doing anything else')
if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('--ip',default='192.168.5.191')
    p.add_argument('action',choices=['status','dry','run-id5-200rpm-4pairs','position-status','position-dry','position-id5-180deg-4pairs'])
    a=p.parse_args()
    position=a.action.startswith('position-')
    if a.action.endswith('status'):sense(a.ip,position=position)
    else:issue(a.ip,a.action.endswith('4pairs'),position)
