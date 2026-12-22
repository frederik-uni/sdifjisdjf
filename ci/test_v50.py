from pathlib import Path
import subprocess
s=Path('src/NativePhone.cpp').read_text()
q=s[s.index('function qmul'):s.index('function tunePose')]
f=s[s.index('function matchedRoll'):s.index('function correctMatchedRoll')]
subprocess.run(['node','-e',q+f+'''const a=require('assert');a.equal(matchedRoll([1,0,0,0],[1,0,0,0]),0);a(Math.abs(matchedRoll([1,0,0,0],qexp([0,.05,0]))+.05)<1e-8);a.equal(matchedRoll([1,0,0,0],qexp([.05,0,0])),null);a.equal(matchedRoll([1,0,0,0],qexp([0,.2,0])),null);a.equal(matchedRoll([0,0,0,0],[1,0,0,0]),null);'''],check=True)
assert 'serial===frameSerial' in s and 'lastTime===m.mediaTime' in s and 'rollReproject' in s
print('v50 roll guard tests passed')
