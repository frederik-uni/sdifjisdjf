from pathlib import Path
import subprocess,tempfile
root=Path(__file__).resolve().parents[1]
s=(root/'src/NativePhone.cpp').read_text()
f=s[s.index('double poseDelta('):s.index('// Encode on the HTTP worker')]
with tempfile.TemporaryDirectory() as d:
 p=Path(d)/'test.cpp'; p.write_text('#include <array>\n#include <cmath>\n#include <algorithm>\n#include <cassert>\n'+f+'\nint main(){assert(poseDelta({1,0,0,0},{-1,0,0,0})<1e-6);assert(std::abs(poseDelta({1,0,0,0},{0,1,0,0})-180)<1e-6);assert(poseDelta({0,0,0,0},{1,0,0,0})==-1);}')
 subprocess.run(['g++','-std=c++17',str(p),'-o',str(Path(d)/'test')],check=True);subprocess.run([str(Path(d)/'test')],check=True)
assert 'slot.pose=pose' in s and 's.pairPose=s.eyePose' in s and 's.eyePose[slot.right?1:0]=slot.pose' in s
assert (root/'src/GameEventHandler.cpp').read_text().count('swapChain, renderLeft, pairHead))')==2
print('v47 pose metadata tests passed')
