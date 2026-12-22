from pathlib import Path
import subprocess
s=Path('src/NativePhone.cpp').read_text()
f=s[s.index('function opticalCoefficient('):s.index('function lensK(')]
subprocess.run(['node','-e',f+'''const a=require('assert');a.equal(opticalCoefficient(.2,.1,-.2,false,1),.2);a.equal(opticalCoefficient(.2,.1,-.2,true,0),.1);a.equal(opticalCoefficient(.2,.1,-.2,true,1),-.2);a.equal(opticalCoefficient(9,0,0,false,0),.5);a.equal(opticalCoefficient(NaN,0,0,false,0),0);'''],check=True)
assert 'let k=lensK(e)' in s and s.count('lensK(e)')>=6
assert "'independentOptics','leftDistortion','rightDistortion'" in s
print('v58 independent optical coefficients passed')
