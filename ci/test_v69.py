from pathlib import Path
import subprocess
s=(Path(__file__).resolve().parents[1]/'src/NativePhone.cpp').read_text()
js=s[s.index('function qmul('):s.index('let priorSensor=')]
subprocess.run(['node','-e',js+'''
const assert=require('assert');const near=(a,b)=>assert(Math.abs(a-b)<1e-8);const id=[1,0,0,0];
let v=angularVelocity(id,qexp([0,0,.1]),20,null);near(v[2],.005);
near(angularVelocity(id,qexp([0,0,-.1]),20,v)[2],-.005);
assert.equal(angularVelocity(id,id,2,v),null);assert.equal(angularVelocity(id,id,151,v),null);
assert.equal(angularVelocity(id,qexp([0,0,1]),20,v),null);
near(qlog(predictPose(id,[0,0,.01],100))[2],Math.PI/12);
near(qlog(predictPose(id,v,20))[2],.1);
near(qlog(predictPose(id,v,0))[2],0);
near(angularVelocity(id,id,20,v)[2],0);
'''],check=True)
assert 'velocity:angularRate' in s and 'angle!==lastScreenAngle' in s
print('v69 tracking tests passed')
