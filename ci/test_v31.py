from pathlib import Path
import subprocess
s=(Path(__file__).resolve().parents[1]/'src/NativePhone.cpp').read_text()
code=s[s.index('function spatialStyle('):s.index('function drawProjected(')]
subprocess.run(['node','-e',code+'''const a=require('node:assert/strict');a.equal(spatialStyle(0,100,'size').radius,20);a.equal(spatialStyle(100,100,'size').radius,4);a.equal(spatialStyle(0,100,'rings').rings,4);a.equal(spatialStyle(100,100,'rings').rings,1);a.ok(Math.abs(spatialStyle(100,100,'fade').alpha-.15)<1e-9);a.equal(spatialStyle(12.6,100,'label').label,'13 u');a.equal(spatialStyle(NaN,100,'size'),null);a.equal(spatialStyle(-1,100,'size'),null);a.equal(spatialStyle(101,100,'size'),null);a.equal(spatialStyle(0,0,'size'),null);a.deepEqual(spatialActors([{distance:1},{distance:9},{distance:NaN},null,{distance:101}],100).map(x=>x.distance),[9,1]);'''],check=True)
print('V31 spatial tests passed')
