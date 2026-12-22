"""WebGL checks for v127: motion estimation, interpolation and depth reprojection with known answers.
Needs Chromium or Chrome on PATH, like test_gpu.py."""
from pathlib import Path
import re, shutil, subprocess, sys, tempfile

s = (Path(__file__).resolve().parents[1] / 'src/NativePhone.cpp').read_text(encoding='utf-8')
page = ''.join(re.findall(r'R"HTML\((.*?)\)HTML"', s, re.S))
test = r'''<script>
(()=>{const log=[];const check=(name,ok,info='')=>log.push((ok?'PASS ':'FAIL ')+name+' '+info);
try{
 const W=512,H=256,scene=(dx,dy)=>{const c=document.createElement('canvas');c.width=W;c.height=H;const g=c.getContext('2d');let r=7;const rnd=()=>(r=(r*16807)%2147483647)/2147483647;
  for(let e=0;e<2;e++){g.save();g.beginPath();g.rect(e*256,0,256,256);g.clip();g.fillStyle='#444';g.fillRect(e*256,0,256,256);for(let i=0;i<260;i++){const v=Math.floor(rnd()*255);g.fillStyle=`rgb(${v},${v},${v})`;g.fillRect(e*256-20+rnd()*290+dx,-20+rnd()*290+dy,10+rnd()*18,10+rnd()*18);}g.restore();}return c;};
 // The scene moves 8 px right and 4 px up: 8/256 and -4/256 of an eye.
 const m=createMotionGPU(),A=scene(0,0),B=scene(8,-4);check('needs two frames',m.push(A,W,H)===false);check('second frame',m.push(B,W,H)===true);
 const v=m.vectors(),med=(a,k)=>percentile(a.map(q=>q[k]),.5);
 for(const e of [0,1])check('flow eye '+e,v[e].length>40&&Math.abs(med(v[e],'dx')-8/256)<.003&&Math.abs(med(v[e],'dy')+4/256)<.003,[v[e].length,med(v[e],'dx').toFixed(4),med(v[e],'dy').toFixed(4)].join());
 const read=c=>{const k=document.createElement('canvas');k.width=W;k.height=H;const g=k.getContext('2d');g.drawImage(c,0,0);return g.getImageData(0,0,W,H).data;},error=(p,q)=>{let sum=0,n=0;for(let y=24;y<H-24;y++)for(let x=0;x<W;x++){if(x%256<24||x%256>231)continue;sum+=Math.abs(p[(y*W+x)*4]-q[(y*W+x)*4]);n++;}return sum/n;};
 const mid=read(scene(4,-2)),got=error(read(m.blend(.5)),mid),plain=error(read(A),mid);check('halfway frame matches truth',got<plain*.35,got.toFixed(2)+' vs unmoved '+plain.toFixed(2));
 check('endpoints',error(read(m.blend(0)),read(A))<1.5&&error(read(m.blend(1)),read(B))<1.5);
 m.push(B,W,H);const still=m.vectors()[0];check('still scene',still.length>40&&still.every(q=>Math.hypot(q.dx,q.dy)<.002));
 // Depth reprojection: white square at depth 100 over a background at 10000; move the eye right by 10.
 const warp=createDepthWarpGPU(),n=64,eye=document.createElement('canvas');eye.width=eye.height=256;const g=eye.getContext('2d');g.fillStyle='#200';g.fillRect(0,0,256,256);g.fillStyle='#fff';g.fillRect(112,112,32,32);g.fillStyle='#0f0';g.fillRect(200,112,16,32);
 const d=new Float32Array(n*n).fill(1e4);for(let y=28;y<36;y++)for(let x=28;x<36;x++)d[y*n+x]=100;
 const center=(c,channel)=>{const k=document.createElement('canvas');k.width=k.height=256;const q=k.getContext('2d');q.drawImage(c,0,0);const p=q.getImageData(0,0,256,256).data;let sx=0,sy=0,t=0;for(let y=0;y<256;y++)for(let x=0;x<256;x++){const i=(y*256+x)*4;if(channel==='w'?p[i]>200&&p[i+2]>200:p[i+1]>200&&p[i]<60){sx+=x;sy+=y;t++;}}return t?[sx/t,sy/t,t]:null;};
 const Q=[1,0,0,0],F=[-1,1,-1,1],same=center(warp(eye,d,n,Q,F,[0,0,0],1),'w'),near=center(warp(eye,d,n,Q,F,[10,0,0],1),'w'),far=center(warp(eye,d,n,Q,F,[10,0,0],1),'g');
 check('identity warp',Math.abs(same[0]-127.5)<1.5&&Math.abs(same[1]-127.5)<1.5,same.join());
 check('near object shifts by 10/100',Math.abs(near[0]-same[0]+12.8)<2,near.join());check('far object stays',Math.abs(far[0]-207.5)<1.5,far.join());
 const up=center(warp(eye,d,n,Q,F,[0,-10,0],1),'w');check('moving up lowers it',up[1]-same[1]>10,up.join());
 const closer=center(warp(eye,d,n,Q,F,[0,0,50],1),'w');check('moving forward doubles size',closer[2]/same[2]>3,(closer[2]/same[2]).toFixed(2));
 const turn=center(warp(eye,d,n,headWarp(Q,qexp([0,-.1,0])),F,[0,0,0],1),'w');check('looking right moves it left',turn[0]-same[0]<-10,turn.join());
}catch(e){log.push('FAIL exception '+e.stack);}
const p=document.createElement('pre');p.id='gpu';p.textContent=log.join('\n');document.body.append(p);})();
</script>'''
chrome = shutil.which('chromium') or shutil.which('google-chrome')
if not chrome:
    raise SystemExit('Chromium required')
with tempfile.TemporaryDirectory() as d:
    p = Path(d) / 'page.html'
    p.write_text(page + test, encoding='utf-8')
    r = subprocess.run([chrome, '--headless', '--no-sandbox', '--no-first-run', '--user-data-dir=' + d + '/profile', '--disable-dev-shm-usage', '--use-angle=swiftshader', '--enable-unsafe-swiftshader', '--virtual-time-budget=3000', '--dump-dom', p.as_uri() + '?role=headset&token=x'], capture_output=True, text=True, timeout=60)
m = re.search(r'<pre id="gpu">(.*?)</pre>', r.stdout, re.S)
print(m.group(1) if m else r.stderr[-1500:])
sys.exit(0 if m and 'FAIL' not in m.group(1) else 1)
