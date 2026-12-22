from pathlib import Path
import subprocess
s=(Path(__file__).resolve().parents[1]/'src/NativePhone.cpp').read_text()
js=s[s.index('function parseDepthPacket'):s.index('const remotePanel=')]
subprocess.run(['node','-e',js+'''const a=require('assert');for(let side of [32,64,128]){let p=parseDepthPacket(new ArrayBuffer(8+2*side*side));a.equal(p.side,side);p.samples[side-1]=65534;let v=depthVisualize(p.samples,5,100,false,false,'contour',1);a.equal(v.length,4*side*side);a.equal(v[side*4],0);}a.throws(()=>parseDepthPacket(new ArrayBuffer(10)));'''],check=True)
assert 'dr.side=s.depthSide' in s and '1000/s.depthHz' in s
assert "remotePost('/depth-config','&side='" in s
print('Variable depth grid tests passed')
