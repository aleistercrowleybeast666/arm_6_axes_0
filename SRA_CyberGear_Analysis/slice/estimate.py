"""Run local Bambu Studio 2.4.0.70 for mass estimation only. No printer connection."""
from pathlib import Path
import sys, os, json, subprocess, hashlib, math, csv, re, struct
root=Path(__file__).resolve().parent
bambu=Path(r'D:\Program Files\Bambu Studio')
cli=bambu/'bambu-studio.exe'
src=bambu/'resources'/'profiles'/'BBL'
profiles={'machine':'Bambu Lab H2S 0.4 nozzle', 'process':'0.20mm Standard @BBL H2S','filament':'Bambu PC @BBL H2S'}
config_dir=root/'config'
config_dir.mkdir(exist_ok=True)
tmp=root/'sandbox'
tmp.mkdir(exist_ok=True)
env=dict(os.environ)
for key in ('APPDATA','LOCALAPPDATA','TMP','TEMP'):
    env[key]=str(tmp)
def resolve(kind, name):
    p=src/kind/(name+'.json')
    data=json.loads(p.read_text(encoding='utf-8-sig'))
    result=resolve(kind,data['inherits']) if 'inherits' in data else {}
    for template in data.get('include',[]):
        result.update(resolve(kind,template))
    result.update(data)
    for k in ('include','inherits'): result.pop(k,None)
    return result
def configs():
    for kind,name in profiles.items():
        d=resolve(kind,name)
        if kind=='machine':
            d['nozzle_volume_type']=['Standard']
            d['curr_bed_type']='Textured PEI Plate'
        if kind=='process':
            assert d['sparse_infill_density']=='15%' and d['enable_support']=='0'
        (config_dir/(kind+'.json')).write_text(json.dumps(d,indent=2,ensure_ascii=False),encoding='utf-8')
def run(f,out,orient='0'):
    out.mkdir(exist_ok=True,parents=True)
    args=[str(cli),'--debug','2','--load-settings',str(config_dir/'machine.json')+';'+str(config_dir/'process.json'),'--load-filaments',str(config_dir/'filament.json'),'--orient',orient,'--arrange','1','--ensure-on-bed','--slice','0','--outputdir',str(out),'--export-settings','settings.json',str(f.resolve())]
    r=subprocess.run(args,cwd=out,env=env,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,creationflags=subprocess.CREATE_NO_WINDOW,timeout=180)
    (out/'slice.log').write_bytes(r.stdout)
    if r.returncode:
        print(r.stdout.decode('utf-8','replace')[-2600:])
        raise RuntimeError((f.name,r.returncode))
import numpy as np
jobs={
'P01':('底座',180,0),
'P02':('底座转轴托',0,0),
'P03':('底座垂直固定件',90,0),
'P04':('大臂底部连接件',90,42.5),
'P05':('大臂顶部连接件',0,0),
'P06':('中臂底部连接件',90,0),
'P07':('小臂顶部',-90,0),
}
def prepare(ident):
    name,ax,az=jobs[ident]
    f=root.parent/'mesh'/(name+'.stl')
    d=root/'runs'/ident
    d.mkdir(parents=True,exist_ok=True)
    inp=d/(ident+'.stl')
    a,b=np.deg2rad([ax,az]); c,s=np.cos(a),np.sin(a); u,v=np.cos(b),np.sin(b)
    R=np.array([[u,-v,0],[v,u,0],[0,0,1]])@np.array([[1,0,0],[0,c,-s],[0,s,c]])
    tris=np.fromfile(f,dtype=[('n','3f4'),('p','(3,3)f4'),('a','u2')],offset=84)
    tris['n']=tris['n']@R.T
    tris['p']=tris['p']@R.T
    t=tris['p'].reshape(-1,3)
    low=t.min(0); high=t.max(0)
    trans=np.array([170,160,0])-(low+high)/2
    trans[2]=-low[2]
    tris['p']+=trans
    with inp.open('wb') as dest:
        dest.write(b' '*80+struct.pack('<I',len(tris)))
        tris.tofile(dest)
    (d/'transform.json').write_text(json.dumps(dict(name=name,sha256=hashlib.sha256(f.read_bytes()).hexdigest(),rx=ax,rz=az,R=R.tolist(),offset=trans.tolist(),dimensions=(high-low).tolist()),ensure_ascii=False,indent=2),encoding='utf-8')
    return inp,d
if __name__=='__main__':
    configs()
    for ident in (sys.argv[1:] or jobs):
        inp,d=prepare(ident)
        print(ident,flush=True)
        run(inp,d)
        print((d/'plate_1.gcode').read_text(encoding='utf-8',errors='replace').splitlines()[6],flush=True)
