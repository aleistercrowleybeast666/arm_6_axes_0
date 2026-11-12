"""Negative checks: C-only drift and absent source must not produce a contract PASS."""
from pathlib import Path
import shutil,subprocess,sys,tempfile,json
R=Path(__file__).resolve().parents[2]
files=['hmi/gui_v2/event_map.csv','hmi/gui_v2/touch_map.csv','hmi/gui_v2/vp_map.csv','hmi/gui_v2/page_map.json',
       'hmi/gui_v2/validate_contract.py','hmi/gui_v2/screen_bridge_model.py','UI/hmi_gui.h','UI/hmi_dgus.h']
with tempfile.TemporaryDirectory(prefix='dgus-contract-negative-') as folder:
    target=Path(folder)
    for name in files:
        p=target/name;p.parent.mkdir(parents=True,exist_ok=True);shutil.copyfile(R/name,p)
    def run():return subprocess.run([sys.executable,'-B',str(target/'hmi/gui_v2/validate_contract.py')],capture_output=True,text=True)
    assert run().returncode==0
    header=target/'UI/hmi_dgus.h';original=header.read_text(encoding='utf-8')
    changes=[('event','HMI_GUI_START_YES,','HMI_GUI_START_YES = 0x0131,'),
             ('vp','#define HMI_VP_GUI_EVENT 0x5020U','#define HMI_VP_GUI_EVENT 0x5022U')]
    results=[]
    for name,a,b in changes:
        assert a in original;header.write_text(original.replace(a,b),encoding='utf-8')
        result=run();assert result.returncode!=0 and '"event_ids_match": true' not in result.stdout,name
        results.append({'mutation':name,'rejected':True});header.write_text(original,encoding='utf-8')
    header.unlink();assert run().returncode!=0
    results.append({'mutation':'missing C header','rejected':True})
print(json.dumps({'negative_contract_checks':results},indent=2))
