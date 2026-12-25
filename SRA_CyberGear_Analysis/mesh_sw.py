from read_sw import *
import sldkit, numpy as np, trimesh as tm
out=Path('mesh')
out.mkdir(exist_ok=True)
def getmesh(f):
 d=sldkit.decode_display_mesh_file(str(f),profile='service')
 v=np.frombuffer(d.positions,'<f4').reshape(-1,3)
 t=np.frombuffer(d.indices,'<u4').reshape(-1,3)
 return tm.Trimesh(v,t,process=True)
if __name__=='__main__':
 for f in base.glob('*.SLDPRT'):
  m=getmesh(f)
  assert m.is_volume
  print(f.stem, m.volume, m.extents.round(1))
  m.export(out/(f.stem+'.stl'))
 for f in base.glob('*.SLDASM'):
  for k,b in entries(f):
   if k=='PreviewPNG':Path(f.stem+'.png').write_bytes(b)
