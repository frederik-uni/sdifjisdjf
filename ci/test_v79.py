from pathlib import Path
import subprocess
s=Path('src/NativePhone.cpp').read_text()
f=s[s.index('function residualAcceleration'):s.index('function environmentalLight')]
subprocess.run(['node','-e',f+'''const a=require('assert');let raw=[{x:.6,y:.5,vx:1,vy:0}],res=[{x:.6,y:.5,vx:.2,vy:0}],old=[{x:.5,y:.5,vx:.1,vy:0}];a(Math.abs(residualAcceleration(raw,res,old,.1,64,64)[0].acc-1)<1e-8);a.equal(residualAcceleration(raw,res,null,.1,64,64)[0].acc,null);a.equal(residualAcceleration(raw,res,old,1,64,64)[0].acc,null);a.equal(residualAcceleration(raw,res,[{x:0,y:0,vx:0,vy:0}],.1,64,64)[0].acc,null);'''],check=True)
g=s[s.index('function createGPU'):s.index('el("resetPerception").onclick')]
assert 'getImageData' not in g and 'readPixels' not in g
assert '[meterA,meterB]=[meterB,meterA]' in g and "i('exposureTex',4)" in g
assert "mode==='acceleration'?s.accVectors" in s
print('v79 residual acceleration and GPU exposure source checks passed')
