from pathlib import Path
import subprocess
s=Path('src/NativePhone.cpp').read_text()
js=s[s.index('function qmul'):s.index('function tunePose')]+s[s.index('function warpRotation'):s.index('let perspectiveGPU')]
subprocess.run(['node','-e',js+'''const a=require('assert');let I=[1,0,0,0];a.deepEqual(warpRay(I,.2,.3,2),[.2,.3]);a.equal(warpRotation(I,qexp([.2,0,0])),null);a.equal(warpRotation([0,0,0,0],I),null);let q=warpRotation(I,qexp([0,0,.05]));let p=warpRay(q,0,0,1);a(Math.abs(p[0]-Math.tan(.05))<1e-8);a(Math.abs(p[1])<1e-8);a.deepEqual(warpRotation(I,I),I);'''],check=True)
assert "return perspectiveCorrect(canvas,a,poses,current)" in s
print('v104 ray tests passed')
