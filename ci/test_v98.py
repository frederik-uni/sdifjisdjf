from pathlib import Path
import subprocess
s=(Path(__file__).resolve().parents[1]/'src/NativePhone.cpp').read_text()
f=s[s.index('function depthOccluded('):s.index('function occlusionEnabled(')]
subprocess.run(['node','-e',f+'''const a=require('assert'),e={side:32,samples:Array(1024).fill(10000),at:100,age:10};a(depthOccluded([.5,.5,.8],e,120,false));a(!depthOccluded([.5,.5,.1],e,120,false));a(!depthOccluded([.5,.5,.8],e,400,false));a(depthOccluded([.5,.5,.1],{...e,samples:Array(1024).fill(50000)},120,true));e.samples[16*32+16]=65535;a(!depthOccluded([.5,.5,.8],e,120,false));a(!depthOccluded([.5,.5,.8],null,120,false));'''],check=True)
assert 'X-Depth-Age-Ms' in s and 'depthOccluded(future' in s
print('v98 occlusion tests passed')
