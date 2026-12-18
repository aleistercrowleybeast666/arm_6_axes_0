"""R8 maintenance over pinned TLS. No serial port or SWD."""
import argparse,hashlib,hmac,struct,time,ssl,socket,json
from pathlib import Path
from identity import credentials,UID,STORE

def exact(s,n):
    data=bytearray()
    while len(data)<n:
        fragment=s.recv(n-len(data))
        if not fragment:raise EOFError('ESP closed connection')
        data.extend(fragment)
    return bytes(data)

def transact(ip,mode=b'?',data=b''):
    if len(data)>36864:raise ValueError('too large')
    pin=json.loads((STORE.parent/'factory-6CAC'/'pairing.json').read_text())['tlsSha256']
    ctx=ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
    ctx.check_hostname=False
    ctx.verify_mode=ssl.CERT_NONE # exact device leaf pin checked before sending any command
    with socket.create_connection((ip,8443),5) as sock,ctx.wrap_socket(sock) as s:
        s.settimeout(25)
        if not hmac.compare_digest(hashlib.sha256(s.getpeercert(binary_form=True)).hexdigest(),pin.lower()):
            raise ValueError('Device TLS fingerprint mismatch')
        hello=exact(s,20)
        if hello[:4]!=b'LQR8':raise ValueError('bad hello')
        header=mode+struct.pack('<I',len(data))+hashlib.sha256(data).digest()
        s.sendall(header+hmac.digest(credentials()[1],b'LAN'+hello[4:]+header,'sha256'))
        for i in range(0,len(data),2048):s.sendall(data[i:i+2048])
        tag,error,flags,state,_,version,boot,model,count,size,n=struct.unpack('<4sBBBBIIIIII',exact(s,32))
        if tag!=b'LQR8' or n>24616:raise ValueError('bad reply')
        result=dict(error=error,version=version,slot=('B' if flags&2 else 'A') if version else '-',
                    boot=hex(boot),model=hex(model),live=bool(flags&1),fk_ok=bool(flags&4),locked=bool(flags&8),
                    state=state,count=count,size=size)
        return result,exact(s,n)

def run(ip,action,path):
    st,_=transact(ip)
    print('TLS pinned',ip,st,flush=True)
    if action=='status':return
    data=b'' if action in ('read','probe') else Path(path).read_bytes()
    if action!='stage' and not (st['live'] and st['locked'] and st['fk_ok']):
        raise RuntimeError('STM link gate closed')
    if action in ('install','verify','negative','stage'):
        credentials()[0].public_key().verify(data[:64],data[64:])
        magic,ver,base,size,uid=struct.unpack('<8sIII12s',data[64:96])
        if magic!=b'LQR8G474' or uid!=UID or size!=len(data)-96 or size<=64 or ver>=0x80000000:raise ValueError('Incorrect target')
        if action!='stage' and (ver<=st['version'] or base!={'A':0x08040800,'B':0x08008800}[st['slot']]):
            raise ValueError('Stale version or wrong slot')
        if action=='negative':data=bytes([data[0]^1])+data[1:]
        print(action,ver,hex(base),len(data),hashlib.sha256(data).hexdigest(),flush=True)
    if action=='bad-path':data=data[:-1]+bytes([data[-1]^1])
    mode={'stage':b'T','verify':b'V','negative':b'V','install':b'S','path':b'P','bad-path':b'P','read':b'R','probe':b'C'}[action]
    t=time.monotonic()
    res,out=transact(ip,mode,data)
    print(action,res,'elapsed',round(time.monotonic()-t,2),flush=True)
    expected={'negative':103,'bad-path':43}.get(action,0)
    if res['error']!=expected:raise RuntimeError('Expected error '+str(expected))
    if action=='install':
        for _ in range(12):
            time.sleep(1)
            try:st2,_=transact(ip)
            except (OSError,EOFError):continue
            if st2['version']==ver and st2['boot']!=st['boot'] and st2['fk_ok'] and st2['locked'] and st2['live']:
                print('Confirmed restart',st2)
                return
        raise RuntimeError('not confirmed, check status before retry')
    if action=='path':
        if res['state']!=2 or res['size']!=len(data):raise ValueError('Not READY')
        print('STM READY, UART readback matched')
    if action=='read':
        if not out or len(out)!=res['size']:raise ValueError('Bad size')
        Path(path).write_bytes(out)
        print('readback SHA256',hashlib.sha256(out).hexdigest())
    if action=='probe':
        ident,uid,tries,psr,ecr=struct.unpack('<I8sIII',out[:24])
        print('CAN attempts',tries,'PSR',hex(psr),'ECR',hex(ecr),'TEC',ecr&255,'REC',(ecr>>8)&127)
        codes=['OK','stuff','form','missing ACK','bit1','bit0','CRC','unchanged']
        print('Last CAN event',codes[psr&7])
        if len(out)>=96:
            echoes,pclk,ccipr,div,nbtp,cccr,moder,af,idr,txbto=struct.unpack('<10I',out[56:96])
            bit_time=1+1+((nbtp>>8)&255)+1+(nbtp&127)
            clock=pclk if (ccipr>>24)&3==2 and div==0 else 0
            baud=clock//(1+((nbtp>>16)&511))//bit_time
            print('loopback',echoes,'/ 16, PCLK1',pclk,'bitrate',baud,'NBTP',hex(nbtp),'CCCR',hex(cccr),
                  'PA11,12 mode',hex((moder>>22)&15),'AF',hex((af>>12)&255),'pins',bin((idr>>11)&3),'TXBTO',hex(txbto))
        if len(out)>=120:
            ll,lh,hl,hh,tx,rx=struct.unpack('<6I',out[96:120])
            print('PA12 TX transitions',tx,'PA11 RX transitions',rx,'simultaneous TX/RX 00,01,10,11',ll,lh,hl,hh)
        if not ident or (ident&0xffff00ff)!=0xfe:raise SystemExit('No valid CyberGear identity reply')
        print('CyberGear CAN ID',ident>>8,'UID',uid.hex())
        if len(out)>=56:
            mask,mode,*vals=struct.unpack('<II6f',out[24:56])
            fields=['run_mode','bus_V','position_rad','speed_rad_s','iq_A','limit_A','limit_rad_s']
            print({k:round(v,5) if mask&(1<<i) else None for i,(k,v) in enumerate(zip(fields,[mode&255]+vals))})
if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('action',choices=['status','verify','negative','stage','install','path','bad-path','read','probe'])
    p.add_argument('path',nargs='?')
    p.add_argument('--ip',default='192.168.5.191')
    a=p.parse_args()
    run(a.ip,a.action,a.path)
