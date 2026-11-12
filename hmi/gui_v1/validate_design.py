"""Validate artwork, touch regions, current firmware contracts and no-device preview."""
from pathlib import Path
from PIL import Image
import argparse
import csv
import hashlib
import json
import re
import subprocess

ROOT=Path(__file__).resolve().parent
def main():
    parser=argparse.ArgumentParser();parser.add_argument('--repo',type=Path,required=True);args=parser.parse_args()
    design=json.loads((ROOT/'design.json').read_text(encoding='utf-8'))
    keys={p['key'] for p in design['pages']};assert len(keys)==9
    assert not design['is_flashable'] and design['connection']=='none'
    counts={}
    for folder,pattern in [('previews','*.png'),('resources/backgrounds','*.bmp'),('resources/backgrounds','*.jpg')]:
        paths=list((ROOT/folder).glob(pattern));assert len(paths)==9
        for path in paths:
            with Image.open(path) as im: assert im.size==(800,480) and im.mode=='RGB',path
            if path.suffix=='.bmp':
                data=path.read_bytes();assert int.from_bytes(data[28:30],'little')==24
                assert int.from_bytes(data[30:34],'little')==0
        counts[pattern]=len(paths)
    for page in design['pages']:
        buttons=[e for e in page['elements'] if e['kind']=='button']
        assert sum(e['action']=='soft-stop' and e['event']==5 for e in buttons)==1
        for b in buttons:
            assert b['w']>=44 and b['h']>=44
            assert b['x']>=0 and b['y']>=0 and b['x']+b['w']<=800 and b['y']+b['h']<=480
            if b['action']=='nav':assert b['target'] in keys
            if b['disabled']:assert b['action'] is None and b['event'] is None
        for i,a in enumerate(buttons):
            for b in buttons[i+1:]:
                overlap_x=min(a['x']+a['w'],b['x']+b['w'])-max(a['x'],b['x'])
                overlap_y=min(a['y']+a['h'],b['y']+b['h'])-max(a['y'],b['y'])
                assert overlap_x<=0 or overlap_y<=0,(page['key'],a['text'],b['text'])
        if page['key'].endswith('confirm'):
            assert len([b for b in buttons if b['default'] and b['text']=='返回 / 取消'])==1
    html=(ROOT/'preview.html').read_text(encoding='utf-8')
    assert "connect-src 'none'" in html
    for banned in ('fetch(', 'XMLHttpRequest', 'WebSocket', 'navigator.serial', 'navigator.usb', 'navigator.bluetooth'):
        assert banned not in html,banned
    assert '<!--SCREENS-->' not in html
    scripts=re.findall(r'<script>(.*?)</script>',html,re.S);assert len(scripts)==1
    (ROOT/'qa').mkdir(exist_ok=True)
    (ROOT/'qa/extracted-preview.js').write_text(scripts[0],encoding='utf-8')
    subprocess.run(['node','--check',str(ROOT/'qa/extracted-preview.js')],check=True)
    with (ROOT/'vp_map.csv').open(encoding='utf-8-sig',newline='') as fp: vp=list(csv.DictReader(fp))
    assert len(vp)==21
    assert {row['vp'] for row in vp}=={'0x5000',*[f'0x{0x5100+i:04X}' for i in range(16)],'0x5200','0x5220','0x5240','0x5260'}
    with (ROOT/'event_map.csv').open(encoding='utf-8-sig',newline='') as fp: events=list(csv.DictReader(fp))
    assert [int(r['key_code']) for r in events]==list(range(7))
    header=(args.repo/'UI/hmi_dgus.h').read_text(encoding='utf-8')
    for event in events:assert event['symbol'] in header
    audit=json.loads((ROOT/'source_audit.json').read_text(encoding='utf-8'))
    changed=[name for name,sha in audit['tracked_sha256'].items() if hashlib.sha256((args.repo/name).read_bytes()).hexdigest()!=sha]
    assert not changed,changed
    current_head=subprocess.check_output(['git','-C',str(args.repo),'rev-parse','HEAD']).decode().strip()
    assert current_head==audit['head']==design['source_commit']
    assert not list(ROOT.glob('**/DWprj.hmi')) and not list(ROOT.glob('**/DWIN_SET'))
    report={'checks':'PASS','pages':9,'native_resolution':[800,480],'artwork':counts,'touch_targets':len(design['buttons']),
            'minimum_touch_pixels':[44,44],'overlapping_touch_targets':0,'existing_vp_entries':len(vp),'event_codes':len(events),
            'javascript_syntax':'PASS','tracked_source_hashes_unchanged':len(audit['tracked_sha256']),
            'source_commit':current_head,'browser_visual_qa':'NOT_RUN_FILE_URL_POLICY_DENIED',
            'browser_action_outcome':'denied_before_navigation; no alternate route attempted',
            'hardware_tested':False,'flashable_project':False}
    (ROOT/'qa/report.json').write_text(json.dumps(report,indent=2),encoding='utf-8')
    print(json.dumps(report,indent=2))

if __name__=='__main__':main()
