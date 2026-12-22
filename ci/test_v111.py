from pathlib import Path
import subprocess
s=(Path(__file__).resolve().parents[1]/'src/NativePhone.cpp').read_text()
f=s[s.index('function visiblePrimitive('):s.index('function drawProjected(')]
subprocess.run(['node','-e',f+'''const assert=require('assert');
assert(visiblePrimitive(0,0,100,100));
assert(visiblePrimitive(-24,50,100,100,24));
assert(!visiblePrimitive(-25,50,100,100,24));
assert(!visiblePrimitive(50,150,100,100));
assert(!visiblePrimitive(NaN,0,100,100));
assert(!visiblePrimitive(0,0,0,100));
assert(!visiblePrimitive(0,0,100,100,-1));'''],check=True)
assert "!el('worldTrails').checked&&!visiblePrimitive" in s
assert 'visiblePrimitive(p[0],p[1],rw,rh,24)' in s
print('v111 overlay visibility checks passed')
