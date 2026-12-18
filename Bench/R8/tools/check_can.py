"""Read-only checks for one CyberGear. No motor enable or parameter writes."""
import argparse,struct,math,time
from wifi import transact

def check(ip,count,target):
    if not 1<=count<=50:raise ValueError('1..50 checks per run')
    identity=None
    rows=[]
    for i in range(count):
        status,b=transact(ip,b'C')
        if len(b)<96 or status['error'] or not status['locked'] or not status['live']:
            raise RuntimeError(status)
        ident,uid,attempts,psr,ecr,mask,mode,*vals=struct.unpack('<I8sIIIII6f',b[:56])
        loop,clock,ccipr,divider,nbtp,cccr,moder,af,idr,txbto=struct.unpack('<10I',b[56:96])
        if not ident or (ident&0xffff00ff)!=0xfe:raise RuntimeError(f'No ID, PSR={psr:#x} ECR={ecr:#x}')
        token=(status['boot'],ident>>8,uid)
        if not identity:identity=token
        if identity!=token or (target is not None and token[1]!=target):raise RuntimeError('Device changed')
        if (psr&7) not in (0,7) or psr&0xe0 or ecr&0xffff or mask!=127 or loop!=16 or not txbto:
            raise RuntimeError(f'CAN status {psr:#x} {ecr:#x} valid reads {mask:#x}')
        if not all(map(math.isfinite,vals)):raise ValueError('Invalid feedback')
        print(i+1, 'CAN ID',token[1], 'status',hex(psr),'errors',hex(ecr),'mode',mode&255,
              'V, rad, rad/s, iq, limit A, limit rad/s',*[round(v,5) for v in vals],flush=True)
        rows.append(vals)
        if i<count-1:time.sleep(.22)
    print('PASS',count,'identity replies,',7*count,'register reads, same boot and UID, 0 TX/RX errors')
    print('Min/max:',[(round(min(col),6),round(max(col),6)) for col in zip(*rows)])
if __name__=='__main__':
    ap=argparse.ArgumentParser()
    ap.add_argument('--ip',default='192.168.5.191')
    ap.add_argument('--count',type=int,default=10)
    ap.add_argument('--id',type=int)
    a=ap.parse_args()
    check(a.ip,a.count,a.id)
