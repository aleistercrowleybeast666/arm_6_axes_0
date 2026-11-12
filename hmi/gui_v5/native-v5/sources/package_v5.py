from pathlib import Path
import json,hashlib,shutil,zipfile,datetime
r=Path(__file__).resolve().parents[2];n=r/'native-v5';o=r/'dist';d=o/'DWIN_SET'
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
# Bind the screen release to the checked main-workspace firmware export.
repo=r.parents[1]; fw=repo/'release/current'; contract=r/'design-v5/CURRENT_PID_GUI_CONTRACT.json'
c=json.loads(contract.read_text(encoding='utf8'))
assert hashlib.sha256((r/'design-v5/layout.json').read_bytes()).hexdigest()==c['layout_sha256']
manifest=json.loads((fw/'MANIFEST.json').read_text(encoding='utf8'))
for item in manifest['files']:
 assert hashlib.sha256((fw/item['path']).read_bytes()).hexdigest()==item['sha256'],item['path']
shutil.copy2(contract,o/'CURRENT_PID_GUI_CONTRACT.json')
compat=dict(result='PASS_OFFLINE_PAIRED_RELEASE',firmware_source_commit=manifest['source_commit'],firmware_manifest_sha256=hashlib.sha256((fw/'MANIFEST.json').read_bytes()).hexdigest(),screen_contract_sha256=hashlib.sha256(contract.read_bytes()).hexdigest(),layout_sha256=c['layout_sha256'],shared_service='PidCli / CurrentPidTrial; CyberGear mode 3',screen_files=files,firmware_host_tests=manifest['host_tests'],firmware_arm_builds=manifest['arm_builds'],physical_tested=False,limitations=['No screen or MCU flashing performed','No motor movement verified','ICL vendor compressed image payload not independently decoded'])
(o/'COMPATIBILITY_VALIDATION.json').write_text(json.dumps(compat,indent=2),encoding='utf8')
z=o/'GUI_overlay_v5.zip'
with zipfile.ZipFile(z,'w',zipfile.ZIP_DEFLATED) as a:
 for p in o.rglob('*'):
  if p.is_file() and p != z:a.write(p,str(p.relative_to(o)))
with zipfile.ZipFile(z) as a:
 assert a.testzip() is None
 for f in files:assert hashlib.sha256(a.read(f['file'])).hexdigest()==f['sha256']
print(z,z.stat().st_size,hashlib.sha256(z.read_bytes()).hexdigest())

