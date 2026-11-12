"""Offline screen-side reference model. Emits bytes only; no serial/device/network access.

This is NOT T5L OS code or a burnable DGUS project. It specifies the required
physical-edge/cache behavior to port and verify in the actual screen editor.
"""
import argparse

VP=0x5020
def crc16(data):
    value=0xffff
    for byte in data:
        value ^= byte
        for _ in range(8):value=(value>>1)^(0xa001 if value&1 else 0)
    return value
def upload(token,action,crc=True):
    assert 0<=token<=65535 and 0<=action<=65535
    body=bytes([0x83,VP>>8,VP&255,2])+token.to_bytes(2,'big')+action.to_bytes(2,'big')
    if crc:body+=crc16(body).to_bytes(2,'little')
    return b'\x5a\xa5'+bytes([len(body)])+body

class ScreenBridge:
    def __init__(self,crc=True):
        self.crc=crc;self.reset()
    def reset(self):
        self.token=None;self.down=False;self.lift_pending=False
        self.armed=False;self.awaiting=None;self.connected=False
    def hello(self):
        self.reset();return upload(0,0x7e,self.crc)
    def heartbeat(self):return upload(0,0x7f,self.crc)
    def commit(self,token):
        assert token!=0
        if token!=self.token:
            # Same live session, still physically up after a previously observed lift.
            # Reassert that known state for the new token; never synthesize a press.
            if self.connected and self.armed and not self.down:self.lift_pending=True
            self.armed=False
        self.token=token;self.connected=True
        if self.awaiting is not None and token!=self.awaiting:self.awaiting=None
        return self._release()
    def press(self,action,enabled=True):
        was_down=self.down
        self.down=True
        if action==5:return upload(0,5,self.crc)
        if was_down:return None
        if not self.connected or not self.armed or not enabled or self.awaiting is not None:return None
        self.armed=False;self.awaiting=self.token
        return upload(self.token,action,self.crc)
    def release(self):
        if self.down:self.lift_pending=True
        self.down=False
        return self._release()
    def _release(self):
        if self.connected and self.lift_pending and not self.down and self.awaiting is None:
            self.lift_pending=False;self.armed=True
            return upload(self.token,0,self.crc)
        return None

def self_test():
    for crc in (False,True):
        b=ScreenBridge(crc);assert b.hello()==upload(0,0x7e,crc)
        assert b.commit(100) is None and b.press(0x30) is None
        assert b.release()==upload(100,0,crc)
        assert b.press(0x30)==upload(100,0x30,crc)
        assert b.release() is None                 # Fast lift before MCU publishes next context.
        assert b.commit(100) is None
        assert b.commit(101)==upload(101,0,crc)     # Only the cached REAL lift may arm next press.
        assert b.press(0x31)==upload(101,0x31,crc)
        for token in range(102,112):
            assert b.commit(token) is None
            assert b.press(0x31) is None            # Held repeat cannot start twice.
        assert b.release()==upload(111,0,crc)
        assert b.press(0x31,enabled=False) is None
        assert b.press(0x31,enabled=True) is None   # Sliding from a disabled area is not a fresh press.
        b.heartbeat();assert b.release()==upload(111,0,crc)
        assert b.armed and not b.down
        assert b.commit(112)==upload(112,0,crc)
        assert b.press(0x11)==upload(112,0x11,crc) # Asynchronous update preserves the next real click.
        assert b.commit(113) is None            # Held across an update still cannot rearm.
        assert b.press(0x11) is None
        b.release()
        b.hello();assert b.commit(200) is None
        assert b.press(0x31) is None               # Reset must clear cached release and pending intent.
        assert b.press(5)==upload(0,5,crc)
        frame=upload(0x1234,0x31,crc)
        assert len(frame)==(13 if crc else 11)
        if crc:assert int.from_bytes(frame[-2:],'little')==crc16(frame[3:-2])
    return {'crc_and_no_crc':True,'fast_tap_real_lift_cache':True,'held_repeat_blocked':True,
            'reconnect_clears_intent':True,'stop_independent':True,'native_t5l_implementation':False}

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--self-test',action='store_true')
    parser.add_argument('--token',type=lambda x:int(x,0),default=0x1234)
    parser.add_argument('--action',type=lambda x:int(x,0),default=0)
    parser.add_argument('--no-crc',action='store_true')
    args=parser.parse_args()
    if args.self_test:
        import json
        print(json.dumps(self_test(),indent=2))
    else:print(upload(args.token,args.action,not args.no_crc).hex(' ').upper())
