"""Wireless STM32G474 R8 input sweep. Only for the test image built with --pins."""
import argparse,struct,json,time
from wifi import transact
from identity import ROOT

MASKS=[0x87f3,0xfeff,0xffff,4]
NUMBERS=[k for k in range(64) if MASKS[k//16] & 1<<(k%16)]
def pin(k):return 'P'+'ABCD'[k//16]+str(k%16)
def pins(mask):return [pin(k) for k in NUMBERS if mask&(1<<k)]

def read_set(ip,ver):
    start,_=transact(ip)
    if not start['live'] or start['version']!=ver or not start['locked'] or start['state']!=0:raise RuntimeError(start)
    first=None
    for _ in range(5):
        st,b=transact(ip,b'C')
        if st['boot']!=start['boot'] or st['error'] or len(b)!=256:raise RuntimeError((st,len(b)))
        tag,seq,page,pattern=struct.unpack_from('<4I',b)
        if tag!=0x394e4950 or page>1:raise ValueError('Wrong image')
        if page==0:
            first=(seq,pattern,b[16:])
        elif first and first[:2]==(seq,pattern):
            raw=first[2]+b[16:]
            break
    else:raise RuntimeError('No matched response pages')
    x=struct.unpack_from('<47Q42HI',raw)
    if x[-1] or not pattern or pattern==0xffff:raise RuntimeError('GPIO config readback error')
    down_err,up_err,coded,lo,hi=x[42:47]
    report={'boot':st['boot'],'version':ver,'seq':seq,'pattern':format(pattern,'016b'),
            'down_error':pins(down_err),'up_error':pins(up_err),'coded_error':pins(coded),'raw':raw.hex(),
            'passive':{pin(k):('varies' if hi&lo&(1<<k) else 'high' if hi&(1<<k) else 'low') for k in (11,12,24)}}
    report['own']={pin(k):format(x[47+i],'016b') for i,k in enumerate(NUMBERS)}
    report['not_self']={name:v for name,v in report['own'].items() if v!=report['pattern']}
    report['coupled']={pin(k):pins(x[i]) for i,k in enumerate(NUMBERS) if x[i]}
    report['reciprocal']=[[a,b] for a,others in report['coupled'].items() for b in others
                          if a<b and a in report['coupled'].get(b,[])]
    return report

if __name__=='__main__':
    ap=argparse.ArgumentParser()
    ap.add_argument('--ip',default='192.168.5.191')
    ap.add_argument('--version',type=int,default=9)
    ap.add_argument('--runs',type=int,default=3)
    a=ap.parse_args()
    dest=ROOT/'build/logs'/time.strftime('pins-%Y%m%d-%H%M%S')
    dest.mkdir(parents=True)
    print(dest,flush=True)
    for i in range(a.runs):
        report=read_set(a.ip,a.version)
        (dest/('run-%02d.json'%(i+1))).write_text(json.dumps(report,indent=2))
        print({k:v for k,v in report.items() if k not in ('raw','own')},flush=True)
