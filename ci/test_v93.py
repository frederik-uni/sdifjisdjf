from pathlib import Path
import subprocess
s=Path('src/NativePhone.cpp').read_text()
js=s[s.index('function bufferTarget('):s.index('let bufferHint=')]
subprocess.run(['node','-e',js+'''
const a=require('assert');a.equal(bufferTarget(0,.1,.1),20);a.equal(bufferTarget(80,0,0),75);a.equal(bufferTarget(20,NaN,0),20);a.equal(bufferTarget(80,1,1),80);a.equal(applyBufferHint({},20),false);let r={jitterBufferTarget:null};a.equal(applyBufferHint(r,20),true);a.equal(r.jitterBufferTarget,20);a.equal(applyBufferHint({set jitterBufferTarget(v){throw Error()}},20),false);
'''],check=True)
print('v93 buffer policy passed')
