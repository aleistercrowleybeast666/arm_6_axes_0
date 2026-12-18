"""Signed R8 step response trials. One submission per invocation, no retry."""
import argparse, csv, json, math, struct, time
from pathlib import Path
from identity import credentials, UID, ROOT
from wifi import transact
from dual import KEYS
from pair import inventory

def report(ip):
    st,buf=inventory(ip)
    if len(buf)!=128 or buf[7]!=0x54:
        raise RuntimeError("Expected --tune image")
    r=dict(zip('ticket stage phase code legs disabled samples ms'.split(),struct.unpack_from('<8I',buf)))
    r['stage'] &= 255
    for j,m in enumerate(st['motors']):
        origin,iq,w,over,kp,sp,start,t90,stop,tail,avg,n,*end=struct.unpack_from('<4f8H8h',buf,32+48*j)
        a=dict(origin=origin,peak_A=iq,peak_rad_s=w,overshoot_deg=math.degrees(over),loc=kp,spd100=sp,
               onset_ms=start/10,settle_ms=stop/10,ends=[v/100 for v in end[:r['legs']]])
        if r['stage']<=2:
            a.update(speed90_ms=t90/10,mean_rad_s=avg/1000,mae=tail/1000,count=n)
        else:
            a.update(pos90_ms=t90/10,tail_ms=tail/10)
        r[str(m['id'])]=a
    print(json.dumps(dict(bus=st,run=r)),flush=True)
    return st,r

def idle(st):
    if st['count']!=2 or st['ecr']:
        raise RuntimeError('Check CAN')
    for j,m in enumerate(st['motors']):
        if not (m['id']==(1,5)[j] and bytes.fromhex(m['uid'])==KEYS[j] and m['valid']=='0x3ff'
              and m['mode']==0 and 20<m['V']<25.5 and abs(m['speed_rad_s'])<.25
              and abs(m['iq_A'])<.15 and abs(m['limit_rad_s']-8)<.001
              and abs(m['spd_ki']-.002)<.000001 and abs(m['limit_A']-(23,20)[j])<.001
              and 25<=m['loc_kp']<=(60,200)[j] and .85<=m['spd_kp']<1.201):
            raise RuntimeError(('Unexpected settings',m))

def complete(st,r,stage):
    idle(st)
    if r['code'] or r['phase'] or r['stage']!=stage or r['disabled']!=3:
        raise RuntimeError(('Stopped or unconfirmed',r))
    if stage==0 and not 1999<=r['ms']<=2001:
        raise RuntimeError('Dry test failed')
    if stage and r['legs']!=(8 if stage==6 else 2):
        raise RuntimeError('Incomplete')
    for m in st['motors']:
        a=r[str(m['id'])]
        if abs(a['origin']-m['pos_rad'])>.028:
            raise RuntimeError('Not at starting position')
        for k,deg in enumerate(a['ends']):
            if abs(deg-(0 if k%2 else 180))>1.44:
                raise RuntimeError('Travel anomaly')

def read_trace(ip,st,r):
    # No polling or motion once the pages are consumed.
    path=ROOT/'build/logs'/f"trace-{st['version']}-{st['boot']}-{r['stage']}.csv"
    with path.open('x',newline='') as f:
        out=csv.writer(f,lineterminator='\n')
        out.writerow('stage,id,direction,loc_kp,spd_kp,spd_ki,cap_rad_s,t_ms,q_rad,w_rad_s,iq_A'.split(','))
        for i in range(16):
            hdr,data=transact(ip,b'C')
            if hdr['boot']!=st['boot'] or hdr['error'] or len(data)!=256:
                raise RuntimeError('Lost trace session')
            tag,stage,ix,count=struct.unpack_from('<4sIII',data)
            if tag!=b'TRCE' or ix!=i or stage!=r['stage'] or not 0<count<=120:
                raise RuntimeError(('Trace page',tag,stage,ix,count))
            for k in range(min(15,count-i%8*15)):
                for j,mid in enumerate((1,5)):
                    a=r[str(mid)]
                    t,q,w,iq=struct.unpack_from('<Hhhh',data,16+16*k+8*j)
                    sign=1 if i<8 else -1
                    out.writerow([stage,mid,sign,a['loc'],a['spd100']/100,.002,12 if stage<=2 else 30,
                                  t/10,sign*q/5000,sign*w/500,sign*iq/1000])
            f.flush()
    print('Trace',path,flush=True)

def submit(ip,stage,loc,spd):
    st,r=report(ip)
    idle(st)
    if stage:
        complete(st,r,stage-1)
    elif r['phase'] or r['code'] or r['ms'] or r['stage']:
        raise RuntimeError('Already tested')
    if not (all(30<=k<=60 for k in loc) and all(85<=k<=120 for k in spd)
            and (stage>2 or loc==[30,30])):
        raise ValueError('Outside bench limits')
    gains=[k*1000+s for k,s in zip(loc,spd)]
    body=struct.pack('<8s8s8s10I',b'DUALTUN1',*KEYS,int(st['boot'],16),r['ticket'],st['version'],
                     stage,180,2000,4 if stage==6 else 1,12 if stage<=2 else 30,*gains)
    base={'A':0x08040800,'B':0x08008800}[st['slot']]
    raw=struct.pack('<8sIII12s',b'LQR8G474',0x80000000|st['version'],base,64,UID)+body
    packet=credentials()[0].sign(raw)+raw
    print('Signing once',stage,loc,spd,flush=True)
    try:
        reply,_=transact(ip,b'S',packet)
        print('ACK',reply['error'],flush=True)
    except (OSError,EOFError) as e:
        print('ACK lost, only checking status',repr(e),flush=True)
    end=time.monotonic()+52
    while time.monotonic()<end:
        time.sleep(.23)
        try:
            st2,r2=report(ip)
        except (OSError,EOFError) as e:
            print('Read error',repr(e),flush=True)
            continue
        if st['boot']!=st2['boot']:
            raise RuntimeError('Reset')
        if r2['phase']:
            continue
        complete(st2,r2,stage)
        for j,m in enumerate(st2['motors']):
            a=r2[str(m['id'])]
            old=st['motors'][j]
            expected=(loc[j],spd[j]/100) if stage==6 else (old['loc_kp'],old['spd_kp'])
            if ((a['loc'],a['spd100'])!=(loc[j],spd[j]) or
                abs(m['loc_kp']-expected[0])>.01 or abs(m['spd_kp']-expected[1])>.001):
                raise RuntimeError('Gain readback failed')
        print('PASS disabled',stage,flush=True)
        if stage:
            read_trace(ip,st2,r2)
        return
    raise RuntimeError('Status timeout')

if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('--ip',default='192.168.5.191')
    p.add_argument('action',choices=['status','dry','speed1','speed2','pos1','pos2','pos3','confirm'])
    p.add_argument('--loc',type=int,nargs=2,default=[30,30])
    p.add_argument('--spd100',type=int,nargs=2,default=[100,100])
    a=p.parse_args()
    if a.action=='status':
        report(a.ip)
    else:
        submit(a.ip,['dry','speed1','speed2','pos1','pos2','pos3','confirm'].index(a.action),a.loc,a.spd100)
