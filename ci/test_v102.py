from pathlib import Path
import subprocess
s=(Path(__file__).resolve().parents[1]/'src/NativePhone.cpp').read_text()
js=s[s.index('function qmul('):s.index('let priorSensor=')]+s[s.index('function sensorDiscontinuity('):s.index('function sensor(e)')]
subprocess.run(['node','-e',js+'''
const assert=require('assert'),id=[1,0,0,0];
assert(!sensorDiscontinuity(id,qexp([.1,0,0]),20));
assert(sensorDiscontinuity(id,qexp([1,0,0]),20));
assert(sensorDiscontinuity(id,id,251));
assert(!sensorDiscontinuity(null,id,1000));
let base=qexp([.1,.2,0]),last=qexp([.2,.3,.1]),next=qexp([1,0,.2]);
let relative=qmul(qinv(base),last),newBase=qnorm(qmul(next,qinv(relative)));
assert(Math.hypot(...qlog(qmul(qinv(relative),qmul(qinv(newBase),next))))<1e-8);
'''],check=True)
assert 'if(sensorDiscontinuity(lastPose,next,now-lastSensor))' in s
print('v102 discontinuity tests passed')
