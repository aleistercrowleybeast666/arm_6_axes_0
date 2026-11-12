import unittest,time
import bridge
LINE="ARM1 seq=1 t_ms=200 age_ms=5 id=1 profile=0 pos_mrad=100 vel_mrad_s=0 torque_mNm=10 temp_c10=250 state=0 fault=0"
class Tests(unittest.TestCase):
 def test_parse(self):
  self.assertEqual(bridge.telemetry(LINE)['pos_mrad'],100)
  for s in [LINE+' seq=1',LINE.replace('100','nan'),LINE.replace('id=1','id=0'),LINE.replace('state=0','state=3'),LINE.replace('profile=0','profile=4'),LINE.replace('age_ms=5','age_ms=-1'),LINE.replace('fault=0','fault=64')]:self.assertIsNone(bridge.telemetry(s))
 def test_commands(self):
  for s in ['motor watch 1 127 0','motor watch 126 0 1','motor scan 127','motor status','motor cancel']:self.assertTrue(bridge.command_valid(s))
  for s in ['motor arm','motor stop','motor scan 128','motor watch 1 1 0','motor watch 1 127 nan','motor status\nARM','motor scan -1']:self.assertFalse(bridge.command_valid(s))
 def test_no_startup_io(self):
  m=bridge.Monitor();self.assertFalse(m.snapshot()['connected']);self.assertFalse(m.snapshot()['live'])
  with self.assertRaises(ValueError):m.send('motor status')
 def test_real_only_stale_duplicate_reset(self):
  m=bridge.Monitor();s=object();m.serial=s;m.ingest(LINE,s);self.assertTrue(m.snapshot()['live']);t=m.last
  m.ingest(LINE,s);self.assertEqual(t,m.last);self.assertEqual(len(m.samples),1)
  m.last-=1;self.assertFalse(m.snapshot()['live'])
  m.ingest(LINE.replace('seq=1','seq=2').replace('age_ms=5','age_ms=1000'),s);self.assertFalse(m.snapshot()['live'])
  m.ingest(LINE.replace('id=1','id=2'),s);self.assertEqual(len(m.samples),1)
  m.serial=None;m.ingest(LINE,s);self.assertEqual(len(m.samples),1)
 def test_bounded(self):
  m=bridge.Monitor();s=object();m.serial=s
  for i in range(2200):m.ingest(LINE.replace('seq=1','seq='+str(i)),s)
  self.assertEqual(len(m.samples),2000);self.assertEqual(len(m.logs),150)
class MotionTests(unittest.TestCase):
 def test_whitelist(self):
  for c in ['motor test prepare 3 127 0 200 -100 100 isolated','motor test confirm 1 2','motor test arm 1 3','motor test run 1 4 -50 1000 50','motor test stop']:self.assertTrue(bridge.command_valid(c))
  for c in ['motor test prepare 3 127 0 501 -100 100 isolated','motor test prepare 3 127 0 200 -176 100 isolated','motor test prepare 3 127 0 200 -100 100','motor test run 1 4 101 1000 50','motor test run 1 4 50 2001 50','motor test run 1 4 50 1000 101','motor test run 0 4 50 1000 50']:self.assertFalse(bridge.command_valid(c))
 def test_status_and_no_retry(self):
  class Fake:
   def __init__(self):self.writes=[]
   def write(self,b):self.writes.append(b);return len(b)
  m=bridge.Monitor();s=Fake();m.serial=s
  line='VT1 session=11 next_nonce=4 state=5 result=0 reference=1 stop_confirmed=0 age_ms=2 powered_ms=100 fault=0'
  m.ingest(line,s);self.assertEqual(m.snapshot()['trial']['next'],4)
  m.send('motor test run 11 4 50 500 50');self.assertEqual(len(s.writes),1)
  with self.assertRaises(ValueError):m.send('motor test run 11 4 50 500 50')
  m.send('motor test stop');self.assertEqual(len(s.writes),2)
  m.ingest(line,s);m.trial_at-=2
  with self.assertRaises(ValueError):m.send('motor test run 11 4 50 500 50')
class HTTPTests(unittest.TestCase):
 def test_local_auth_and_page(self):
  import urllib.request,urllib.error,threading
  server=bridge.ThreadingHTTPServer(('127.0.0.1',0),bridge.Handler)
  bridge.PORT=server.server_port
  thread=threading.Thread(target=server.serve_forever,daemon=True);thread.start()
  url='http://127.0.0.1:'+str(bridge.PORT)
  try:
   self.assertIn('机械臂',urllib.request.urlopen(url).read().decode())
   try:urllib.request.urlopen(url+'/snapshot')
   except urllib.error.HTTPError as e:self.assertEqual(e.code,403);e.close()
   else:self.fail('missing token accepted')
   r=urllib.request.Request(url+'/snapshot',headers={'X-Bridge-Token':bridge.TOKEN})
   self.assertIn(b'REAL UART',urllib.request.urlopen(r).read())
   r=urllib.request.Request(url+'/snapshot',headers={'X-Bridge-Token':bridge.TOKEN,'Origin':'https://bad.example'})
   try:urllib.request.urlopen(r)
   except urllib.error.HTTPError as e:self.assertIn(e.code,(400,403));e.close()
   else:self.fail('forbidden request accepted')
   r=urllib.request.Request(url+'/command',data=b'{"command":"motor arm"}',headers={'X-Bridge-Token':bridge.TOKEN})
   try:urllib.request.urlopen(r)
   except urllib.error.HTTPError as e:self.assertIn(e.code,(400,403));e.close()
   else:self.fail('forbidden request accepted')
  finally:server.shutdown();server.server_close();thread.join()
if __name__=='__main__':unittest.main()
