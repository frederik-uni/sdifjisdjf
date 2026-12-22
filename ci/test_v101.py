from pathlib import Path
import subprocess
s=(Path(__file__).resolve().parents[1]/'src/NativePhone.cpp').read_text()
f=s[s.index('function perspectiveFlow'):s.index('function residualAcceleration')]
subprocess.run(['node','-e',f+'''const a=require('assert');let vs=Array.from({length:9},(_,i)=>{let x=.2+i%3*.3,y=.2+Math.floor(i/3)*.3;return {x,y,vx:.25*(1+4*(x-.5)**2),vy:.25*4*(x-.5)*(y-.5)}});let out=perspectiveFlow(vs,[0,0,.05],.1,1,1);a(out.every(v=>Math.hypot(v.vx,v.vy)<1e-8));a.strictEqual(perspectiveFlow(vs,[0,0,-.05],.1,1,1),vs);a.strictEqual(perspectiveFlow(vs,null,.1,1,1),vs);a.strictEqual(perspectiveFlow(vs,[0,0,.05],.1,1,0),vs);let mixed=vs.map(v=>({...v}));mixed[0].vx+=1;a(Math.abs(perspectiveFlow(mixed,[0,0,.05],.1,1,1)[0].vx-1)<1e-8);'''],check=True)
print('v101 perspective checks passed')
