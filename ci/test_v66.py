from pathlib import Path
import subprocess
s=(Path(__file__).resolve().parents[1]/'src/NativePhone.cpp').read_text()
f=s[s.index('function depthDistance('):s.index('const remotePanel=')]
subprocess.run(['node','-e',f+'''const a=require('assert'),side=32,i=16*32+16;
let d=new Array(1024).fill(.5);a.deepEqual(depthGeometry(d,side,i,.5).normal,[ -0,-0,1]);a.equal(depthGeometry(d,side,i,.5).jump,0);a.equal(depthGeometry(d,side,0,.5),null);
d[i+1]=.8;let g=depthGeometry(d,side,i,.5);a(g.normal[0]<0);a(g.foreground>.29);a.equal(g.background,0);d[i-1]=.2;a(depthGeometry(d,side,i,.5).background>.29);d[i-32]=NaN;a.equal(depthGeometry(d,side,i,.5),null);
let samples=new Uint16Array(1024).fill(32767);let pixel=(mode)=>Array.from(depthVisualize(samples,1,4096,false,false,mode,.5).slice(i*4,i*4+4));a.deepEqual(pixel('relief'),[0,0,0,255]);a.deepEqual(pixel('surface'),[128,128,255,255]);samples[i+1]=50000;a(pixel('relief')[0]>0);a(pixel('boundary')[0]>0);samples[i+1]=65535;a.deepEqual(pixel('relief'),[90,90,90,255]);'''],check=True)
select=s.split('id="liveDepth"',1)[1].split('</select>',1)[0]
for mode in ['surface','boundary','relief']:assert f'value="{mode}"' in select
print('v66 geometry and headset mode checks passed')
