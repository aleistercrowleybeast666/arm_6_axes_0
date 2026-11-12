import json, pathlib, math
src=pathlib.Path(r'D:\3D_model\Arm\actual_20261112_SRA_ver1\step_20261112')
out=pathlib.Path(__file__).resolve().parent
a=json.loads((src/'candidate_axes.json').read_text(encoding='utf-8'))['axes']
e=json.loads((src/'cross_motor_endpoint_checks.json').read_text(encoding='utf-8'))
ranges={1:(None,None),2:(-90.75,63.5),3:(-2.75,None),4:(-130.25,17.25),5:(None,None),6:(None,None)}
records=[]
for x in a:
 j=x['candidate_joint'];lo,hi=ranges[j]
 records.append({'candidate_axis':'C'+str(j),'hardware_joint_index':None,'motor_id':None,'motor_sign':None,'motor_per_joint':None,'current_boot_reference_motor_rad':None,'reference_confirmed':False,'axis_point_step_mm':x['point_mm'],'axis_right_hand_direction':x['axis_unoriented'],'structural_candidate_relative_deg':{'lower':lo,'upper':hi},'structural_candidate_relative_rad':{'lower':None if lo is None else math.radians(lo),'upper':None if hi is None else math.radians(hi)},'motor_envelope_checked_points_deg':[v['relative_deg'] for v in e['points'] if v['axis']==j and v['overlap_or_error'] is None],'hardware_applicable':False,'complete_interval_verified':False})
data={'schema':'SRA.SingleAxisGeometricReference.v1','purpose':'commissioning reference only, NOT firmware-ready calibrated limits','source_step_sha256':e['source_step_sha256'],'reference':'STEP export pose; physically reproducible per user; not encoder zero','conditions':['all other joints remain at STEP reference pose','C labels must be mapped to actual joint and CAN ID','read and confirm motor reference after each power-on; no assumed persistent type6 zero','direction and transmission ratio must be physically confirmed','check excluded copper posts, cables, load deformation and environment','endpoint checks are not continuous-path or Cartesian-product safety proof'],'excluded':e['excluded'],'firmware_formula':'q_joint = sign*(m_motor - m0_current_boot)/motor_per_joint; q_rel_degrees*pi/180 for candidate joint limits','margin':'5 degrees engineering reserve from sampled structural collision, not verified uncertainty bound','axes':records,'source_evidence':str(src)}
# Keep discrete motor-envelope evidence separate from structural bounds.
path_file=src/'cross_motor_discrete_path.json'
if path_file.exists():
 path_evidence=json.loads(path_file.read_text(encoding='utf-8'))
 if path_evidence.get('status')!='completed_discrete_only':
  raise RuntimeError('Motor-envelope path evidence is still running/incomplete; do not publish as complete')
 if path_evidence.get('hardware_applicable') is not False or path_evidence.get('continuous_sweep_proven') is not False:
  raise ValueError('Geometric evidence must remain uncommissioned and discrete-only')
 data['motor_envelope_discrete_path']=path_evidence
 data['hardware_applicable']=False
 data['complete_interval_verified']=False
 data['conditions'].append('discrete motor-envelope clear samples do not certify intervals between samples or a multi-axis safe box')
 for record in records:
  j=int(record['candidate_axis'][1:])
  checked=[v for v in path_evidence['points'] if v['axis']==j]
  record['motor_envelope_discrete_path']={
   'checked_points_deg':sorted({v['relative_deg'] for v in checked}),
   'clear_points_deg':sorted({v['relative_deg'] for v in checked if v['overlap_or_error'] is None}),
   'collision_or_error_points':[v for v in checked if v['overlap_or_error'] is not None],
   'directions':[v for v in path_evidence['directions'] if v['axis']==j],
   'other_axes_must_remain_at_step_reference':True,
   'hardware_applicable':False,'complete_interval_verified':False}
(out/'SRA_single_axis_candidates.json').write_text(json.dumps(data,ensure_ascii=False,indent=2),encoding='utf-8')
print(out/'SRA_single_axis_candidates.json')
