from pathlib import Path
import subprocess
s=(Path(__file__).resolve().parents[1]/'src/NativePhone.cpp').read_text()
js=s[s.index('function compensateFlow'):s.index('function environmentalLight')]
subprocess.run(['node','-e',js+'''const a=require('assert');let v=[];for(let y of [.1,.5,.9])for(let x of [.1,.5,.9])v.push({x,y,vx:.2-.4*(y-.5)/2,vy:-.1+.4*(x-.5)*2});v.push({x:.3,y:.3,vx:1,vy:1});let r=compensateRotation(v,1,2);for(let q of r.slice(0,9))a(Math.hypot(q.vx,q.vy)<1e-8);a(Math.hypot(r[9].vx,r[9].vy)>.5);a.equal(compensateRotation(v,0,2),v);a.equal(compensateRotation(v,1,0),v);a(Math.abs(compensateRotation(v,.5,2)[0].vx-v[0].vx/2)<1e-8);'''],check=True)
assert 'id="flowRotation"' in s and '"flowRotation","lightThreshold"' in s
print('v44 rotation tests passed')
