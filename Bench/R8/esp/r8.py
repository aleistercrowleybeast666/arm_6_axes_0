"""R8 BLE service. Each transfer uses an authenticated, single-use nonce.
The STM32 independently verifies signed images. There is no generic serial passthrough.
"""
import bluetooth, os, time, struct, binascii, hashlib, gc
from machine import UART, Pin
from time import ticks_ms, ticks_diff, sleep_ms
from struct import pack, unpack
from binascii import crc32

def sha(x):
    return hashlib.sha256(x).digest()

def mac(key,msg):
    k=key+bytes(64-len(key))
    return sha(bytes(i^92 for i in k)+sha(bytes(i^54 for i in k)+msg))

def equal(a,b):
    if len(a)!=len(b):
        return False
    d=0
    for i in range(len(a)):
        d|=a[i]^b[i]
    return d==0

def uuid(n):
    return bluetooth.UUID('70ec0a0%d-9a74-49be-a7d3-88280a165e82'%n)

def u32(blob,pos=0):
    return unpack('<I',blob[pos:pos+4])[0]

from board import Board

class Bridge:
    def __init__(self):
        self.key=open('auth.dat','rb').read()
        if len(self.key)!=32:raise ValueError('provisioning')
        self.board=Board()
        self.ble=bluetooth.BLE()
        self.ble.active(True)
        self.ble.config(gap_name='LQ-R8-6CAC',mtu=247)
        service=(uuid(0),((uuid(1),bluetooth.FLAG_READ),(uuid(2),bluetooth.FLAG_READ),
                          (uuid(3),bluetooth.FLAG_WRITE)))
        ((self.status,self.challenge,self.data),)=self.ble.gatts_register_services((service,))
        self.ble.gatts_set_buffer(self.data,512)
        self.link=None
        self.lan_busy=False
        self.reconnect=False
        self.work=False
        self.new_session()
        self.ble.irq(self.irq)
        self.advertise()

    def advertise(self):
        self.ble.gap_advertise(100000,b'\x02\x01\x06\x0b\x09LQ-R8-6CAC',
                               resp_data=b'\x11\x07'+bytes(uuid(0)))

    def publish(self):
        b=self.board
        self.ble.gatts_write(self.status,pack('<4sBBHIII',b'LQR8',self.phase,b.flags,
                                             self.err,b.version,b.model,self.pos))

    def rotate(self):
        self.nonce=os.urandom(16)
        self.ble.gatts_write(self.challenge,self.nonce)

    def new_session(self):
        self.buf=None
        self.mode=None
        self.phase=self.err=self.pos=0
        self.rotate()
        self.publish()

    def fail(self,code):
        self.buf=None
        self.phase=4
        self.err=code
        self.rotate()
        self.publish()

    def irq(self,event,data):
        if event==1:
            self.link=data[0]
            self.new_session()
        elif event==2:
            self.link=None
            self.reconnect=True
        elif event==3 and data[0]==self.link and data[1]==self.data:
            packet=self.ble.gatts_read(self.data)
            if not self.work and not self.lan_busy:
                try:self.process(packet)
                except Exception:self.fail(99)

    def process(self,p):
        op=p[:1]
        if op in (b'S',b'T',b'V',b'P') and len(p)==69:
            # S signs an install intent; T is RAM-only transport verification.
            if not equal(mac(self.key,self.nonce+p[:37]),p[37:]):
                self.fail(1)
                return
            self.rotate()
            size=u32(p,1)
            if not 64<=size<=65536:
                self.fail(2)
                return
            self.mode=op
            self.expected=p[5:37]
            self.buf=bytearray(size)
            self.phase=1
            self.err=self.pos=0
        elif op==b'D' and self.phase==1 and len(p)>5:
            end=self.pos+len(p)-5
            if u32(p,1)!=self.pos or end>len(self.buf):
                self.fail(3)
                return
            self.buf[self.pos:end]=p[5:]
            self.pos=end
        elif op==b'F' and len(p)==33 and self.phase==1 and self.pos==len(self.buf):
            if not equal(mac(self.key,self.nonce+b'F'+self.mode+self.expected),p[1:]):
                self.fail(5)
                return
            self.phase=2
            self.work=True
        else:
            self.fail(6)
            return
        self.last=ticks_ms()
        self.publish()

    def commit(self):
        image=self.buf
        if sha(image)!=self.expected:return 7
        return self.apply(self.mode,image)

    def apply(self,mode,image):
        if mode==b'T':return 0
        if mode==b'P':return self.board.path(image)
        if mode not in (b'S',b'V') or len(image)<160:return 8
        if (image[64:72]!=b'LQR8G474' or u32(image,80)!=len(image)-96
            or image[84:96]!=b'\x06\x00\x16\x00\x17\x51\x35\x35\x32\x32\x35\x39'):return 8
        return self.board.install(image,mode==b'V')

    def loop(self):
        try:
            from lan import LAN
            lan=LAN()
        except Exception as e:
            print('WiFi init error',type(e).__name__,str(e)[:60])
            lan=None
        poll=ticks_ms()-500
        while True:
            if self.work:
                try:code=self.commit()
                except Exception:code=98
                self.buf=None
                self.rotate()
                self.err=code
                self.phase=4 if code else 3
                self.work=False
                self.publish()
                gc.collect()
            if self.reconnect:
                self.reconnect=False
                self.new_session()
                gc.collect()
                self.advertise()
            now=ticks_ms()
            if self.phase==1 and ticks_diff(now,self.last)>30000:self.fail(9)
            if ticks_diff(now,poll)>225:
                poll=now
                self.board.poll()
                self.publish()
            if lan and self.link is None and not self.work:
                self.lan_busy=True
                try:lan.poll(self)
                finally:self.lan_busy=False
            sleep_ms(5)

def run():
    print('LQ-R8-6CAC BLE + LAN maintenance v2')
    Bridge().loop()
