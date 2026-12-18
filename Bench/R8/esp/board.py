"""STM32G474 motion wire v2. Maintenance and track transfer only."""
from machine import UART
from time import ticks_ms,ticks_diff,sleep_ms
from struct import pack,unpack
from binascii import crc32
import gc
def u32(blob,pos=0):
    return unpack('<I',blob[pos:pos+4])[0]

class Board:
    def __init__(self):
        self.port=UART(1,115200,tx=17,rx=18,timeout=0,timeout_char=1,rxbuf=1024,txbuf=512)
        self.seq=0
        self.offline()

    def offline(self):
        self.session=self.flags=self.version=self.model=self.state=self.count=self.size=0

    def receive(self,n,ms):
        raw=b''
        start=ticks_ms()
        while len(raw)<n and ticks_diff(ticks_ms(),start)<ms:
            raw+=self.port.read(n-len(raw)) or b''
            if len(raw)<n:sleep_ms(1)
        if len(raw)!=n:raise OSError('UART timeout')
        return raw

    def request(self,cmd,data=b'',ms=250):
        self.port.read()
        self.seq=(self.seq%0x7ffffffe)+1
        boot=0 if cmd==1 else self.session
        frame=pack('<2sBBHII',b'\xa6C',2,cmd,len(data),boot,self.seq)+data
        if self.port.write(frame+pack('<I',crc32(frame)))!=len(frame)+4:raise OSError('tx')
        h=self.receive(14,ms)
        tag,v,op,n,reply,seq=unpack('<2sBBHII',h)
        if (tag!=b'\xa6C' or v!=2 or op!=(cmd|128) or n<20 or n>276 or seq!=self.seq
            or not reply or (boot and reply!=boot)):raise OSError('session')
        d=self.receive(n+4,180)
        if crc32(h+d[:-4])!=u32(d,n):raise OSError('crc')
        self.session=reply
        result,self.state,flags,motion,self.count,self.size,self.model,owner=unpack('<BBBBIIII',d[:20])
        if flags&3:raise OSError('unlocked')
        return result,d[20:n]

    def poll(self):
        try:
            if self.request(1,bytes(4),80)[0]:raise ValueError()
            err,info=self.request(0x30)
            if err or len(info)!=16:raise ValueError()
            self.version,base,fk,self.limit=unpack('<IIII',info)
            if base not in (0x08040800,0x08008800):raise ValueError()
            self.flags=9|(2 if base==0x08040800 else 0)|(4 if fk else 0)
        except Exception:self.offline()

    def push(self,op,image):
        if self.request(op,pack('<I',len(image)))[0]:return 14
        for i in range(0,len(image),256):
            if self.request(op+1,pack('<I',i)+image[i:i+256])[0]:return 15
            if i%4096==0:gc.collect()
        return 0

    def install(self,image,verify):
        self.poll()
        if (self.flags&13)!=13 or not self.version:return 11
        if u32(image,72)<=self.version:return 12
        if u32(image,76)!=(0x08008800 if self.flags&2 else 0x08040800):return 13
        if len(image)>self.limit:return 2
        err=self.push(0x31,image)
        if err:return err
        result,ack=self.request(0x33 if verify else 0x34,b'',7000)
        if result or len(ack)!=1:return 16
        if ack[0]:return 100+ack[0]
        if not verify:self.offline()
        return 0

    def path(self,image):
        self.poll()
        if self.flags&13!=13:return 11
        if len(image)<64 or len(image)>24616 or image[:4]!=b'A6TR':return 8
        err=self.push(2,image)
        if err:return err
        res,_=self.request(4,b'',2500)
        if res:return 40+res
        if self.state!=2 or self.size!=len(image) or self.count!=u32(image,16):return 60
        for i in range(0,len(image),256):
            part=image[i:i+256]
            err,r=self.request(0x35,pack('<II',i,len(part)))
            if err or r!=part:return 61
        return 0

    def readpath(self):
        if self.state!=2 or self.size>24616:raise ValueError()
        buf=bytearray(self.size)
        for i in range(0,len(buf),256):
            n=min(256,len(buf)-i)
            err,r=self.request(0x35,pack('<II',i,n))
            if err or len(r)!=n:raise ValueError()
            buf[i:i+n]=r
        return buf
