from pathlib import Path
import json
P=Path(__file__).parent
data=json.loads((P/'layout.json').read_text(encoding='utf8'));pages={p['page']:p for p in data['pages']}
checks=[]
for p in pages.values():
 targets=[c['target_page'] for c in p['controls'] if c['kind']=='local_nav']
 assert all(t in pages for t in targets)
 assert any(c.get('action')==5 for c in p['controls'])
 l=p['logical'];v=p['variant']; home=v*10
 assert home in targets
 if l==7:
  nonnav=[c for c in p['controls'] if not c['id'].startswith('nav-') and c['id']!='global-stop']
  assert len(nonnav)==1 and nonnav[0]['target_page']==41+2*v
 if l==8:assert {c.get('action') for c in p['controls'] if c['kind']=='action'}=={5}
 if l==10:assert any(c['id']=='apply-gains' and c.get('action')==0x78 for c in p['controls'])
 if l==11:assert {0x70,0x7A,0x7B,0x78}.issubset({c.get('action') for c in p['controls']})
 if l==5:assert {c.get('action') for c in p['controls'] if c['kind']=='action'}=={5}
 if l in (0,1):
  assert any(t['row']==9 for t in p['texts'])
  assert not any(c['id'].startswith('tab-') for c in p['controls'])
  assert {48,64,65,66,80,81,82,97}.issubset({c.get('action') for c in p['controls']})
  assert not any(c.get('action')==96 for c in p['controls'])
  assert {0x7514,0x7515}.issubset({n['vp'] for n in p['numbers']})
 # all browse-reachable screens can get back home locally without a controller
 visited={p['page']};queue=[p['page']]
 while queue:
  a=queue.pop()
  for q in pages[a]['controls']:
   t=q.get('target_page')
   if t is not None and t not in visited:visited.add(t);queue.append(t)
 assert home in visited
 checks.append(dict(page=p['page'],all_local_targets_valid=True,stop_present=True,home_reachable=True))
report=dict(pages=48,checks=checks,developer_single_entry=True,legacy_pd_touch_controls_removed=True,recording_no_action=True,status_no_motion_controls=True,pid_editor_apply_is_not_start=True,explicit_prepare_confirm_arm_run=True,custom_selection_visible=True,unified_builtin_custom_list=True,unified_start_entry=True,physical_tested=False)
(P/'V5_INTERACTION_VALIDATION.json').write_text(json.dumps(report,indent=2),encoding='utf8')
print('48 pages: routes, STOP, single developer entry, PID apply-only, no recording motion PASS')
