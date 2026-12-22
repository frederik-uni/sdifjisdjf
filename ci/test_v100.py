from pathlib import Path
import subprocess
s=(Path(__file__).resolve().parents[1]/'src/NativePhone.cpp').read_text()
f=s[s.index('function validFrameMatch'):s.index('function matchedRoll')]+s[s.index('function qmul'):s.index('function angularVelocity')]+s[s.index('function flowPoseDelta'):s.index('function residualAcceleration')]
subprocess.run(['node','-e',f+'''const a=require('assert');let p={generation:1,sequence:1,rtpTimestamp:1,poses:[[1,0,0,0],[1,0,0,0]]},q={...p,sequence:2,rtpTimestamp:2,poses:[qexp([0,-.05,0]),p.poses[1]]};let d=flowPoseDelta(p,q,0,.1);a(Math.abs(d[1]+.05)<1e-8);a.equal(flowPoseDelta(p,{...q,generation:2},0,.1),null);a.equal(flowPoseDelta(p,q,0,1),null);let vs=Array.from({length:9},(_,i)=>{let x=.2+(i%3)*.3,y=.2+Math.floor(i/3)*.3;return {x,y,vx:-.5*(y-.5),vy:.5*(x-.5)}});let out=poseRollFlow(vs,d,.1,1,1);a(out.every(v=>Math.hypot(v.vx,v.vy)<1e-8));a.strictEqual(poseRollFlow(vs,[0,.05,0],.1,1,1),vs);a.strictEqual(poseRollFlow(vs,null,.1,1,1),vs);'''],check=True)
print('v100 pose-guided roll checks passed')
