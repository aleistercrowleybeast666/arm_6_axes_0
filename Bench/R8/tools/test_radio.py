"""Non-destructive BLE tests. Only the T (ESP RAM) operation is used."""
from ble import BleakClient,BleakScanner,wait,read,send,write,status
from identity import credentials
import struct,asyncio,os,hashlib,hmac,time
key=credentials()[1]
async def begin(c,raw):
    msg=b'T'+struct.pack('<I',len(raw))+hashlib.sha256(raw).digest()
    signed=msg+hmac.new(key,await read(c,2)+msg,hashlib.sha256).digest()
    await write(c,signed)
    await wait(c,lambda s:s['phase']==1)
    return signed
async def find():
    d=await BleakScanner.find_device_by_name('LQ-R8-6CAC',timeout=12)
    if not d:raise RuntimeError('No BLE device')
    return BleakClient(d,timeout=15,winrt={'use_cached_services':False})
async def test():
    block=os.urandom(256)
    async with await find() as c:
        print('Initial',await status(c))
        prev=await begin(c,block)
        await write(c,prev)
        await wait(c,lambda s:s['error']==1)
        print('Replayed upload start rejected')
        await begin(c,block)
        await write(c,b'D'+struct.pack('<I',4)+block[:128])
        await wait(c,lambda s:s['error']==3)
        print('Out of order rejected')
        await begin(c,block)
        await write(c,b'D'+bytes(4)+block[:100])
        await wait(c,lambda s:s['position']==100)
        print('Interrupt at byte 100')
    await asyncio.sleep(.8)
    async with await find() as c:
        current=await status(c)
        print('Reconnect',current)
        assert current['phase']==0 and current['position']==0
        await send(c,os.urandom(65536),b'T')
        await send(c,os.urandom(4096),b'T')
        print('PASS: wireless, RAM-only. No flash changes.')
if __name__=='__main__':asyncio.run(test())
