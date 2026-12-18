"""R8 fixed two-motor bench. Start operations are signed once and never retried."""
import argparse,struct,time,math,json
from identity import credentials,UID
from wifi import transact
from pair import inventory

KEYS=(bytes.fromhex('b82031313033310a'),bytes.fromhex('9962313130333103'))
def report(ip):
    st,b=inventory(ip)
    if len(b)!=128:raise RuntimeError('Wrong profile')
    r=dict(zip('ticket stage phase code legs disabled samples ms'.split(),struct.unpack_from('<8I',b)))
    for j,m in enumerate(st['motors']):
        s=struct.unpack_from('<8f8h',b,32+48*j)
        q=dict(zip('origin last peak_A peak_speed min_V max_V over_rad ki_command'.split(),s))
        q.update(ends=[a/100 for a in s[8:]],rpm=s[3]*30/math.pi,overshoot_deg=math.degrees(s[6]))
        r[str(m['id'])]=q
    print(json.dumps(dict(bus=st,run=r)),flush=True)
    return st,r

def check(st):
    if st['count']!=2 or st['ecr']:raise RuntimeError('Bus not ready')
    for j,m in enumerate(st['motors']):
        if m['id']!=(1,5)[j] or bytes.fromhex(m['uid'])!=KEYS[j] or m['valid']!='0x3ff':
            raise RuntimeError('Motor identity or register mismatch')
        if (m['mode']!=0 or not 20<m['V']<25.5 or not abs(m['speed_rad_s'])<.25 or
            not abs(m['iq_A'])<.15 or abs(m['limit_rad_s']-8)>.001 or
            abs(m['spd_ki']-.002)>.000001 or abs(m['limit_A']-(23,20)[j])>.001 or
            abs(m['loc_kp']-(30,200)[j])>.01 or abs(m['spd_kp']-1)>.001):
            raise RuntimeError(('Unexpected settings or feedback',m))
def complete(st,r,stage):
    check(st)
    if r['code'] or r['phase'] or r['stage']!=stage or r['disabled']!=3:
        raise RuntimeError(('Stopped or unconfirmed, no automatic retry',r))
    if stage==0 and not 1999<=r['ms']<=2001:raise RuntimeError('Dry timer not confirmed')
    if stage and r['legs']!=8:raise RuntimeError('Incomplete')
    for j,m in enumerate(st['motors']):
        a=r[str(m['id'])]
        if abs(a['origin']-m['pos_rad'])>.028:raise RuntimeError('Not at starting position')
        if stage==0 or stage&(1<<j):
            if abs(a['ki_command']-.0018)>.000001:raise RuntimeError('Ki check failed')
        for k,deg in enumerate(a['ends']):
            expected=180 if stage&(1<<j) and k%2==0 else 0
            if abs(deg-expected)>1.44:raise RuntimeError('Travel anomaly')
def submit(ip,stage):
    st,r=report(ip)
    check(st)
    if stage:complete(st,r,stage-1)
    elif r['phase'] or r['code'] or r['ms'] or r['stage']:raise RuntimeError('Already tested')
    body=struct.pack('<8s8s8s10I',b'DUALPOS1',*KEYS,int(st['boot'],16),r['ticket'],st['version'],
                     stage,180,2000,4,30,1800,0)
    base={'A':0x08040800,'B':0x08008800}[st['slot']]
    raw=struct.pack('<8sIII12s',b'LQR8G474',0x80000000|st['version'],base,64,UID)+body
    print('Signing stage',stage,flush=True)
    packet=credentials()[0].sign(raw)+raw
    try:
        reply,_=transact(ip,b'S',packet)
        print('ACK',reply['error'],flush=True)
    except (OSError,EOFError) as e:print('Lost ACK, read only from here',repr(e),flush=True)
    end=time.monotonic()+52
    while time.monotonic()<end:
        time.sleep(.22)
        try:st2,r2=report(ip)
        except (OSError,EOFError) as e:
            print('Read error',str(e),flush=True)
            continue
        if st['boot']!=st2['boot']:raise RuntimeError('Reset')
        if r2['phase']:continue
        complete(st2,r2,stage)
        print('PASS stage',stage,'disabled, original settings confirmed',flush=True)
        return
    raise RuntimeError('Status timeout')
if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('--ip',default='192.168.5.191')
    p.add_argument('command',choices=['status','dry','id1','id5','both'])
    a=p.parse_args()
    if a.command=='status':report(a.ip)
    else:submit(a.ip,['dry','id1','id5','both'].index(a.command))
