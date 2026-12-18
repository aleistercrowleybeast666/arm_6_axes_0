"""Read-only SWD cross-check. Briefly halts and resumes. Does not reset or program the target."""
from pathlib import Path
import hashlib,struct,subprocess,sys,os
from identity import credentials,ROOT,UID
os.chdir(ROOT)
package=Path(sys.argv[1]).read_bytes()
credentials()[0].public_key().verify(package[:64],package[64:])
magic,v,base,n,uid=struct.unpack('<8sIII12s',package[64:96])
if magic!=b'LQR8G474' or uid!=UID or n!=len(package)-96 or base not in (0x08008800,0x08040800):raise ValueError()
target=Path('build')/f'flash-v{v}.dump'
cmd=f'init; halt; echo [read_memory 0xe000ed08 32 1]; catch {{dump_image {target.as_posix()} {hex(base-96)} {len(package)}}}; resume; shutdown'
if target.exists():target.unlink()
r=subprocess.run(['openocd','-f','stm/g4.cfg','-c',cmd],capture_output=True,text=True)
if r.returncode or not target.exists():raise RuntimeError(r.stdout+r.stderr)
if hex(base) not in (r.stdout+r.stderr).split():raise ValueError('Wrong running slot: '+r.stdout+r.stderr)
raw=target.read_bytes()
if raw!=package:raise ValueError('Flash mismatch')
print('SWD readback matches every byte. VTOR',hex(base),'version',v,'bytes',len(raw),'SHA256',hashlib.sha256(raw).hexdigest())
