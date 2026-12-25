from mechanics import *
import markdown,base64
def terms(load,x):
 return -batch([[0,0,0,0,0,0],[0,90,0,0,0,0]],links(load,x))[:,1]
def coefficients():
 a=terms(0,0);d=terms(1,0)-a;e=(terms(1,77.49)-terms(1,-77.49))/154.98
 return np.array([a,d,e]).tolist()
def render():
 md=Path('六轴持续能力报告.md').read_text(encoding='utf-8-sig')
 body=markdown.markdown(md,extensions=['tables','fenced_code'])
 for im in ['tables/poses.png','official/3228.png']:
  body=body.replace(f'src="{im}"','src="data:image/png;base64,'+base64.b64encode(Path(im).read_bytes()).decode()+'"')
 css="""*{box-sizing:border-box}html{background:#ebf0f2;color:#19384b;font:16px/1.78 "Microsoft YaHei","PingFang SC",sans-serif}body{margin:24px auto;max-width:1180px;background:white;padding:4% 5%;border-top:6px solid #096f69}h1{font-size:clamp(26px,4vw,40px);line-height:1.3;color:#103249;letter-spacing:.02em}h2{margin-top:2em;border-top:2px solid #e2ebed;padding-top:.9em;font-size:1.55em;line-height:1.45}h3{color:#075f5d;margin-top:1.6em}img{display:block;max-width:100%;margin:22px auto}a{color:#006760;text-underline-offset:4px;text-decoration-color:#83bdb6}strong{font-weight:700;color:#123450}h1+p strong:first-child,blockquote strong{color:#a13b21}blockquote{background:#fff4ed;border-left:5px solid #dc6539;margin:1.25em 0;padding:1px 18px}table{border-spacing:0;width:100%;font-variant-numeric:tabular-nums;font-size:14px;line-height:1.55}thead{background:#15374e;color:#fff}th,td{padding:10px 11px;vertical-align:middle;border-bottom:1px solid #e0e8eb}tbody tr:nth-child(even){background:#f1f6f7}tbody tr:hover{background:#dbefeb}#first tbody tr:nth-child(2){background:#fce9dc}#first tbody tr:nth-child(2) strong{color:#9e341b}td:first-child{font-weight:bold;white-space:nowrap}section{overflow:auto;margin:18px 0}li{margin-bottom:10px}code{overflow-wrap:anywhere}small{font-size:13px;color:#436673}header{display:flex;align-items:center;justify-content:space-between;font-size:13px;color:#126c69;font-weight:bold;letter-spacing:.09em}aside{border:1px solid #b4d5d3;border-radius:8px;background:#f1faf8;padding:22px 24px;margin:32px 0}aside h3{margin:0}label{font-size:15px;font-weight:bold;display:grid;grid-template-columns:9em 1fr 6em;align-items:center;gap:12px}input[type=range]{width:100%;accent-color:#067d78}output{text-align:right;font-variant-numeric:tabular-nums}#out{font-size:20px;font-weight:bold;padding:8px 0;line-height:1.5}button{font:inherit;color:white;background:#13536a;border:0;border-radius:5px;padding:3px 14px;cursor:pointer}aside p{font-size:14px;margin:3px 0 14px}button:hover{background:#078172}@media(max-width:720px){body{margin:0;padding:18px}html{font-size:15px}table{min-width:650px}label{grid-template-columns:6em 1fr 5em;gap:5px}header{font-size:11px}aside{padding:12px}}@media print{html,body{background:white;margin:0;font-size:10pt;padding:0}body{border:0}aside,button{display:none}h2,h3{break-after:avoid}table{font-size:8pt}th,td{padding:4px}thead{background:white;color:#142c43}tr,blockquote,img{break-inside:avoid}section{overflow:visible}a{color:#163449}}"""
 calculator="""<aside><h3>试算肩角、附加质量和刃口位置</h3>
<p>仅改变 J2，其余关节固定在存档姿态。这里计算静态需求，未扣除摩擦、接触力、热裕量或加速力矩。角度范围仅用于计算。</p>
<label>J2 相对角度<input id="q" type="range" min="-50" max="0" step="0.1" value="0"><output id="qa"></output></label>
<label>额外质量<input id="m" type="range" min="0" max="300" step="1" value="100"><output id="ma"></output></label>
<label>刃口位置 X<input id="x" type="range" min="-77.49" max="77.49" step="0.01" value="0"><output id="xa"></output></label>
<div id="out" aria-live="polite"></div>
<button type="button" id="zero">存档姿态 · 空角尺</button> <button type="button" id="example">−10° · 刃中 100 g</button>
<noscript>浏览器不支持脚本时请参阅静态表。</noscript></aside>
<script>
const coef=COEFFICIENTS;
const el = s=>document.getElementById(s);
function calculate(){
 const q=+el('q').value, m=+el('m').value, x=+el('x').value, a=q*Math.PI/180;
 const T=coef.map(v=>v[0]*Math.cos(a)+v[1]*Math.sin(a));
 const tau=Math.abs(T[0]+m/1000*(T[1]+x*T[2]));
 el('qa').textContent=q.toFixed(1)+'°'; el('ma').textContent=m+' g'; el('xa').textContent=x.toFixed(2)+' mm';
 el('out').textContent='J2 需 '+tau.toFixed(3)+' N·m　'+(tau>4?'持续扭矩不足 ':'距 4 N·m 尚余 ')+Math.abs(4-tau).toFixed(3)+' N·m';
 el('out').style.color=tau>4?'#ac351a':'#075e59';
}
function preset(q,m){el('q').value=q;el('m').value=m;el('x').value=0;calculate()}
for(const k of ['q','m','x'])el(k).addEventListener('input',calculate);
el('zero').onclick=()=>preset(0,0);el('example').onclick=()=>preset(-10,100);calculate();
</script>""".replace('COEFFICIENTS',json.dumps(coefficients()))
 assert '<!--CALCULATOR-->' in body
 body=body.replace('<!--CALCULATOR-->',calculator).replace('<table>','<section><table>').replace('</table>','</table></section>').replace('<section><table>','<section id="first"><table>',1)
 doc='<!DOCTYPE html><html lang="zh-CN"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1"><title>SRA ver1 六轴持续能力评估</title><style>'+css+'</style></head><body><header><span>SRA VER1　/　CYBERGEAR　/　24 V</span><span>离线分析　·　未实测</span></header>'+body+'</body></html>'
 Path('六轴持续能力报告.html').write_text(doc,encoding='utf-8')
if __name__=='__main__':render()
