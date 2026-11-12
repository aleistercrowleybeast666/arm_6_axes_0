from pathlib import Path
from PIL import Image
import json,re,subprocess

R=Path(__file__).resolve().parent
d=json.loads((R/'design.json').read_text(encoding='utf-8'))
assert d['main_pages']==2 and not d['is_flashable'] and d['firmware_gui_adapter_implemented']
assert [v['key'] for v in d['views'] if v['is_main']]==['operations','files']
active=0
for v in d['views']:
    controls=[e for e in v['elements'] if e['kind']=='button']
    assert sum(e['event']==5 for e in controls)==1
    if v['key'].endswith('confirm'):assert any(e['default'] and e['text']=='返回' for e in controls)
    enabled=[e for e in controls if not e['disabled']]
    active+=len(enabled)
    for b in controls:assert b['w']>=44 and b['h']>=44 and b['x']>=0 and b['y']>=0 and b['x']+b['w']<=800 and b['y']+b['h']<=480
    for i,a in enumerate(enabled):
        for b in enabled[i+1:]:assert min(a['x']+a['w'],b['x']+b['w'])<=max(a['x'],b['x']) or min(a['y']+a['h'],b['y']+b['h'])<=max(a['y'],b['y'])
    for e in v['elements']:
        if e['kind']=='text':assert not any(x in e['text'] for x in ('手动点动','参数写入','故障复位'))
for pattern in ('*.bmp','*.jpg'):
    paths=list((R/'resources/backgrounds').glob(pattern));assert len(paths)==8
    for p in paths:
        with Image.open(p) as im:assert im.size==(800,480) and im.mode=='RGB'
        if p.suffix=='.bmp':assert int.from_bytes(p.read_bytes()[28:30],'little')==24
text=(R/'preview.html').read_text(encoding='utf-8')
assert "connect-src 'none'" in text
assert all(x not in text for x in ('fetch(', 'WebSocket', 'navigator.serial', 'XMLHttpRequest'))
script=re.search(r'<script>(.*?)</script>',text,re.S)[1]
(R/'qa').mkdir(exist_ok=True);(R/'qa/preview-script.js').write_text(script,encoding='utf-8')
subprocess.run(['node','--check',str(R/'qa/preview-script.js')],check=True)
report={'main_pages':2,'state_templates':6,'native_size':[800,480],'touch_target_minimum':[44,44],'active_control_instances':active,'active_overlap':0,'script_syntax':'PASS','network_or_device_apis':False,'browser_qa':'not run; prior file protocol denial respected','flashable':False}
(R/'qa/report.json').write_text(json.dumps(report,indent=2),encoding='utf-8');print(json.dumps(report,indent=2))
