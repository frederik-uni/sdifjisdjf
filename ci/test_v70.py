from pathlib import Path
import subprocess
s=Path('src/NativePhone.cpp').read_text()
q=s[s.index('function qmul'):s.index('function tunePose')]
f=s[s.index('function matchedShift'):s.index('function correctMatchedRoll')]
subprocess.run(['node','-e',q+f+'''const a=require('assert'),i=[1,0,0,0];a.deepStrictEqual(matchedShift(i,i,1,1),{x:0,y:0,roll:-0});a(Math.abs(matchedShift(i,qexp([0,0,.03]),1,1).x-.03)<1e-8);a(Math.abs(matchedShift(i,qexp([.03,0,0]),1,-1).y+.03)<1e-8);a.equal(matchedShift(i,qexp([.1,0,0]),1,1),null);a.equal(matchedShift(i,qexp([.04,0,0]),1,2),null);a.equal(matchedShift(i,i,3,1),null);a.equal(matchedShift([0,0,0,0],i,1,1),null);'''],check=True)
assert "'shiftReproject','shiftYaw','shiftPitch'" in s
assert 'serial===frameSerial' in s and 'lensK(e)===0' in s
print('v70 screen shift tests passed')
