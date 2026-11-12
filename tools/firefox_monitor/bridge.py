"""Local read-only arm monitor. No serial open or command at startup."""
import collections, json, math, re, secrets, threading, time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
TOKEN=secrets.token_urlsafe(32)
HOST='127.0.0.1'; PORT=8766
FIELDS=('seq','t_ms','age_ms','id','profile','pos_mrad','vel_mrad_s','torque_mNm','temp_c10','state','fault')
def telemetry(line):
    if not line.startswith('ARM1 '): return None
    parts=line.split()[1:]
    if len(parts)!=len(FIELDS): return None
    d={}
    for s in parts:
        if not re.fullmatch(r'[a-zA-Z0-9_]+=-?[0-9]{1,12}',s): return None
        k,v=s.split('=')
        if k in d or k not in FIELDS: return None
        d[k]=int(v)
    if set(d)!=set(FIELDS): return None
    if not(0<=d['seq']<=0xffffffff and 0<=d['t_ms']<=0xffffffff and 0<=d['age_ms']<=0xffffffff and 1<=d['id']<=126 and d['profile'] in (0,1) and d['state'] in (0,1,2) and 0<=d['fault']<=63): return None
    if abs(d['pos_mrad'])>13000 or abs(d['vel_mrad_s'])>31000 or abs(d['torque_mNm'])>13000 or not 0<=d['temp_c10']<=2000: return None
    return d

def trial_status(line):
    m=re.fullmatch(r'VT1 session=(\d+) next_nonce=(\d+) state=(\d+) result=(\d+) reference=([01]) stop_confirmed=([01]) age_ms=(\d+) powered_ms=(\d+) fault=([01])',line)
    if not m:return None
    v=list(map(int,m.groups()))
    if any(x>0xffffffff for x in v) or v[2]>9 or v[3]>10:return None
    d=dict(zip(('session','next','state','result','reference','stopped','age_ms','powered_ms','fault'),v))
    return d

def command_valid(s):
    if s in ('motor test help','motor test status','motor test stop'):return True
    m=re.fullmatch(r'motor test prepare ([0-9]{1,3}) ([0-9]{1,3}) ([01]) ([0-9]{1,3}) (-[0-9]{1,3}) ([0-9]{1,3}) isolated',s)
    if m:
        a=list(map(int,m.groups()));return 1<=a[0]<=126 and 0<=a[1]<=127 and a[0]!=a[1] and 100<=a[3]<=500 and -175<=a[4]<0 and 0<a[5]<=175
    m=re.fullmatch(r'motor test (confirm|arm) ([0-9]{1,10}) ([0-9]{1,10})',s)
    if m:return 0<int(m[2])<=0xffffffff and 0<int(m[3])<=0xffffffff
    m=re.fullmatch(r'motor test run ([0-9]{1,10}) ([0-9]{1,10}) (-?[0-9]{1,3}) ([0-9]{1,4}) ([0-9]{1,3})',s)
    if m:
        a=list(map(int,m.groups()));return 0<a[0]<=0xffffffff and 0<a[1]<=0xffffffff and 0<abs(a[2])<=100 and 0<a[3]<=2000 and 0<a[4]<=100
    if s in ('motor help','motor status','motor cancel','motor unwatch','status','can'): return True
    m=re.fullmatch(r'motor scan ([0-9]{1,3})',s)
    if m:return int(m[1])<=127
    m=re.fullmatch(r'motor watch ([0-9]{1,3}) ([0-9]{1,3}) ([01])',s)
    return bool(m and 1<=int(m[1])<=126 and int(m[2])<=127 and int(m[1])!=int(m[2]))

class Monitor:
    def __init__(self):
        self.lock=threading.RLock();self.serial=None;self.stop=None;self.worker=None
        self.samples=collections.deque(maxlen=2000);self.logs=collections.deque(maxlen=150)
        self.error='';self.port='';self.last=0.;self.generation=0;self.identity=None;self.last_seq=None;self.trial=None;self.trial_at=0.
    def ports(self):
        import serial.tools.list_ports
        return [{'port':p.device,'label':p.description} for p in serial.tools.list_ports.comports()]
    def connect(self,port):
        import serial
        if port not in [p['port'] for p in self.ports()]:raise ValueError('Choose an enumerated COM port')
        self.disconnect()
        # Opening some UART bridges changes DTR/RTS. Keep both deasserted; firmware may still reset.
        s=serial.Serial(port=None,baudrate=115200,timeout=.1,write_timeout=.3,rtscts=False,dsrdtr=False)
        s.dtr=False;s.rts=False;s.port=port;s.open()
        ev=threading.Event()
        with self.lock:
            self.serial=s;self.stop=ev;self.port=port;self.error='';self.last=0.;self.samples.clear();self.logs.clear();self.identity=None;self.last_seq=None;self.trial=None;self.trial_at=0.;self.generation+=1
            self.worker=threading.Thread(target=self.read,args=(s,ev),daemon=True);self.worker.start()
    def disconnect(self):
        with self.lock:
            s=self.serial;ev=self.stop;worker=self.worker
            self.serial=None;self.port='';self.last=0.;self.samples.clear();self.identity=None;self.last_seq=None;self.trial=None;self.trial_at=0.;self.generation+=1
            if ev:ev.set()
        if s:
            try:s.close()
            except Exception:pass
        if worker and worker is not threading.current_thread():worker.join(.5)
    def read(self,s,ev):
        buf=bytearray();overflow=False
        try:
            while not ev.is_set():
                chunk=s.read(256)
                for b in chunk:
                    if b in (10,13):
                        if buf and not overflow:self.ingest(buf.decode('ascii',errors='replace'),s)
                        buf.clear();overflow=False
                    elif len(buf)<1024 and not overflow:buf.append(b)
                    else:buf.clear();overflow=True
        except Exception as exc:
            with self.lock:
                if self.serial is s:
                    self.error=str(exc);self.serial=None;self.port='';self.last=0.;self.samples.clear();self.identity=None;self.last_seq=None;self.trial=None;self.trial_at=0.;self.generation+=1
            try:s.close()
            except Exception:pass
    def ingest(self,line,s):
        with self.lock:
            if self.serial is not s:return
            self.logs.append(line[:1024]);vt=trial_status(line)
            if vt is not None:self.trial=vt;self.trial_at=time.monotonic()
            d=telemetry(line)
            if d is None:return
            identity=(d['id'],d['profile'])
            if identity!=self.identity:
                self.samples.clear();self.identity=identity;self.last_seq=None;self.generation+=1
            if self.last_seq is not None:
                delta=(d['seq']-self.last_seq)&0xffffffff
                if delta==0:return
                if delta>0x7fffffff:
                    self.samples.clear();self.generation+=1
            self.last_seq=d['seq'];self.last=time.monotonic();d['rx_s']=self.last;self.samples.append(d)
    def send(self,cmd):
        if not isinstance(cmd,str) or not command_valid(cmd):raise ValueError('Command not in read-only whitelist; no arbitrary raw command passthrough')
        with self.lock:
            if self.serial is None:raise ValueError('Not connected')
            if cmd.startswith('motor watch ') or cmd=='motor unwatch':
                self.samples.clear();self.last=0.;self.identity=None;self.last_seq=None;self.trial=None;self.trial_at=0.;self.generation+=1
            if cmd.startswith(('motor test confirm ','motor test arm ','motor test run ')):
                if self.trial is None or time.monotonic()-self.trial_at>.75:raise ValueError('Fresh MCU test status required')
                parts=cmd.split();expected=5 if parts[2]=='run' else 2
                if self.trial['state']!=expected or int(parts[3])!=self.trial['session'] or int(parts[4])!=self.trial['next']:raise ValueError('MCU state/session/nonce changed; query status and act again')
                self.trial_at=0. # Consume locally; no automatic retry, even if write fails.
            b=(cmd+'\r\n').encode('ascii')
            if self.serial.write(b)!=len(b):raise IOError('Short UART write; outcome uncertain')
            self.logs.append('TX '+cmd+' (sent, not acknowledged)')
    def snapshot(self):
        with self.lock:
            age=(time.monotonic()-self.last + self.samples[-1]['age_ms']/1000) if self.last and self.samples else None
            return dict(connected=self.serial is not None,port=self.port,error=self.error,age_s=age,live=self.serial is not None and age is not None and age<.5,generation=self.generation,samples=list(self.samples),logs=list(self.logs),source='REAL UART ONLY; no simulation',trial=self.trial,trial_age_s=time.monotonic()-self.trial_at if self.trial_at else None)
M=Monitor()
ACTION_LOCK=threading.Lock()
class Handler(BaseHTTPRequestHandler):
    def log_message(self,*args):pass
    def reply(self,value,status=200,ctype='application/json'):
        b=value.encode() if isinstance(value,str) else json.dumps(value,allow_nan=False).encode()
        self.send_response(status);self.send_header('Content-Type',ctype+'; charset=utf-8');self.send_header('Cache-Control','no-store');self.send_header('X-Content-Type-Options','nosniff');self.send_header('Content-Length',str(len(b)));self.end_headers();self.wfile.write(b)
    def valid(self):
        return self.headers.get('Host')==f'{HOST}:{PORT}' and self.headers.get('Origin',f'http://{HOST}:{PORT}')==f'http://{HOST}:{PORT}'
    def do_GET(self):
        if not self.valid():return self.reply({'error':'Host/Origin rejected'},403)
        if self.path=='/':return self.reply(Path(__file__).with_name('index.html').read_text(encoding='utf8').replace('__TOKEN__',TOKEN),ctype='text/html')
        if self.headers.get('X-Bridge-Token')!=TOKEN:return self.reply({'error':'Token required'},403)
        try:
            if self.path=='/snapshot':return self.reply(M.snapshot())
            if self.path=='/ports':return self.reply(M.ports())
            self.reply({'error':'Not found'},404)
        except Exception as e:self.reply({'error':str(e)},400)
    def do_POST(self):
        if not self.valid() or self.headers.get('X-Bridge-Token')!=TOKEN:return self.reply({'error':'Origin/token rejected'},403)
        try:
            n=int(self.headers.get('Content-Length','0'))
            if n<=0 or n>1024:raise ValueError('Invalid request size')
            d=json.loads(self.rfile.read(n))
            with ACTION_LOCK:
                self.action(d)
            self.reply({'ok':True})
        except Exception as e:self.reply({'error':str(e)},400)
    def action(self,d):
            if self.path=='/connect':
                if d.get('confirm') is not True:raise ValueError('Explicit connection confirmation required')
                M.connect(d['port'])
            elif self.path=='/disconnect':M.disconnect()
            elif self.path=='/command':M.send(d['command'])
            else:raise ValueError('Unknown endpoint')
if __name__=='__main__':
    print(f'Open http://{HOST}:{PORT}/ in Firefox. No port opened. Ctrl+C closes bridge, NOT motor emergency stop.')
    server=ThreadingHTTPServer((HOST,PORT),Handler)
    try:server.serve_forever()
    except KeyboardInterrupt:pass
    finally:M.disconnect();server.server_close()
