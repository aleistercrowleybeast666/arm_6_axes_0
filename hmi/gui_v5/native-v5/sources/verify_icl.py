from pathlib import Path
import struct,json,hashlib
p=Path(__file__).resolve().parents[1];b=(p/'DWIN_SET/Out/Root.icl').read_bytes();layout=json.loads((p.parent/'design-v5/layout.json').read_text(encoding='utf8'));rows=[];N=len(layout['pages']);assert b[:6]==b'DGUS_3'
for spec in sorted(layout['pages'],key=lambda x:x['page']):
 n=spec['page'];off=struct.unpack('>I',b[16+4*n:20+4*n])[0];assert struct.unpack('>HH',b[off:off+4])==(800,480);assert b[off+10:off+13]==b'\xff\xd8\xff';nextoff=struct.unpack('>I',b[20+4*n:24+4*n])[0] if n<N-1 else len(b);assert off+10<nextoff<=len(b);f=p.parent/'design-v5'/spec['bmp'];assert f.read_bytes()==(p/'DWIN_SET'/f.name).read_bytes();rows.append(dict(page=n,logical=spec['logical'],variant=spec['variant'],offset=off,bytes=nextoff-off,source=f.name,source_sha256=hashlib.sha256(f.read_bytes()).hexdigest()))
assert sum(b[i:i+3]==b'\xff\xd8\xff' for i in range(len(b)-2))==N
r=dict(result='PASS_CONTAINER_STRUCTURE',official_generator='DGUS bundled ICLGenerator',cpu='T5L1',quality=100,chroma='4:4:4',pages=rows,sha256=hashlib.sha256(b).hexdigest(),bytes=len(b),physical_tested=False,limitation='Vendor compressed image payload is not independently decoded; source equality, dimensions and page indexes verified.')
(p/'ICL_VALIDATION.json').write_text(json.dumps(r,indent=2),encoding='utf8');print('ICL VALIDATION PASS',N,len(b))
