from pathlib import Path
import subprocess,sys
root=Path(__file__).resolve().parents[1]
s=(root/'src/NativePhone.cpp').read_text()
code=s[s.index('function lensPoint('):s.index('function lensK(')]
code+='''
const assert=require('node:assert/strict');
for(const k of [-.2,0,.4]) for(const u of [-.4,0,.4]){
 let v=.2,f=1+k*(u*u+v*v),p=lensPoint((u*f+1)*400,(v*f+1)*300,800,600,k);
 assert.ok(Math.abs(p[0]-(u+1)*400)<.001);assert.ok(Math.abs(p[1]-(v+1)*300)<.001);
}
assert.equal(lensPoint(800,600,800,600,-.3),null);
'''
subprocess.run(['node','-e',code],check=True)
print('V20 lens tests passed')
