import json
from pathlib import Path
p=Path(__file__).resolve().parent
d=json.loads((p/'SRA_single_axis_candidates.json').read_text(encoding='utf8'))
b=json.loads((p/'structural_baseline.json').read_text(encoding='utf8'))
assert d['hardware_applicable'] is False and d['complete_interval_verified'] is False
for a,old in zip(d['axes'],b['axes']):
 assert a['structural_candidate_relative_deg']==old['structural_candidate_relative_deg']
 assert a['structural_candidate_relative_rad']==old['structural_candidate_relative_rad']
 assert a['hardware_applicable'] is False and a['complete_interval_verified'] is False
 assert a['hardware_joint_index'] is None and a['motor_id'] is None and a['reference_confirmed'] is False
 assert not a['motor_envelope_discrete_path']['collision_or_error_points']
assert [len(a['motor_envelope_discrete_path']['checked_points_deg']) for a in d['axes']]==[0,18,7,24,0,0]
x=d['motor_envelope_discrete_path']
assert x['status']=='completed_discrete_only'
assert len(x['points'])==51
assert len({(v['axis'],v['relative_deg']) for v in x['points']})==49
assert all(v['overlap_or_error'] is None for v in x['points'])
assert x['continuous_sweep_proven'] is False and x['cartesian_product_is_safe_box'] is False
print('PASS: 51 records / 49 distinct angle points; unchanged structural bounds; hardware disabled')
