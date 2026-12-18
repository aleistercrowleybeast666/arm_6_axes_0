"""Read the two CyberGear nodes. Never issue an enable or write on discovery."""
import struct,json
from wifi import transact

def inventory(ip='192.168.5.191'):
    st,b=transact(ip,b'C')
    if st['error'] or not st['live'] or not st['locked'] or len(b) not in (128,256) or b[:4]!=b'PAIR':
        raise RuntimeError(('Unexpected diagnostic image',st,len(b)))
    count,ecr,psr=struct.unpack_from('<III',b,4)
    motors=[]
    for i in range(min(count,2)):
        mid,uid,mask,mode,*vals=struct.unpack_from('<I8sII9f',b,16+56*i)
        fields='mode V pos_rad speed_rad_s iq_A limit_A limit_rad_s loc_kp spd_kp spd_ki'.split()
        motors.append(dict(id=mid,uid=uid.hex(),valid=hex(mask),
            **{k:v if mask&(1<<j) else None for j,(k,v) in enumerate(zip(fields,[mode&255]+vals))}))
    return dict(version=st['version'],boot=st['boot'],slot=st['slot'],count=count,ecr=ecr,psr=hex(psr),motors=motors),b[128:]

if __name__=='__main__':
    result,_=inventory()
    print(json.dumps(result,indent=2))
