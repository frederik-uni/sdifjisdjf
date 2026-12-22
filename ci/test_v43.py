from pathlib import Path
import subprocess
s=(Path(__file__).resolve().parents[1]/'src/NativePhone.cpp').read_text()
code=s[s.index('function environmentalLight('):s.index('const flowState=')]
subprocess.run(['node','-e',code+'''const a=require('node:assert/strict');let l=new Float32Array(64);a.equal(environmentalLight(l,8,8,.75).length,0);l[0]=1;let r=environmentalLight(l,8,8,.75);a.equal(r.length,1);a.equal(r[0].x,.0625);a.equal(r[0].weight,.25);a.equal(environmentalLight(l,7,8,.75).length,0);l[0]=NaN;a.equal(environmentalLight(l,8,8,.75).length,0);'''],check=True)
assert 'id="lightThreshold"' in s and '"lightThreshold"' in s
print('v43 light tests passed')
