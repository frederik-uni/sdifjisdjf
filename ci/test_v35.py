from pathlib import Path
import subprocess
s=(Path(__file__).resolve().parents[1]/'src/NativePhone.cpp').read_text()
js=s[s.index('function depthDistance'):s.index('const remotePanel=')]
subprocess.run(['node','-e',js+'''\nconst a=require('assert');a.equal(depthShade(65535,5,100,false,false),null);a.equal(depthShade(65534,5,100,false,false),0);a.equal(depthShade(0,5,100,false,false),255);a.equal(depthShade(32767,5,100,false,false),128);'''],check=True)
for x in ['dr.right=right','eye.at=dr.captured','s.eyeDepth[dr.right?1:0]','d.getUint16(8+i*2,true)','eye.generation==s.generation','dr.device.Get()!=dev.Get()']:
 assert x in s,x
print('16-bit depth and eye routing checks passed')
