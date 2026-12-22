from pathlib import Path
import subprocess
s=(Path(__file__).resolve().parents[1]/'src/NativePhone.cpp').read_text()
js=s[s.index('function depthDistance'):s.index('const remotePanel=')]
subprocess.run(['node','-e',js+'''\nconst assert=require('assert');assert.equal(depthDistance(0,5,100,false),5);assert(Math.abs(depthDistance(1,5,100,false)-100)<1e-8);assert.equal(depthDistance(1,5,100,true),5);assert(Number.isNaN(depthDistance(.5,100,5,false)));assert.equal(depthShade(65535,5,100,false,false),null);assert.equal(depthShade(0,5,100,false,false),255);'''],check=True)
assert 'eye.generation==s.generation' in s and 'grid.fill(255)' in s
print('Depth visualization tests passed')
