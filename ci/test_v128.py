"""Lens measurement on generated photos, spotlight aim, sun label and scene report access."""
from pathlib import Path
import subprocess
root = Path(__file__).resolve().parents[1]
s = (root / 'src/NativePhone.cpp').read_text(encoding='utf-8').replace('//)HTML",R"HTML(\n', '')
cut = lambda a, b: s[s.index(a):s.index(b, s.index(a))]
js = cut('function lensPoint(', '\n') + '\n' + cut('function gridPhoto(', 'async function photoPixels(')
js += cut('function lightAimSignal(', 'function projectileMode(') + cut('function sunLabel(', 'function materialLabel(')
test = r'''
const A=require('assert');
// Photo of the grid through a lens: m is the lens, k the setting active while shooting.
function photo(m,k,{tilt=[0,0],turn=0,noise=6,w=1000,h=900,size=330,shift=[12,-9],glare=0,fringe=0,line:thick=.045}={}){
 const rgba=new Uint8ClampedArray(w*h*4);let seed=5;const random=()=>(seed=seed*16807%2147483647)/2147483647,c=Math.cos(turn),n=Math.sin(turn);
 for(let y=0;y<h;y++)for(let x=0;x<w;x++){
  let u=(x-w/2-shift[0])/size,v=(y-h/2-shift[1])/size;[u,v]=[c*u+n*v,-n*u+c*v];const q=1+tilt[0]*u+tilt[1]*v;u/=q;v/=q;const out=[0,0,0];
  for(let z=0;z<3;z++){let r=0,g=0;const s=1+(1-z)*fringe;  // the lens enlarges red and shrinks blue
  const p=Math.hypot(u,v)<1.55?lensPoint((u+1)/2,(v+1)/2,1,1,m):null;
  if(p&&p.every(t=>t>=0&&t<=1)){const a=p[0]*2-1,b=p[1]*2-1,f=1+k*(a*a+b*b),i=a*f*8/s,j=b*f*8/s;
   if(Math.abs(i)<=8.05&&Math.abs(j)<=8.05){const line=t=>Math.exp(-(((t-Math.round(t))/thick)**2)),li=line(i),lj=line(j),red=Math.max(Math.round(i)===0?li:0,Math.round(j)===0?lj:0),white=Math.max(Math.round(i)?li:0,Math.round(j)?lj:0);r=Math.max(red,white)*210;g=Math.max(white*(1-red),red*.25)*210;}}out[z]=z?g:r;}
  const o=(y*w+x)*4,shade=(1-.35*Math.hypot(u,v)**2/2),e=20+glare*x/w+noise*(random()-.5)*2;for(let z=0;z<3;z++)rgba[o+z]=out[z]*shade+e;rgba[o+3]=255;
 }
 return gridPhoto(rgba,w,h);
}
const flat=[1/8,1/8];
for(const [name,m,k,options] of [['plain screen',0,0,{}],['mild',.12,0,{}],['strong, tilted',.3,0,{tilt:[.05,-.04],turn:.09}],['already corrected',.22,.22,{turn:-.1}],['half corrected',.25,.1,{tilt:[-.05,.03],noise:14}],['barrel',-.1,0,{glare:40}]]){
 const fit=fitLens(gridCrossings(photo(m,k,options)),flat,k);A(fit,name+': grid not found');console.log(name,'true',m,'measured',fit.k.toFixed(3),'points',fit.points,'error',fit.error.toFixed(3));
 A(Math.abs(fit.k-m)<.02,name);A.equal(lensVerdict(fit),'',name);
}
for(const [m,fringe,options] of [[0,0,{}],[.2,.012,{noise:12}],[.15,-.02,{tilt:[.05,-.04],turn:.08}],[.3,.03,{}],[0,-.03,{line:.02}],[0,.035,{line:.02}]]){
 const p=photo(m,0,{...options,fringe}),found=gridCrossings(p),got=measureFringing(p,found);console.log('fringing true',fringe,'measured',got?.toFixed(4),'lens',fitLens(found,flat,0).k.toFixed(3));
 A(got!==null&&Math.abs(got-fringe)<.002);A(Math.abs(fitLens(found,flat,0).k-m)<.02);
}
// Photos without a usable grid must be refused.
const blank=new Uint8ClampedArray(400*300*4).fill(90);A.equal(gridCrossings(gridPhoto(blank,400,300)),null);A(lensVerdict(null).startsWith('Grid not found'));
let r=3;const mess=new Uint8ClampedArray(400*300*4).map(()=>(r=r*16807%2147483647)%256);A.notEqual(lensVerdict(fitLens(gridCrossings(gridPhoto(mess,400,300)),flat,0)),'');
A.notEqual(lensVerdict({k:.1,error:.2}),'');A.notEqual(lensVerdict({k:.6,error:.01}),'');
// Distortion center: found when it is off, silent when centered, tilted or noisy.
for(const [cx,cy,m,noise,hint] of [[0,0,.2,0,''],[.12,0,.2,0,'12% right'],[-.1,.08,.25,0,'10% left and 8% down'],[0,0,.2,.004,''],[.1,0,0,0,'']]){
 let q=9;const jitter=()=>((q=q*16807%2147483647)/2147483647-.5)*noise,points=[];
 for(let i=-7;i<=7;i++)for(let j=-7;j<=7;j++){if(!i||!j)continue;const a=i/8-cx,b=j/8-cy,f=1+m*(a*a+b*b),x=a*f,y=b*f,w=1+.08*x-.05*y;points.push({i,j,x:400+300*(x/w+jitter()),y:300+300*(y/w+jitter()),green:true});}
 const fit=fitLens(points,flat,0),said=centerHint(fit);console.log('center true',cx,cy,'measured',fit.center.x.toFixed(3),fit.center.y.toFixed(3),said?'hint':'silent');
 A(hint?said.includes(hint+' of the image center'):said==='',said);if(hint)A(Math.hypot(fit.center.x-cx,fit.center.y-cy)<.01);
}
// Spotlights.
A(lightAimSignal({aim:1,fov:60})[0]>.9);A.equal(lightAimSignal({aim:.5,fov:60})[0],.25);A(lightAimSignal({aim:.9,fov:60})[0]>.6);A.equal(lightAimSignal({})[0],0);A.equal(lightAimSignal({aim:-2,fov:60})[0],0);
// Sun.
A.equal(sunLabel([0,.8,.6]),'Sun: ahead, 37° high');A.equal(sunLabel([-.8,0,.6]),'Sun: left, 37° high');A.equal(sunLabel([0,-.8,.6]),'Sun: behind, 37° high');A.equal(sunLabel([0,.8,-.6]),'Sun: below the horizon');A.equal(sunLabel(null),'');A.equal(sunLabel([1,1,1]),'');
A(sceneSummary({materials:[{aimed:true},{}],lights:[1]}).startsWith('2 materials (1 '));A(sceneSummary({}).startsWith('0 materials'));
'''
subprocess.run(['node', '-e', js + test], check=True)
print('v128 lens, light and scene checks passed')
