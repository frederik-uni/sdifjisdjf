from pathlib import Path
import subprocess
s=(Path(__file__).resolve().parents[1]/"src/NativePhone.cpp").read_text()
f=s[s.index("function behaviorSignal("):s.index("function worldSignal(")]
subprocess.run(["node","-e",f+"""
const assert=require('assert');
assert.deepStrictEqual(behaviorSignal({attack:1},'behavior'),[1,'#ff2277']);
assert.deepStrictEqual(behaviorSignal({casting:1},'behavior'),[1,'#aa77ff']);
assert.equal(behaviorSignal({combat:true},'readiness')[0],.65);
assert.equal(behaviorSignal({stamina:-1},'exertion')[0],0);
assert.equal(behaviorSignal({stamina:.25},'exertion')[0],.75);
assert.equal(behaviorSignal({tracked:false,vx:300,vy:0},'behavior')[0],0);
assert.equal(behaviorSignal({tracked:true,vx:300,vy:0},'behavior')[0],1);
assert.equal(behaviorSignal({tracked:true,acceleration:600},'behavior')[0],1);
"""],check=True)
for mode in ('behavior','exertion','readiness'): assert f'value="{mode}"' in s
print('v63 behavior tests passed')
