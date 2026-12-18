"""Local Windows user bound credentials. Private signing seed stays on PC."""
import os,ctypes as ct
from pathlib import Path
from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey
ROOT=Path(__file__).resolve().parents[1]
STORE=Path(os.environ['LOCALAPPDATA'])/'Linqiao'/'R8'/'8053e06b6cac.dpapi'
UID=bytes.fromhex('060016001751353532323539')
class Blob(ct.Structure):
    _fields_=[('cb',ct.c_uint32),('ptr',ct.c_void_p)]
def dpapi(raw,encrypt):
    fn=ct.windll.crypt32.CryptProtectData if encrypt else ct.windll.crypt32.CryptUnprotectData
    data=ct.create_string_buffer(raw)
    src=Blob(len(raw),ct.addressof(data))
    out=Blob()
    if not fn(ct.byref(src),None,None,None,None,1,ct.byref(out)):raise ct.WinError()
    try:return ct.string_at(out.ptr,out.cb)
    finally:ct.windll.kernel32.LocalFree(ct.c_void_p(out.ptr))
def credentials(create=False):
    if create and not STORE.exists():
        STORE.parent.mkdir(parents=True,exist_ok=True)
        with STORE.open('xb') as f:f.write(dpapi(os.urandom(64),True))
    secret=dpapi(STORE.read_bytes(),False)
    if len(secret)!=64:raise ValueError('Wrong credential size')
    return Ed25519PrivateKey.from_private_bytes(secret[:32]),secret[32:]
if __name__=='__main__':
    print('Provisioned',STORE,credentials(True)[0].public_key().public_bytes_raw().hex())
