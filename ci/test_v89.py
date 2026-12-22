from pathlib import Path
import subprocess
s=Path('src/NativePhone.cpp').read_text()
f=s[s.index('function sensorySignal'):s.index('function worldSignal')]
d=s[s.index('function depthDistance'):s.index('function depthVisualize')]+s[s.index('function depthVisualize'):s.index('function depthVisualize')+s[s.index('function depthVisualize'):].index('return out;')+len('return out;')]+ '}'
subprocess.run(['node','-e',f+d+'''const a=require('assert');
a.equal(sensorySignal({distance:0,speed:350,tracked:true},'movementSound')[0],1);
a.equal(sensorySignal({distance:0,speed:350},'movementSound')[0],0);
a.equal(sensorySignal({distance:700},'scentProximity')[0],.5);
a.equal(sensorySignal({distance:NaN},'scentProximity')[0],0);
let p=Array(1024).fill(0);p[1]=65535;let o=depthVisualize(p,1,4096,false,false,'echoBands',1);a.equal(o[2],255);a.equal(o[4],255);a.equal(o[5],0);a.equal(depthVisualize(p,1,4096,false,false,'echoBands',0)[2],0);'''],check=True)
print('v89 sensory proxy tests passed')
