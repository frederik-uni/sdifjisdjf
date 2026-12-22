from pathlib import Path
import subprocess
s=(Path(__file__).resolve().parents[1]/'src/NativePhone.cpp').read_text()
js=s[s.index('function parseDepthPacket'):s.index('const remotePanel=')]
subprocess.run(['node','-e',js+'''const a=require('assert');for(const side of [32,64,128]){let d=Array(side*side).fill(.5),i=side+1; a.deepEqual(depthGeometry(d,side,i,.5).normal,[ -0,-0,1]);a.equal(depthGeometry(d,side,0,.5),null);d[i+1]=.8;let g=depthGeometry(d,side,i,.5);a(g.normal[0]<0);a(g.foreground>.29);a.equal(g.background,0);d[i-1]=NaN;a.equal(depthGeometry(d,side,i,.5),null);let samples=Array(side*side).fill(1000);samples[i+1]=60000;let v=depthVisualize(samples,5,100,false,false,'boundary',1);a(v[i*4]>0);a.equal(v[i*4+2],0);a.equal(depthVisualize(samples,5,100,false,false,'surface',1).length,side*side*4);samples[i]=65535;a.deepEqual(Array.from(depthVisualize(samples,5,100,false,false,'surface',1).slice(i*4,i*4+4)),[255,0,255,255]);}'''],check=True)
print('Depth slope and boundary tests passed')
