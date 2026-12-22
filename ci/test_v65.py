from pathlib import Path
import subprocess
s=(Path(__file__).resolve().parents[1]/'src/NativePhone.cpp').read_text()
f=s[s.index('function foregroundSignal('):s.index('const remotePanel=')]
subprocess.run(['node','-e',f+'''const a=require('assert');a.equal(foregroundSignal(0,.25,1),255);a.equal(foregroundSignal(.25,.25,1),0);a.equal(foregroundSignal(.5,.25,0),127.5);let d=new Uint16Array(1024).fill(32767);d[0]=65535;for(let mode of ['foreground','fog','acuity']){let out=depthVisualize(d,1,4096,false,false,mode,1,.25);a.equal(out.length,4096);a.deepEqual(Array.from(out.slice(0,4)),[255,0,255,255]);}a.equal(depthVisualize(d,1,4096,false,false,'foreground',1,.25)[4],0);'''],check=True)
assert 'opts.key!==liveDepthOptions().key' in s
assert 'reverse,liveDepthOptions().key)' in s
print('v65 depth transformation tests passed')
