from pathlib import Path
import subprocess
s=Path('src/NativePhone.cpp').read_text()
f=s[s.index('function lightSourceSignal'):s.index('function projectileMode')]
subprocess.run(['node','-e',f+'''const a=require('assert');a.equal(lightSourceSignal({light:true,distance:0})[0],1);a.equal(lightSourceSignal({light:true,distance:1024})[0],.5);a.equal(lightSourceSignal({light:true,distance:4096})[0],.15);for(const d of [-1,Infinity,NaN,4097])a.equal(lightSourceSignal({light:true,distance:d})[0],0);a.equal(lightSourceSignal({distance:0})[0],0);'''],check=True)
assert 'worldsignals::request(lights==1,projectiles==1)' in s
assert 'spatialActors(worldObjects(mode),range)' in s
assert 'for(let actor of worldObjects(mode))' in s
n=Path('src/WorldSignals.cpp').read_text()
assert 'if(lights&&player&&player->GetParentCell())' in n
assert '++visited>4096||count>=64' in n
assert 'AddTask([lights,projectiles]' in n
print('v61 light signal checks passed')
