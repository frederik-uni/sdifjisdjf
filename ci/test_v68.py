from pathlib import Path
import subprocess
s=(Path(__file__).resolve().parents[1]/'src/NativePhone.cpp').read_text()
js=s[s.index('function compensateFlow'):s.index('function environmentalLight')]
subprocess.run(['node','-e',js+'''const a=require('assert');let v=[];for(let y of [.1,.3,.7,.9])for(let x of [.1,.3,.7,.9])v.push({x,y,vx:.2+.6*(x-.5)-.4*(y-.5)/2,vy:-.1+.6*(y-.5)+.4*(x-.5)*2});v.push({x:.3,y:.3,vx:2,vy:2});let r=compensateSimilarity(v,1,2);for(let q of r.slice(0,16))a(Math.hypot(q.vx,q.vy)<1e-8);a(Math.hypot(r[16].vx,r[16].vy)>1);a.equal(compensateSimilarity(v,0,2),v);a.equal(compensateSimilarity(v,1,0),v);a.equal(compensateSimilarity(v.slice(0,3),1,2).length,3);let half=compensateSimilarity(v,.5,2);a(Math.abs(half[0].vx-v[0].vx/2)<1e-8);'''],check=True)
assert 'id="flowExpansion"' in s and '"flowExpansion"' in s and "expansion=el('flowExpansion').checked" in s
assert 'expansion?compensateSimilarity:rotation?compensateRotation:compensateFlow' in s
print('v68 similarity tests passed')
