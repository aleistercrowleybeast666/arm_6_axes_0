"""BLE maintenance client. No SWD or serial dependency."""
import asyncio,hashlib,hmac,struct,sys,os,time
from pathlib import Path
from bleak import BleakClient,BleakScanner
from identity import credentials,UID,ROOT

def uuid(n):
    return '70ec0a0%d-9a74-49be-a7d3-88280a165e82'%n
async def read(c,k=1):
    return bytes(await c.read_gatt_char(uuid(k),use_cached=False))
async def status(c):
    tag,phase,flags,err,v,model,pos=struct.unpack('<4sBBHIII',await read(c))
    if tag!=b'LQR8':raise RuntimeError('Wrong device')
    return dict(phase=phase,error=err,position=pos,version=v,slot=('B' if flags&2 else 'A') if v else '-',
                model=hex(model),live=bool(flags&1),fk_ok=bool(flags&4),locked=bool(flags&8),ram_fixture=bool(flags&16))
async def write(c,b):
    await c.write_gatt_char(uuid(3),b,response=True)
async def wait(c,check,seconds=4):
    end=time.monotonic()+seconds
    while True:
        st=await status(c)
        if check(st):return st
        if time.monotonic()>end:raise RuntimeError(st)
        await asyncio.sleep(.08)
async def send(c,image,mode,negative=''):
    key=credentials()[1]
    digest=hashlib.sha256(image).digest()
    def mac(b):return hmac.new(key,b,hashlib.sha256).digest()
    header=mode+struct.pack('<I',len(image))+digest
    tag=mac(await read(c,2)+header)
    await write(c,header+(tag if negative!='auth' else bytes(32)))
    st=await wait(c,lambda s:s['phase'] in [1,4])
    if negative=='auth':
        assert st['error']==1 and st['phase']==4
        print('Bad authorization rejected',st)
        return
    if st['phase']!=1:raise RuntimeError(st)
    n=min(220,c.mtu_size-8)
    if n<64:raise RuntimeError('BLE MTU too small')
    if negative=='digest':
        image=image[:-1]+bytes([image[-1]^1])
    start=time.monotonic()
    for i in range(0,len(image),n):
        frag=image[i:i+n]
        await write(c,b'D'+struct.pack('<I',i)+frag)
        if i//n%20==19 or i+len(frag)==len(image):
            st=await wait(c,lambda s:s['position']==i+len(frag) or s['phase']==4,2)
            if st['phase']==4:raise RuntimeError(st)
            print('ESP RAM',st['position'],'/',len(image),flush=True)
    await write(c,b'F'+mac(await read(c,2)+b'F'+mode+digest))
    st=await wait(c,lambda s:s['phase'] in [3,4],20)
    print('Result',st,'seconds',round(time.monotonic()-start,2))
    if negative=='digest':
        assert st['phase']==4 and st['error']==7
        return
    if negative=='signature':
        assert st['phase']==4 and st['error']==103
        return
    if st['phase']!=3:raise RuntimeError(st)

async def run(action,path=None):
    d=await BleakScanner.find_device_by_name('LQ-R8-6CAC',timeout=12)
    if not d:raise RuntimeError('LQ-R8-6CAC not found')
    async with BleakClient(d,timeout=20,winrt={'use_cached_services':False}) as c:
        st=await status(c)
        print('BLE connected',c.mtu_size,st,flush=True)
        if action=='status':return
        if action=='test':
            obj=os.urandom(2048)
            for neg in ('auth','digest',''):await send(c,obj,b'T',neg)
            print('BLE transport test passed')
            return
        if action=='path':return await send(c,Path(path).read_bytes(),b'P')
        if action not in ('stage','install','negative','verify'):raise ValueError(action)
        image=Path(path).read_bytes()
        credentials()[0].public_key().verify(image[:64],image[64:])
        magic,ver,base,size,uid=struct.unpack('<8sIII12s',image[64:96])
        if magic!=b'LQR8G474' or uid!=UID or size!=len(image)-96 or size<=64 or ver>=0x80000000:raise ValueError('Wrong target')
        if action=='stage':
            await send(c,image,b'T')
            return
        if not st['live'] or not st['locked'] or not st['fk_ok'] or not st['version']:
            raise RuntimeError('Board link gate closed')
        if ver<=st['version'] or base!={'A':0x08040800,'B':0x08008800}[st['slot']]:
            raise ValueError('Stale version or wrong slot')
        if action=='verify':return await send(c,image,b'V')
        if action=='negative':
            await send(c,bytes([image[0]^1])+image[1:],b'S','signature')
            print('Signature rejection confirmed',await status(c))
            return
        print('Installing signed image version',ver,'vector',hex(base),'sha256',hashlib.sha256(image).hexdigest())
        await send(c,image,b'S')
        final=await wait(c,lambda s:s['version']==ver and s['live'] and s['fk_ok'] and s['locked'],15)
        print('Boot and heartbeat confirmed',final)
if __name__=='__main__':asyncio.run(run(*sys.argv[1:]))
