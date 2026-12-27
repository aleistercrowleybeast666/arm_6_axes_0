'use strict';
// Display the same link-local STL vertices used by arm_sim. Colours are for
// orientation only. No network, file APIs or model transforms outside FK.
const ArmScene = (() => {
  const $=id=>document.getElementById(id), tau=Math.PI*2;
  const dot=(a,b)=>a[0]*b[0]+a[1]*b[1]+a[2]*b[2];
  const cross=(a,b)=>[a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]];
  function normal(a) {
    const length=Math.hypot(...a)||1;
    return a.map(v=>v/length);
  }
  function matrix(rows) {
    return [0,1,2].flatMap(i=>rows.map(row=>row[i]));
  }
  const vertex=`
    attribute vec3 point, direction;
    uniform mat3 basis, camera;
    uniform vec3 origin;
    uniform vec4 screen;
    uniform float shadow;
    varying vec3 local, worldNormal;
    void main() {
      vec3 p=basis*point+origin;
      local=point;
      worldNormal=basis*direction;
      if(shadow>0.5) p=vec3(p.xy+vec2(0.31,0.24)*p.z,-4.);
      vec3 pos=camera*p;
      gl_Position=vec4(pos.xy*screen.xy+screen.zw, -pos.z/2400., 1.);
    }`;
  const fragment=`
    precision highp float;
    varying vec3 local, worldNormal;
    uniform vec3 eye;
    uniform float shadow;
    uniform int link;
    void main() {
      if(shadow>0.5){gl_FragColor=vec4(0.07,0.20,0.19,0.105);return;}
      vec3 n=normalize(worldNormal);
      if(dot(n,eye)<0.)n=-n;
      vec3 shell=vec3(.86,.92,.93), motor=vec3(.19,.264,.295);
      vec3 metal=vec3(.52,.64,.68), trim=vec3(.018,.52,.477);
      vec3 base=shell;
      float z=local.z,y=local.y;
      // Concentric finish on the output covers, no added geometry.
      float radius=link==1?length(local.xz-vec2(0.,236.907)):length(local.xz);
      if(link==1||link==3){
        motor*=.92+.32*smoothstep(21.,33.,radius)-.45*smoothstep(39.,41.,radius);
        motor=mix(motor,metal,.7*(1.-smoothstep(.5,1.5,abs(radius-36.))));
        motor=mix(motor,trim,.95*(1.-smoothstep(.5,1.6,abs(radius-15.))));
        motor+=vec3(.15,.17,.17)*(1.-smoothstep(8.,11.,radius));
      }
      if(link==0){
        base=z<8.?vec3(.29,.40,.43):metal;
        if(z>42.)base=motor;
        if(z>115.&&z<123.)base=trim;
      } else if(link==1){
        base=z<158.?trim:shell;
        if(length(local.xz-vec2(0.,236.907))<48.1)base=motor;
      } else if(link==2){
        base=z<20.||z>311.?metal:shell;
        if((z>23.&&z<34.)||(z>294.&&z<302.))base=trim;
      } else if(link==3){
        base=z>68.?motor:metal;
        if(length(local.xz)<48.2)base=motor;
        if(z>82.&&z<91.)base=trim;
      } else if(link==4){
        base=z<118.?motor:shell;
        if(z>119.&&z<130.)base=trim;
        if(length(local.xz-vec2(0.,251.))<40.5)base=motor;
      } else if(link==5){
        base=y> -75.?motor:metal;
        if(length(local.xy-vec2(0.,-131.))<40.2)base=motor;
        if(y> -85.&&y< -77.)base=trim;
      } else {
        base=z<65.?trim:(z<114.?motor:vec3(.71,.78,.81));
      }
      vec3 key=normalize(vec3(-.62,-.67,1.15));
      float diffuse=max(dot(n,key),0.);
      float side=max(dot(n,normalize(vec3(1.,.2,.5))),0.);
      float rim=pow(1.-max(0.,dot(eye,n)),3.);
      float shine=pow(max(0.,dot(n,normalize(key+eye))),32.);
      float reflection=pow(max(0.,dot(n,normalize(vec3(.34,.55,.8)+eye))),12.);
      vec3 colour=base*(.48+.13*n.z+.41*diffuse+.22*side);
      colour+=vec3(.95,1.,1.)*(.105*rim+.25*shine+.14*reflection);
      gl_FragColor=vec4(colour,1.);
    }`;
  function program(gl) {
    const id=gl.createProgram();
    for(const [type,source] of [[gl.VERTEX_SHADER,vertex],[gl.FRAGMENT_SHADER,fragment]]) {
      const shader=gl.createShader(type);
      gl.shaderSource(shader,source);gl.compileShader(shader);
      if(!gl.getShaderParameter(shader,gl.COMPILE_STATUS))throw Error(gl.getShaderInfoLog(shader));
      gl.attachShader(id,shader);
    }
    gl.linkProgram(id);
    if(!gl.getProgramParameter(id,gl.LINK_STATUS))throw Error(gl.getProgramInfoLog(id));
    gl.useProgram(id);
    return Object.fromEntries(['basis','camera','origin','screen','shadow','eye','link','point','direction']
      .map(k=>[k,['point','direction'].includes(k)?gl.getAttribLocation(id,k):gl.getUniformLocation(id,k)]));
  }
  function upload(gl,{vertices,indices}) {
    const unpack=s=>Uint8Array.from(atob(s),ch=>ch.charCodeAt(0)).buffer;
    const pos=new Float32Array(unpack(vertices)),idx=new Uint16Array(unpack(indices));
    const points=Array.from({length:pos.length/3},(_,i)=>Array.from(pos.subarray(i*3,i*3+3)));
    const normals=[],neighbours=points.map(()=>[]);
    for(let i=0;i<idx.length;i+=3) {
      const a=points[idx[i]],b=points[idx[i+1]],c=points[idx[i+2]];
      const n=normal(cross(b.map((v,j)=>v-a[j]),c.map((v,j)=>v-a[j])));
      normals.push(n);
      for(let j=0;j<3;j++)neighbours[idx[i+j]].push(n);
    }
    // Smooth cylinders but preserve sharp CAD edges.
    const data=new Float32Array(idx.length*6);
    idx.forEach((j,i)=>{
      const face=normals[Math.floor(i/3)],sum=[0,0,0];
      for(const other of neighbours[j])if(dot(face,other)>.83) {
        sum[0]+=other[0];sum[1]+=other[1];sum[2]+=other[2];
      }
      data.set(points[j],i*6);data.set(normal(sum),i*6+3);
    });
    const buffer=gl.createBuffer();
    gl.bindBuffer(gl.ARRAY_BUFFER,buffer);gl.bufferData(gl.ARRAY_BUFFER,data,gl.STATIC_DRAW);
    return {buffer,count:idx.length,pos};
  }
  function create(canvas) {
    if(window.ArmMesh?.length!==7)return null;
    const surface=document.createElement('canvas');
    const gl=surface.getContext('webgl',{alpha:true,antialias:true,premultipliedAlpha:false,depth:true});
    if(!gl)return null;
    let loc,links;
    function init() {
      loc=program(gl);links=window.ArmMesh.map(link=>upload(gl,link));
      gl.enableVertexAttribArray(loc.point);gl.enableVertexAttribArray(loc.direction);
      gl.enable(gl.DEPTH_TEST);gl.clearColor(0,0,0,0);
    }
    init();
    const ctx=canvas.getContext('2d');
    let yaw,elevation,zoom,view=0,pose=null,trail=null,lost=false,labels=false;
    let frame=0;
    function schedule() {
      if(!frame)frame=requestAnimationFrame(()=>{frame=0;draw();});
    }
    function reset() {
      yaw=view===0?-.50:0;elevation=view===0?.36:view===1?0:Math.PI/2;zoom=1;
      schedule();
    }
    function draw() {
      const w=canvas.clientWidth,h=canvas.clientHeight;
      if(!w||!h)return;
      const ratio=Math.min(2.5,devicePixelRatio||1);
      const width=Math.round(w*ratio),height=Math.round(h*ratio);
      if(surface.width!==width||surface.height!==height) {
        canvas.width=surface.width=width;canvas.height=surface.height=height;
      }
      ctx.setTransform(ratio,0,0,ratio,0,0);ctx.clearRect(0,0,w,h);
      if(lost){ctx.fillText('三维视图恢复中',18,30);return;}
      const g=ArmProtocol.geometry(pose||ArmProtocol.ready);
      const c=Math.cos(yaw),s=Math.sin(yaw),v=Math.sin(elevation),u=Math.cos(elevation);
      const eye=[s*u,-c*u,v],right=[c,s,0],up=cross(eye,right);
      let left=Infinity,bottom=Infinity,top=-Infinity,end=-Infinity;
      function bound(x,y) {
        left=Math.min(left,x);end=Math.max(end,x);top=Math.max(top,y);bottom=Math.min(bottom,y);
      }
      // Fit the actual mesh silhouette. Keep a consistent frame across the two demo paths.
      const extent=({basis,origin},i)=>{
        const x=basis[0].map((_,j)=>dot(right,basis.map(row=>row[j])));
        const y=basis[0].map((_,j)=>dot(up,basis.map(row=>row[j])));
        const tx=dot(right,origin),ty=dot(up,origin),a=links[i].pos;
        for(let j=0;j<a.length;j+=3)bound(a[j]*x[0]+a[j+1]*x[1]+a[j+2]*x[2]+tx,
                                            a[j]*y[0]+a[j+1]*y[1]+a[j+2]*y[2]+ty);
      };
      g.frames.forEach(extent);
      if(view===0) {
        ArmProtocol.geometry(ArmProtocol.ready).frames.forEach(extent);
        ArmProtocol.geometry(ArmProtocol.prone).frames.forEach(extent);
      }
      if(trail)for(const p of trail)bound(dot(right,p.xyz),dot(up,p.xyz));
      const scale=Math.min((w-61)/(end-left),(h-22)/(top-bottom))*zoom;
      const x0=w/2-10-scale*(left+end)/2,y0=h/2+scale*(top+bottom)/2;
      const project=p=>[x0+dot(right,p)*scale,y0-dot(up,p)*scale];
      function line(a,b,colour,size=1) {
        ctx.strokeStyle=colour;ctx.lineWidth=size;ctx.beginPath();ctx.moveTo(...a);ctx.lineTo(...b);ctx.stroke();
      }
      if(elevation>.06)for(let i=-12;i<=12;i++) {
        const colour=i===0?'#609a904c':'#609a9029';
        line(project([i*100,-1200,-4]),project([i*100,1200,-4]),colour,.7);
        line(project([-1200,i*100,-4]),project([1200,i*100,-4]),colour,.7);
      }
      gl.viewport(0,0,width,height);gl.clear(gl.COLOR_BUFFER_BIT|gl.DEPTH_BUFFER_BIT);
      gl.uniform3fv(loc.eye,eye);
      gl.uniformMatrix3fv(loc.camera,false,matrix([right,up,eye]));
      gl.uniform4f(loc.screen,scale*2/w,scale*2/h,x0*2/w-1,1-y0*2/h);
      for(const shadow of elevation>.08?[1,0]:[0]) {
        gl.uniform1f(loc.shadow,shadow);
        if(!shadow)gl.clear(gl.DEPTH_BUFFER_BIT);
        links.forEach(({buffer,count},i)=>{
          const {basis,origin}=g.frames[i];
          gl.uniform1i(loc.link,i);
          gl.uniformMatrix3fv(loc.basis,false,matrix(basis));
          gl.uniform3fv(loc.origin,origin);
          gl.bindBuffer(gl.ARRAY_BUFFER,buffer);
          gl.vertexAttribPointer(loc.point,3,gl.FLOAT,false,24,0);
          gl.vertexAttribPointer(loc.direction,3,gl.FLOAT,false,24,12);
          gl.drawArrays(gl.TRIANGLES,0,count);
        });
      }
      ctx.drawImage(surface,0,0,w,h);
      function circle(p,r,fill) {
        ctx.fillStyle=fill;ctx.beginPath();ctx.arc(...p,r,0,tau);ctx.fill();
      }
      if(trail?.length) {
        ctx.beginPath();ctx.strokeStyle='#04887c';ctx.lineWidth=2;
        for(const p of trail)ctx.lineTo(...project(p.xyz));
        ctx.setLineDash([5,3]);ctx.stroke();ctx.setLineDash([]);
        for(const p of trail)if(p.point){circle(project(p.xyz),4,'white');circle(project(p.xyz),2.6,'#097c70');}
      }
      ctx.textBaseline='middle';ctx.font='bold 11px Consolas, monospace';
      const tcp=project(g.tcp),[tx,ty]=tcp;
      circle(tcp,7,'#fff9');circle(tcp,4.4,'#dd652a');
      const dx=tx>w-61?-1:1,dy=ty<29?1:-1;
      const tag=(p,name,ox,oy,colour)=>{
        const width=ctx.measureText(name).width+10;
        const x=Math.max(5+width/2,Math.min(w-width/2-5,p[0]+ox)),y=Math.max(10,Math.min(h-10,p[1]+oy));
        line(p,[x,y],colour,1.15);
        ctx.fillStyle='#ffffffed';ctx.fillRect(x-width/2,y-8,width,16);
        ctx.fillStyle=colour;ctx.fillText(name,x-width/2+5,y);
      };
      tag(tcp,'TCP',dx*33,dy*18,'#a94b1e');
      if(labels) {
        const markers=[[0,0,135],g.joints[1],g.joints[2],g.frames[4].origin.map((v,i)=>v+g.frames[4].basis[i][2]*85),
          g.joints[4],g.joints[5]];
        const offsets=[[-1,.1],[-1,-.42],[-.8,-.7],[.5,.76],[.55,-.6],[.25,1]];
        markers.forEach((xyz,i)=>{
          const p=project(xyz),d=offsets[i],radius=h<200?29:56;
          const name='J'+(i+1)+(pose&&w>460?' '+pose[i].toFixed(1)+'°':'');
          tag(p,name,d[0]*radius,d[1]*radius,'#13615d');
          circle(p,2.8,'#04887c');
        });
      }
      const size=h>220?22:14,pivot=[size+17,h-size-15];
      for(const [i,col] of ['#b85932','#148672','#38658f'].entries()) {
        const a=right[i],b=-up[i];
        if(Math.abs(a)+Math.abs(b)<.06)continue;
        line(pivot,[pivot[0]+a*size,pivot[1]+b*size],col,1.7);
        ctx.fillStyle=col;ctx.fillText('XYZ'[i],pivot[0]+a*(size+8)-3,pivot[1]+b*(size+8));
      }
    }
    function resize(factor){zoom=Math.min(3.5,Math.max(.6,zoom*factor));schedule();}
    const pointers=new Map();
    function distance() {
      const [a,b]=pointers.values();
      return Math.max(5,Math.hypot(a[0]-b[0],a[1]-b[1]));
    }
    canvas.onpointerdown=e=>{canvas.setPointerCapture(e.pointerId);pointers.set(e.pointerId,[e.clientX,e.clientY]);};
    canvas.onpointermove=e=>{
      if(!pointers.has(e.pointerId))return;
      const old=pointers.get(e.pointerId),gap=pointers.size===2?distance():0;
      pointers.set(e.pointerId,[e.clientX,e.clientY]);
      if(gap)return resize(distance()/gap);
      yaw+=(e.clientX-old[0])*.009;
      elevation=Math.max(-1.5,Math.min(Math.PI/2,elevation+(e.clientY-old[1])*.009));schedule();
    };
    canvas.onlostpointercapture=canvas.onpointerup=canvas.onpointercancel=e=>pointers.delete(e.pointerId);
    canvas.addEventListener('wheel',e=>{e.preventDefault();resize(Math.exp(-e.deltaY*.001));},{passive:false});
    canvas.ondblclick=$('resetView').onclick=reset;
    $('labels').onclick=()=>{labels=!labels;$('labels').setAttribute('aria-pressed',String(labels));schedule();};
    $('zoomIn').onclick=()=>resize(1.22);$('zoomOut').onclick=()=>resize(1/1.22);
    surface.addEventListener('webglcontextlost',e=>{e.preventDefault();lost=true;schedule();});
    surface.addEventListener('webglcontextrestored',()=>{init();lost=false;schedule();});
    new ResizeObserver(schedule).observe(canvas);
    canvas.dataset.renderer='cad';
    reset();
    return {set(q,nextView,path) {
      pose=q;trail=path;
      if(view!==nextView){view=nextView;reset();}
      schedule();
    }};
  }
  return {create};
})();
