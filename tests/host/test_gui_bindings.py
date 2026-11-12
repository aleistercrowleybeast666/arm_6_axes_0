"""Guard actual resource bindings; accepts an old resource root for a negative control."""
from pathlib import Path
import csv,json,sys
P=Path(sys.argv[1]) if len(sys.argv)>1 else Path(__file__).resolve().parents[2]/'hmi/gui_v2'
design=json.loads((P/'design.json').read_text(encoding='utf-8'))
assert design['main_pages']==2 and not design['is_flashable']
rows=list(csv.DictReader((P/'widget_bindings.csv').open(encoding='utf-8-sig')))
for view in ('running','result'):
    for source,vp in [('chosen-name','0x5300'),('message','0x5320')]:
        assert any(r['view']==view and r['source']==source and r['vp']==vp for r in rows),(view,source,'missing actual MCU binding')
for r in rows:
    if r['source']=='progress':assert r.get('visible_when')=='operation==OP_EXECUTING or operation==OP_WAIT_FORCE'
print('Resource binding PASS: two pages, current operation target and outcome visible in running/result; progress limited to motion; non-flashable')
