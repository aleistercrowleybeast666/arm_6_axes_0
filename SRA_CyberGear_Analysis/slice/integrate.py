"""Read only the object-extrusion moves from sliced G-code, integrate moments and compare headers."""
from estimate import root, jobs, Path, np, json, math, csv, re, hashlib
from collections import defaultdict
from math import hypot,atan2,pi,sin,cos
main_density=1.20  # Bambu PC, TDS v2.0, p2
features={'Outer wall','Inner wall','Gap infill','Floating vertical shell','Sparse infill','Bridge','Internal solid infill','Top surface','Bottom surface','Overhang wall','Internal bridge','Thin wall'}
skip={'Custom','Brim','Skirt','Support','Support interface','Prime tower','Skirt/Brim'}
word=re.compile(r'([XYIJEPZ])([-+.\d]+)')
def parse(d,dim,rot,offset):
    e_by_feature=defaultdict(float)
    header={}; config={}
    role='Custom'; x=y=None
    in_model=False
    # integrate E-weighted raw moments on each complete toolpath segment
    el=mx=my=mz=mxx=myy=mzz=mxy=mxz=myz=0.
    lo=[1e9,1e9]; hi=[-1e9,-1e9]
    largest_arc_error=0.
    with (d/'plate_1.gcode').open('r',encoding='utf8',errors='replace') as g:
        for l in g:
            if l.startswith('; HEADER_BLOCK_END'):break
            if ' : ' in l:
                k,v=l[2:].strip().split(' : ',1);header[k]=v
        for l in g:
            if l.startswith('; CONFIG_BLOCK_END'):break
            if ' = ' in l:
                k,v=l[2:].rstrip('\r\n').split(' = ',1);config[k]=v.strip('"')
        required={'filament_density':'1.04','filament_diameter':'1.75','use_relative_e_distances':'1','printer_model':'Bambu Lab H2S','print_settings_id':'0.20mm Standard @BBL H2S','nozzle_volume_type':'Standard','nozzle_diameter':'0.4','filament_settings_id':'Bambu PC @BBL H2S','enable_support':'0','wall_loops':'2','top_shell_layers':'5','bottom_shell_layers':'3','sparse_infill_density':'15%','sparse_infill_pattern':'grid','layer_height':'0.2','filament_flow_ratio':'0.94','filament_shrink':'100%'}
        for k,v in required.items():assert config.get(k)==v,(k,config.get(k),v)
        for l in g:
            if l.startswith('; CHANGE_LAYER'):
                in_model=True; continue
            if not in_model:continue
            if l.startswith('; FEATURE: '):
                role=l[11:].strip()
                assert role in features or role in skip,role
                if role=='Custom':break
            elif l.startswith('; Z_HEIGHT: '):ztop=float(l[12:])
            elif l.startswith('; LAYER_HEIGHT: '):h=float(l[16:])
            elif l.startswith(('G1 ','G2 ','G3 ')):
                values={k:float(v) for k,v in word.findall(l.split(';',1)[0])}
                x0,y0=x,y
                x=values.get('X',x); y=values.get('Y',y)
                e=values.get('E',0)
                if e<=0 or not ('X' in values or 'Y' in values): continue
                e_by_feature[role]+=e
                if role not in features:continue
                assert x0 is not None and y0 is not None
                dx=x-x0; dy=y-y0
                z=ztop-h/2
                lo[0]=min(lo[0],x,x0);lo[1]=min(lo[1],y,y0)
                hi[0]=max(hi[0],x,x0);hi[1]=max(hi[1],y,y0)
                if l[1]=='1':
                    a=(x+x0)/2; b=(y+y0)/2
                    xx=a*a+dx*dx/12; yy=b*b+dy*dy/12; xy=a*b+dx*dy/12
                else:
                    # Projection of a uniform circular line on the XY plane.
                    i=values['I'];j=values['J'];cx=x0+i;cy=y0+j
                    r=hypot(i,j); largest_arc_error=max(largest_arc_error,abs(r-hypot(x-cx,y-cy)))
                    th0=atan2(-j,-i); th1=atan2(y-cy,x-cx)
                    sign=1 if l[1]=='3' else -1
                    width=((th1-th0)*sign)%(2*pi)
                    if width<1e-10:width=2*pi
                    mid=th0+sign*width*.5
                    fc=sin(width/2)/(width/2); fs=sin(width)/width
                    u=cos(mid)*fc*r;v=sin(mid)*fc*r
                    a=cx+u; b=cy+v
                    Q=r*r*.5
                    xx=cx*cx+2*cx*u+Q*(1+fs*cos(2*mid))
                    yy=cy*cy+2*cy*v+Q*(1-fs*cos(2*mid))
                    xy=cx*cy+cx*v+cy*u+Q*fs*sin(2*mid)
                el+=e
                mx+=e*a;my+=e*b;mz+=e*z
                mxx+=e*xx;myy+=e*yy;mzz+=e*(z*z+h*h/12)
                mxy+=e*xy;mxz+=e*a*z;myz+=e*b*z
    plate_com=np.array([mx,my,mz])/el
    cov=np.array([[mxx,mxy,mxz],[mxy,myy,myz],[mxz,myz,mzz]])/el-np.outer(plate_com,plate_com)
    vol=el*(pi/4)*float(config['filament_diameter'])**2/1000
    m=vol*main_density
    I=rot.T@(np.eye(3)*np.trace(cov)-cov)@rot*m*1e-9
    assert np.linalg.eigvalsh(I).min()>0
    com=rot.T@(plate_com-offset)
    shift=(np.array(hi)+lo)/2-[170,160]
    diff=np.array(hi)-lo-dim[:2]
    head_length=float(header['total filament length [mm]'])
    head_mass=float(header['total filament weight [g]'])
    return dict(mass_g=m,profile_mass_g=vol*float(config['filament_density']),com_mm=com.tolist(),I_kgm2=I.tolist(),filament_length_mm=el,volume_cm3=vol,profile_header_g=head_mass,header_length_mm=head_length,delta_length_mm=el-head_length,plate_bbox_xy_offset_mm=shift.tolist(),plate_bbox_xy_dim_error_mm=diff.tolist(),arc_max_radius_error_mm=largest_arc_error,extrusion_by_feature_mm=dict(e_by_feature),profile_check=required)
if __name__=='__main__':
    all_parts={}
    for ident,(name,ax,az) in jobs.items():
        d=root/'runs'/ident
        t=json.loads((d/'transform.json').read_text(encoding='utf8'))
        assert t['name']==name
        assert t['sha256']==hashlib.sha256((root.parent/'mesh'/(name+'.stl')).read_bytes()).hexdigest(),name
        results=parse(d,np.array(t['dimensions']),np.array(t['R']),np.array(t['offset']))
        results.update(id=ident,rx=ax,rz=az,stl_sha256=t['sha256'],gcode_sha256=hashlib.sha256((d/'plate_1.gcode').read_bytes()).hexdigest(),floating_warning='floating' in (d/'slice.log').read_text('utf8',errors='replace'))
        print(ident,*(np.round(results[k],5) for k in ('mass_g','profile_mass_g','com_mm','delta_length_mm','plate_bbox_xy_offset_mm','plate_bbox_xy_dim_error_mm','arc_max_radius_error_mm')),flush=True)
        all_parts[name]=results
    (root/'parts.json').write_text(json.dumps(all_parts,indent=2,ensure_ascii=False),encoding='utf8')
    with (root/'parts.csv').open('w',encoding='utf-8-sig',newline='') as f:
        w=csv.writer(f)
        w.writerow(['编号','零件','先绕X轴°','再绕Z轴°','悬空警告','净挤出长度mm','净挤出体积cm³','预设1.04质量g','TDS1.20质量g','切片头总重g','质心Xmm','质心Ymm','质心Zmm','Ixx kg·m²','Iyy','Izz','Ixy','Ixz','Iyz','净长减头部总长mm','打印包围框中心偏差Xmm','打印包围框中心偏差Ymm'])
        for name,r in all_parts.items():
            ii=np.array(r['I_kgm2'])
            w.writerow([r['id'],name,r['rx'],r['rz'],'有' if r['floating_warning'] else '无',*(round(r[k],5) for k in ('filament_length_mm','volume_cm3','profile_mass_g','mass_g','profile_header_g')),*np.round(r['com_mm'],5),*(f'{ii[i,j]:.9g}' for i,j in [(0,0),(1,1),(2,2),(0,1),(0,2),(1,2)]),round(r['delta_length_mm'],5),*np.round(r['plate_bbox_xy_offset_mm'],5)])

