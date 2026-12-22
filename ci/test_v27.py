from pathlib import Path
import subprocess
s=(Path(__file__).resolve().parents[1]/'src/NativePhone.cpp').read_text()
js=s[s.index('function qmul('):s.index('let priorSensor=')]
subprocess.run(['node','-e',js+'''
const assert=require('assert');const c={predict:20,gain:[1,1,1],dead:0,limit:180};
const near=(a,b)=>assert(Math.abs(a-b)<1e-8);
let q=qexp([0,0,.1]);near(qlog(q)[2],.1);near(qlog(q.map(x=>-x))[2],.1);
near(qlog(tunePose(q,[1,0,0,0],20,0,c))[2],.2);
near(qlog(tunePose(q,null,0,0,{...c,dead:10}))[2],0);
near(qlog(tunePose(q,null,0,0,{...c,limit:3}))[2],Math.PI/60);
near(qlog(smoothPose([1,0,0,0],q,25,25))[2],.1*(1-Math.exp(-1)));
near(Math.hypot(...tunePose(q,null,0,0,c)),1);
'''],check=True)
for id in ['trackHz','trackSmooth','trackPredict','trackYaw','trackPitch','trackRoll','trackLimit','trackDead']:
 assert f'id="{id}"' in s and repr(id) in s.split('const settingsIds=',1)[1].split(';',1)[0]
print('v27 quaternion and settings tests passed')
