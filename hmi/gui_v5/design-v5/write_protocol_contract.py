from pathlib import Path
import json,hashlib
P=Path(__file__).parent
d=json.loads((P/'layout.json').read_text(encoding='utf8'))
contract={
 'schema':'sra.gui.current-pid.v5','firmware':'single-pid-gui-20261112','layout_sha256':hashlib.sha256((P/'layout.json').read_bytes()).hexdigest(),
 'text_vp_base':0x700A,'text_row_word_stride':0x30,'status_vp_base':0x750A,'stop_action':5,
 'library_page':{'logical':[0,1],'row_select_actions':[0x50,0x51,0x52],'previous':0x41,'next':0x42,'refresh':0x40,'review_start':0x30,'delete_custom':0x61,'rows':{'6':'visible item 0','7':'visible item 1','8':'visible item 2','9':'selected builtin or custom','1':'readiness/refusal reason'},'page_number_vp':0x7514,'page_count_vp':0x7515,'order':'4 built-in entries followed by custom tracks','six_axis_execution':'requires actual backend readiness; commissioning firmware refuses motion'},
 'pid_page':{'logical':10,'physical_pages':[40,42,44,46],'actions':{'previous_field':0x72,'next_field':0x73,'decrease_gain':0x74,'increase_gain':0x75,'apply_all_gains':0x78,'clear_draft':0x79},'rows':{'0':'actual motor id/profile or not configured','1':'state/result','6':'position Kp draft','7':'position Ki draft','8':'position Kd draft','9':'velocity Kp draft','10':'velocity Ki draft','11':'velocity Kd draft','12':'dirty/applied status'}},
 'trial_page':{'logical':11,'physical_pages':[41,43,45,47],'actions':{'position_mode':0x72,'velocity_mode':0x73,'decrease_target':0x74,'increase_target':0x75,'decrease_time':0x76,'increase_time':0x77,'prepare':0x70,'confirm_clearance_reference':0x7A,'enable':0x7B,'run':0x78},'rows':{'0':'actual motor id/profile or not configured','1':'stage/result','6':'signed target in 0.1 degree or 0.1 degree per second','7':'duration','8':'configured clearance mrad low/high','9':'command current cap mA/reference flag','10':'stage/owner','11':'support load; prepare unloads or refusal','12':'fresh actual angle or no valid feedback'}},
 'status_page':{'logical':8,'physical_pages':[8,18,28,38],'actions':{},'read_only':True},
 'constraints':['Global STOP 5 on every page','All motion lifecycle stages are separate explicit actions','Configuration is staged by CLI without CAN; GUI prepare must acquire a fresh GUI owner','Do not seize CLI owner/session','Leaving trial page requests STOP; never resumes a prior run','A missing or stale feedback sample must not be shown as measured zero','No automatic motor id/profile inference','No screen firmware mixing with previous action semantics'],
 'native_source_slabs':{f'{a:02X}':{'release':0x6000+a*0x20,'press':0x6000+a*0x20+16} for a in [0x70,0x72,0x73,0x74,0x75,0x76,0x77,0x78,0x79,0x7A,0x7B]}
}
for pg in d['pages']:
 if pg['logical'] in (0,1):
  assert {c['action'] for c in pg['controls'] if c['kind']=='action'}=={5,0x40,0x41,0x42,0x50,0x51,0x52,0x30,0x61}
 if pg['logical'] in (8,10,11):
  key={8:'status_page',10:'pid_page',11:'trial_page'}[pg['logical']]
  assert {c['action'] for c in pg['controls'] if c['kind']=='action'}=={5,*contract[key]['actions'].values()}
(P/'CURRENT_PID_GUI_CONTRACT.json').write_text(json.dumps(contract,ensure_ascii=False,indent=2),encoding='utf8')
print('contract action sets agree with all 12 developer detail pages')
