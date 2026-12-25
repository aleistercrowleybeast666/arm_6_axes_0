from check_paths import *
from publish import coefficients
from coupled import dynamics
import hashlib, re, base64, subprocess, sys
from html.parser import HTMLParser
sha=lambda f:hashlib.sha256(Path(f).read_bytes()).hexdigest()
assert sha('SRA_ver1.rar')=='979b0b9ec5564c559bd307dbaff3dbae2b14616f3afd98095db08ca72a9a407e'
assert sha('official/3228.png')=='4ed74a7473fd36267768e4d7d0bba301a69fef207d0ebcd26ae82326164a49cb'
assert len(BOM)==53
assert len(list(base.iterdir()))==11
for path in base.glob('*.SLDPRT'):
 mesh=local(path.stem)
 assert mesh.is_volume
 assert np.isclose(mesh.volume,getmesh(path).volume)
for f in Path('slice/runs').glob('P*/transform.json'):
 data=json.loads(f.read_text(encoding='utf-8-sig'))
 assert data['sha256']==sha('mesh/'+data['name']+'.stl')
assert len(parts)==7 and np.isclose(sum(parts[n]['mass_g'] for n,i in pcs),710.56525)
assert np.isclose(sum(links()[0]),2.73729925735)
def readrows(p):
 with Path(p).open(encoding='utf-8-sig',newline='') as f:return list(csv.reader(f))[1:]
pathlines=readrows('tables/path_samples.csv')
assert len(pathlines)==1221 and all(r[-1]=='[]' for r in pathlines)
overlap=[float(r[1]) for r in readrows('tables/J6_overlap.csv')]
assert len(overlap)==37 and min(overlap)>105.3 and max(overlap)<105.5
assert collisions(np.zeros(6))==[affected]
rows=readrows('逐轴持续能力.csv')
assert len(rows)==24
for i,(name,(load,x)) in enumerate(loads.items()):
 L=links(load,x)
 grid,ub=envelope(L)
 for j in range(6):
  r=rows[i*6+j]
  q=np.array(r[2:8],float)
  tau,m,c,J,p,u=calc(q,L)
  assert np.allclose(tau,batch(q,L)[0])
  assert np.allclose([m[j],*c[j],J[j]],np.array(r[8:13],float))
  assert np.isclose(abs(tau[j]),float(r[14]))
  assert abs(ub[j]-abs(tau[j]))<1.e-5
  assert np.allclose(abs(tau[j]),float(r[13])*m[j]*G*.001,atol=1.e-8)
  assert (abs(tau[j])>4)==(j==1)
  if j==1:assert not r[18] and not r[19]
  dynamics(q,L)
A=np.array(coefficients())
for q in np.arange(-50,1,5):
 for load,x in [(0,0),(.25,35),(.1,0),(.3,-77.49)]:
  expected=-batch([0,q,0,0,0,0],links(load,x))[0,1]
  assert np.isclose(np.array([1,load,load*x])@A@[np.cos(np.radians(q)),np.sin(np.radians(q))],expected)
doc=Path('六轴持续能力报告.html').read_text(encoding='utf-8')
class Test(HTMLParser):
 def handle_starttag(self,t,a):
  a=dict(a)
  if t=='a':
   url=a['href']
   if not url.startswith('https://'):assert Path(url).exists(),url
  if t=='img':
   assert base64.b64decode(a['src'].split(',')[1])[:4]==b'\x89PNG'
Test().feed(doc)
assert doc.count('<img ')==2 and doc.count('<table>')==6
assert 'COEFFICIENTS' not in doc and '<!--CALCULATOR-->' not in doc
script=re.search(r'<script>(.*?)</script>',doc,re.S).group(1)
stub='const nodes={};const document={getElementById:id=>nodes[id]??={value:0,style:{},addEventListener(){}}};'
test="for (const [id,n] of [['zero','3.397'],['example','4.980']]){nodes[id].onclick();if(!nodes.out.textContent.includes(n))throw Error(nodes.out.textContent);}"
assert subprocess.run(['node','-e',stub+script+test]).returncode==0
print('PASS | archive + official chart SHA256 | 53 unsuppressed instances | 9 closed meshes | 7 sliced models')
print('PASS | mass, moments, all 24 cases, envelope, 1221 path records, 37 separate interference checks')
print('PASS | static calculator 44 points, two JavaScript presets, 6 HTML tables, embedded images, local links')
print('Scope: offline model only. J6 overlap is confirmed on the meshes and excluded from the conditional sweep.')
