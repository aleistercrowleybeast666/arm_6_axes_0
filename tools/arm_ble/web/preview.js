'use strict';
const ArmPreview = (() => {
  const canvas = document.getElementById('arm');
  try {
    const cad=ArmScene.create(canvas);
    if(cad)return cad;
  } catch (e) { console.warn('CAD renderer unavailable',e); }
  canvas.dataset.renderer='schematic';
  document.getElementById('sceneTools').hidden=true;
  const ctx = canvas.getContext('2d');
  let view = 0, pose = null, trail=null;
  const tau = Math.PI * 2;
  function draw() {
    const w = canvas.clientWidth, h = canvas.clientHeight;
    if (!w || !h) return;
    const ratio = Math.min(3, devicePixelRatio || 1);
    canvas.width = Math.round(w * ratio);
    canvas.height = Math.round(h * ratio);
    ctx.scale(ratio, ratio);
    const {joints, corner, tip, tcp} = ArmProtocol.geometry(pose || ArmProtocol.ready);
    const project = ([x,y,z]) => view === 2 ? [x, -y] : view === 1 ? [x,-z] :
      [0.90*x - 0.436*y, 0.175*x + 0.361*y - 0.916*z];
    const points = [...joints, corner, tip, tcp].map(project);
    const xs = points.map(p => p[0]), ys = points.map(p => p[1]);
    const midX = (Math.min(...xs)+Math.max(...xs))/2, midY = (Math.min(...ys)+Math.max(...ys))/2;
    const scale = Math.min(w/(Math.max(...xs)-Math.min(...xs)+246), h/(Math.max(...ys)-Math.min(...ys)+176), w/710);
    const projectPx = p => {
      const [x,y] = project(p);
      return [w/2+(x-midX)*scale, h/2+(y-midY)*scale];
    };
    const line = (a,b,width,color) => {
      ctx.beginPath();ctx.moveTo(...a);ctx.lineTo(...b);
      ctx.strokeStyle=color;ctx.lineWidth=width;ctx.lineCap='round';ctx.stroke();
    };
    const disk = (p,r,color) => {
      ctx.beginPath();ctx.arc(...p,r,0,tau);ctx.fillStyle=color;ctx.fill();
    };
    const a = joints.map(projectPx);
    const unit = Math.max(0.45,Math.min(1.3,scale/0.65));
    const base = a[0], dark = '#163c42', accent = '#008976';
    const shift = ([x,y],u,v) => [x+u*unit,y+v*unit];
    for (let i=-12;i<=12;i++) {
      const u = i*100;
      if (view !== 1) {
        line(projectPx([u,-1200,0]),projectPx([u,1200,0]),0.7,'#6c9c962b');
        line(projectPx([-1200,u,0]),projectPx([1200,u,0]),0.7,'#6c9c962b');
      }
    }
    if (view===1) line([0,base[1]+10*unit],[w,base[1]+10*unit],1,'#779f9b80');
    function ellipse(point,rx,ry,color) {
      ctx.beginPath();ctx.ellipse(...point,rx*unit,ry*unit,0,0,tau);ctx.fillStyle=color;ctx.fill();
    }
    const ry = view === 2 ? 39 : view === 1 ? 5 : 16;
    ellipse(shift(base,6,13),54,ry+5,'#284d4926');
    ellipse(shift(base,0,8),42,ry+1,dark);
    ellipse(base,42,ry,'#819d9c');
    ellipse(shift(base,0,-2),38,ry-1,'#f8fcfa');
    ellipse(shift(base,0,-4),28,ry-1,'#85aba9');
    function tube(p,q,width,metal=false) {
      const off = (width*.15);
      line(shift(p,2,4),shift(q,2,4),width*unit,'#243c4329');
      line(p,q,(width+2)*unit,'#345b60');
      line(p,q,width*unit,metal?'#638889':'#9fb6b5');
      line(shift(p,-off,-off),shift(q,-off,-off),width*.69*unit,metal?'#9bb4b2':'#f9fdfb');
      line(shift(p,-off,-off),shift(q,-off,-off),width*.14*unit,metal?'#dfeceb':'#dfeae7');
    }
    function pivot(p,r) {
      disk(shift(p,2,3),r*unit,'#103838');
      disk(p,r*unit,dark);
      disk(shift(p,-1,-2),r*.85*unit,'#527877');
      disk(shift(p,-1,-2),r*.70*unit,'#edf6f3');
      disk(shift(p,-1,-2),r*.47*unit,accent);
      disk(shift(p,-1,-2),r*.19*unit,'#c6efe5');
    }
    tube(a[0],a[1],33);
    tube(a[1],a[2],31);
    tube(a[3],a[4],25);
    tube(a[4],a[5],18,true);
    const c=projectPx(corner), t=projectPx(tip), end=projectPx(tcp);
    tube(a[5],c,9,true);
    line(c,t,14*unit,dark);
    line(shift(c,0,-1),shift(t,0,-1),9*unit,'#a1c8c4');
    [0,1,2,4,5].forEach(i => pivot(a[i], [19,24,23,0,17,14][i]));
    disk(end,6*unit,'#fff');disk(end,4*unit,'#e2712b');
    const fs = h < 185 ? 10 : 12;
    ctx.font = '600 '+fs+'px Consolas,monospace';
    ctx.textBaseline = 'middle';
    const label = (p,txt,dx,dy,color) => {
      const start = Math.min(w-ctx.measureText(txt).width-4,Math.max(4,p[0]+dx*unit));
      const top = Math.min(h-fs,Math.max(fs,p[1]+dy*unit));
      line(p,[start-4,top],1,color+'70');
      ctx.fillStyle=color;ctx.fillText(txt,start,top);
    };
    label(end,'TCP',30,23,'#a34812');
    if (h>225) {
      label(a[1],'J2',-64,-24,'#35645e');
      label(a[2],'J3 / J4',-24,-50,'#35645e');
      label(a[5],'J6',29,-32,'#35645e');
    }
    const zero = [32,h-29];
    if(trail?.length) {
      ctx.setLineDash([4,3]);
      for(let i=1;i<trail.length;i++)line(projectPx(trail[i-1].xyz),projectPx(trail[i].xyz),2,'#078679');
      ctx.setLineDash([]);
    }
    ctx.fillStyle='#506b6a';ctx.font='12px system-ui';ctx.fillText('简图模式',w-68,h-14);
    [['X','#38887a',[1,0,0]],['Y','#b86934',[0,1,0]],['Z','#43799b',[0,0,1]]].forEach(([txt,color,vec])=>{
      const [x,y]=project(vec);
      if (x || y) {
        line(zero,[zero[0]+x*18,zero[1]+y*18],1.6,color);
        ctx.fillStyle=color;ctx.fillText(txt,zero[0]+x*26-3,zero[1]+y*26);
      }
    });
  }
  new ResizeObserver(draw).observe(canvas);
  return { set(q,nextView,path) { pose=q;view=nextView;trail=path;draw(); } };
})();
