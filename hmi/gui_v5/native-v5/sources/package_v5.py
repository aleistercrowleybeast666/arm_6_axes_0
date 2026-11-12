from pathlib import Path
import json,hashlib,shutil,zipfile,datetime
r=Path(__file__).resolve().parents[2];n=r/'native-v5';o=r/'GUI_overlay_v5';d=o/'DWIN_SET'
for f in ['SOURCE_VALIDATION.json','COMPILED_VALIDATION.json','NEGATIVE_VALIDATION.json','ICL_VALIDATION.json']:assert (n/f).exists(),f
assert json.loads((n/'COMPILED_VALIDATION.json').read_text())['result']=='PASS'
d.mkdir(parents=True,exist_ok=True)
for f in ['13TouchFile.bin','14ShowFile.bin','22_Config.bin','23_Unicode16.bin']:shutil.copy2(n/'DWIN_SET'/f,d/f)
shutil.copy2(n/'DWIN_SET/Out/Root.icl',d/'32.ICL')
for f in ['SOURCE_VALIDATION.json','COMPILED_VALIDATION.json','NEGATIVE_VALIDATION.json','ICL_VALIDATION.json']:shutil.copy2(n/f,o/f)
shutil.copytree(r/'design-v5/previews',o/'previews',dirs_exist_ok=True)
files=[dict(file='DWIN_SET/'+p.name,bytes=p.stat().st_size,sha256=hashlib.sha256(p.read_bytes()).hexdigest()) for p in sorted(d.iterdir())]
sources=[dict(file=str(p.relative_to(r)),sha256=hashlib.sha256(p.read_bytes()).hexdigest()) for p in sorted((n/'TFT').glob('*'))]
(o/'MANIFEST_SHA256.json').write_text(json.dumps(dict(version=5,pages=48,generated_utc=datetime.datetime.now(datetime.timezone.utc).isoformat(),physical_tested=False,files=files,sources=sources),indent=2),encoding='utf8')
assert (o/'README.txt').exists(),'write correct README first'
z=r/'GUI_overlay_v5.zip'
with zipfile.ZipFile(z,'w',zipfile.ZIP_DEFLATED) as a:
 for p in o.rglob('*'):
  if p.is_file():a.write(p,str(p.relative_to(o)))
with zipfile.ZipFile(z) as a:
 assert a.testzip() is None
 for f in files:assert hashlib.sha256(a.read(f['file'])).hexdigest()==f['sha256']
print(z,z.stat().st_size,hashlib.sha256(z.read_bytes()).hexdigest())

