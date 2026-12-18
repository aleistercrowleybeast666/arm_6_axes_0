"""UART0 raw REPL on the bench DAPLink. Short replies avoid COM5 burst loss."""
import time,serial,contextlib,hashlib
from identity import ROOT,credentials
@contextlib.contextmanager
def raw():
    with serial.Serial('COM5',115200,timeout=9,write_timeout=2) as s:
        s.write(b'\r\x03\x03')
        time.sleep(.25)
        s.reset_input_buffer()
        s.write(b'\r\x01')
        if not s.read_until(b'exit\r\n>').endswith(b'exit\r\n>'):raise RuntimeError('No ESP raw REPL')
        def call(code):
            b=code.encode()
            for k in range(0,len(b),100):
                s.write(b[k:k+100])
                if k+100<len(b): time.sleep(.014)
            s.write(b'\x04')
            if s.read(2)!=b'OK': raise IOError('ESP ACK')
            msg=s.read_until(b'\x04')
            err=s.read_until(b'\x04')
            if s.read(1)!=b'>' or err!=b'\x04':raise IOError('ESP command failed')
            return msg[:-1].decode().strip()
        if call('import machine;print(machine.unique_id().hex())')!='8053e06b6cac':raise IOError('Wrong ESP')
        yield s,call
def files():
    from identity import STORE
    from cryptography import x509
    from cryptography.hazmat.primitives import serialization as enc
    f=STORE.parent/'factory-6CAC'
    key=enc.load_pem_private_key((f/'device-key.pem').read_bytes(),None)
    cert=x509.load_pem_x509_certificate((f/'device.pem').read_bytes())
    return [('auth.dat',credentials()[1]),('cert.der',cert.public_bytes(enc.Encoding.DER)),
             ('key.der',key.private_bytes(enc.Encoding.DER,enc.PrivateFormat.TraditionalOpenSSL,enc.NoEncryption()))]+[
             (name,(ROOT/'esp'/name).read_bytes()) for name in ['board.py','lan.py','r8.py','main.py']]
def deploy():
    with raw() as (s,call):
        call('import os,hashlib,sys')
        for name,blob in files():
            call("f=open('new.tmp','wb')")
            for k in range(0,len(blob),420):call('f.write('+repr(blob[k:k+420])+')')
            call("f.close();os.sync();h=hashlib.sha256(open('new.tmp','rb').read()).digest().hex()")
            if call('print(h[:32])')+call('print(h[32:])')!=hashlib.sha256(blob).hexdigest():raise IOError('Verify '+name)
            call("os.rename('new.tmp','"+name+"');os.sync()")
            print('Verified',name,len(blob))
        s.write(b'\r\x02')
        time.sleep(.1)
        s.write(b'import machine;machine.reset()\r\n')
        time.sleep(3.5)
        print(s.read_all().decode('ascii','replace')[-420:])
if __name__=='__main__':deploy()
