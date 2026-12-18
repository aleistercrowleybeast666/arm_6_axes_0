"""ID 5 current bench. A signed, volatile, single-use command. No automatic retry."""
import argparse,struct,time,math,json
from wifi import transact
from identity import credentials,UID

EXPECTED=bytes.fromhex('9962313130333103')
def sense(ip,check=False):
    st,b=transact(ip,b'C')
    if not st['live'] or st['error'] or not st['locked'] or not st['fk_ok'] or len(b)!=232:
        raise RuntimeError(('No pulse telemetry',st,len(b)))
    ident,serial,tries,psr,ecr,mask,mode,v,pos,speed,iq,_,_=struct.unpack_from('<I8sIIIII6f',b)
    labels='stamp spent code active_ms disabled samples feedback timer p0 pos peak_rad_s peak_A min_V max_V temp_C post_speed post_A post_pos'.split()
    values=struct.unpack_from('<8I20f',b,120)
    rep=dict(zip(labels,values))
    rep['trace_rad']=values[18:]
    rep['feedback']=hex(rep['feedback'])
    print(json.dumps(dict(boot=st['boot'],version=st['version'],id=ident>>8,mode=mode&255,
                         voltage=v,position=pos,speed=speed,current=iq,can_errors=ecr,record=rep)),flush=True)
    if check:
        if (ident!=0x05fe or serial!=EXPECTED or st['state']!=0 or ecr&0xffff or psr&0xe0 or
            mask!=127 or mode&255 or not 20<v<25.5 or not abs(iq)<.12 or not abs(speed)<.25 or
            not math.isfinite(pos) or rep['spent'] or not rep['stamp']):
            raise RuntimeError('Preflight interlock closed')
    return st,rep

def issue(ip,fire):
    st,rep=sense(ip,True)
    if fire and (not rep['disabled'] or rep['code'] or not 1999<=rep['timer']<=2001):
        raise RuntimeError('Require dry timer test and stop acknowledgement')
    base={'A':0x08040800,'B':0x08008800}[st['slot']]
    payload=struct.pack('<8s8s6I24x',b'IQONLY01',EXPECTED,int(st['boot'],16),rep['stamp'],
                        3250 if fire else 0,2000 if fire else 0,st['version'],5)
    descriptor=struct.pack('<8sIII12s',b'LQR8G474',st['version']|0x80000000,base,64,UID)
    message=descriptor+payload
    command=credentials()[0].sign(message)+message
    print('One signed +3.25 A pulse, 2 s maximum' if fire else 'Dry stop and timer only',flush=True)
    # The only submission. On a lost response, inspect the report, never resend.
    try:
        r,_=transact(ip,b'S',command)
        print('ack',r['error'],flush=True)
    except (OSError,EOFError) as ex:
        print('Lost reply',repr(ex),flush=True)
    time.sleep(.45)
    st2,res=sense(ip)
    if st2['boot']!=st['boot'] or res['spent']!=int(fire) or res['code'] or not res['disabled']:
        raise RuntimeError('Inspect status. No automatic retry')
    if fire:
        if not res['timer'] or not 1999<=res['active_ms']<=2001:raise RuntimeError('Timer mismatch')
        print('Driven travel rad',res['pos']-res['p0'],'post travel rad',res['post_pos']-res['p0'])
    elif not 1999<=res['timer']<=2001:raise RuntimeError('Timer test failed')
if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('--ip',default='192.168.5.191')
    p.add_argument('action',choices=['status','dry','once-id5-positive-3250mA'])
    a=p.parse_args()
    if a.action=='status':sense(a.ip)
    else:issue(a.ip,a.action=='once-id5-positive-3250mA')
