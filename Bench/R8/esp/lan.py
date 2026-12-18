"""Pinned TLS plus host authentication. One command per connection."""
import network,ssl,socket,os,gc
from struct import pack,unpack
from time import ticks_ms,ticks_diff

def exact(s,n):
    b=bytearray(n)
    v=memoryview(b)
    start=ticks_ms()
    i=0
    while i<n:
        count=s.readinto(v[i:min(n,i+2048)])
        if not count or ticks_diff(ticks_ms(),start)>7000:raise OSError('short')
        i+=count
    return b

class LAN:
    def __init__(self):
        w=network.WLAN(network.STA_IF)
        w.active(True)
        if not w.isconnected():w.connect('ITS',open('sta.dat','rb').read().decode())
        self.w=w
        self.ctx=ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        self.ctx.load_cert_chain('cert.der','key.der')
        self.sock=socket.socket()
        self.sock.setsockopt(socket.SOL_SOCKET,socket.SO_REUSEADDR,1)
        self.sock.bind(('0.0.0.0',8443))
        self.sock.listen(1)
        self.sock.setblocking(False)

    def poll(self,bridge):
        if not self.w.isconnected():return
        try:s,addr=self.sock.accept()
        except OSError:return
        try:
            gc.collect()
            s.settimeout(4)
            s=self.ctx.wrap_socket(s,server_side=True)
            self.serve(s,bridge)
        except Exception as e:print('LAN',type(e).__name__,str(e)[:60])
        finally:
            s.close()
            gc.collect()

    def serve(self,s,bridge):
        from r8 import mac,sha,equal,u32
        nonce=os.urandom(16)
        s.write(b'LQR8'+nonce)
        h=bytes(exact(s,69))
        mode=h[:1]
        n=u32(h,1)
        if not equal(mac(bridge.key,b'LAN'+nonce+h[:37]),h[37:]):return
        if mode not in (b'?',b'R',b'T',b'V',b'S',b'P',b'C') or n>36864:return
        gc.collect()
        payload=exact(s,n)
        if not equal(sha(payload),h[5:37]):return
        b=bridge.board
        b.poll()
        result=0
        out=b''
        if mode==b'R':
            if b.flags&13==13 and b.state==2:out=b.readpath()
            else:result=60
        elif mode==b'C':
            if b.flags&13==13 and not n:
                result,out=b.request(0x36,b'',5000)
            else:result=11
        elif mode!=b'?':
            result=bridge.apply(mode,payload)
        s.write(pack('<4sBBBBIIIIII',b'LQR8',result,b.flags,b.state,0,b.version,b.session,b.model,b.count,b.size,len(out)))
        if out:
            for i in range(0,len(out),1024):s.write(out[i:i+1024])
