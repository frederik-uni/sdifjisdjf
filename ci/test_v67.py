from pathlib import Path
import subprocess
s=(Path(__file__).resolve().parents[1]/'src/NativePhone.cpp').read_text()
f=s[s.index('function depthDistance('):s.index('const remotePanel=')]
subprocess.run(['node','-e',f+'''const a=require('assert');a.equal(depthLayer(.1,.25),0);a.equal(depthLayer(.4,.25),1);a.equal(depthLayer(.9,.25),2);a.equal(depthLayer(NaN,.25),-1);let d=Array(1024).fill(.4),i=528;a.deepEqual(occlusionCue(d,32,i,1),[0,0]);d[i+1]=.8;a.deepEqual(occlusionCue(d,32,i,1),[1,0]);d[i-1]=.1;a.deepEqual(occlusionCue(d,32,i,1),[1,1]);d[i-32]=NaN;a.equal(occlusionCue(d,32,i,1),null);a.equal(occlusionCue(d,32,0,1),null);let samples=new Uint16Array(1024).fill(1000);let pix=(m)=>Array.from(depthVisualize(samples,1,4096,false,false,m,1).slice(i*4,i*4+4));a.deepEqual(pix('layers'),[255,190,70,255]);a.deepEqual(pix('occlusion'),[0,0,0,255]);samples[i+1]=60000;a.deepEqual(pix('occlusion'),[255,0,0,255]);samples[i]=65535;a.deepEqual(pix('layers'),[255,0,255,255]);'''],check=True)
select=s.split('id="liveDepth"',1)[1].split('</select>',1)[0]
for mode in ['layers','occlusion']:assert f'value="{mode}"' in select
print('v67 tests passed')
