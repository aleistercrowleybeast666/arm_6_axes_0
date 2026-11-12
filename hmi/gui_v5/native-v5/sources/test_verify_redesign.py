"""Negative mutations in memory only; original sources never changed."""
from pathlib import Path
import copy,json
import verify_redesign as v
p=Path(__file__).resolve().parents[1];m=json.loads((p/'NATIVE_MANIFEST.json').read_text());l=json.loads((p.parent/'design-v5/layout.json').read_text(encoding='utf8'));base=v.read_source(p);v.check_source(p,m,l);results=[]
def run(name,fn):
 a=copy.deepcopy(base);mm=copy.deepcopy(m);ll=copy.deepcopy(l);fn(a,mm,ll);original=v.read_source;v.read_source=lambda _:a
 try:v.check_source(p,mm,ll)
 except AssertionError as ex:results.append({'mutation':name,'rejected':True,'reason':str(ex)})
 else:raise AssertionError('Accepted mutation '+name)
 finally:v.read_source=original
run('local nav secretly writes action',lambda a,m,l:next(r for r in a[0] if r['cls']=='Key_DO_Ret' and r['fields']['Pic_Next']>=0)['fields'].update(VP1T=0x5600,LEN1=24,TP_ON=1))
run('wrong color on light theme',lambda a,m,l:next(r for r in a[10] if r['cls']=='TextShow')['fields'].update(Color=0))
run('cross-language logical mapping',lambda a,m,l:m['pages'][20].update(logical=1))
run('auto navigating secure action',lambda a,m,l:next(r for r in a[0] if r['cls']=='Key_DO_Ret' and r['fields'].get('VP1T')==0x5600)['fields'].update(Pic_Next=8))
run('new-page variant mapping',lambda a,m,l:m['pages'][42].update(variant=0))
run('new-page logical mapping',lambda a,m,l:m['pages'][41].update(logical=10))
run('missing new-page helper',lambda a,m,l:a[47].pop(next(i for i,r in enumerate(a[47]) if r['cls']=='Key_DO_Ret' and r['fields'].get('Keying'))))
(p/'NEGATIVE_VALIDATION.json').write_text(json.dumps({'result':'PASS','mutations':results},indent=2),encoding='utf8');print(json.dumps(results))