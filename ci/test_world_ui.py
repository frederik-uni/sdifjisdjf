from pathlib import Path
import subprocess
s=(Path(__file__).resolve().parents[1]/'src/NativePhone.cpp').read_text()
# Include the dispatch predicates and helpers without executing the browser polling loop.
code=s[s.index('function thermalPersistenceSignal('):s.index('function worldObjects(')]
code+=s[s.index('function blendSignals('):s.index('function drawWorld(')]
code+='''
const assert=require('node:assert/strict');
const actor={speed:300,approach:150,acceleration:-600,tracked:true,combat:false};
assert.equal(worldSignal(actor,'motion')[0],1);
assert.equal(worldSignal(actor,'approach')[0],.5);
assert.equal(worldSignal(actor,'acceleration')[0],1);
assert.equal(worldSignal(actor,'combat')[0],0);
assert.equal(worldSignal({...actor,tracked:false},'motion')[0],0);
assert.equal(worldSignal({...actor,combat:true},'combat')[0],1);
assert.equal(worldSignal(actor,'off')[0],0);
const identity=[1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1];
assert.deepEqual(projectActor({x:0,y:0,z:.5},identity),[.5,.5,.5]);
assert.deepEqual(projectActor({x:1,y:1,z:0},identity),[1,0,0]);
assert.equal(projectActor({x:2,y:0,z:.5},identity),null);
assert.equal(projectActor({x:0,y:0,z:-1},identity),null);
assert.equal(projectActor({x:0,y:0,z:.5},null),null);
const translated=identity.slice();translated[12]=.5;
assert.deepEqual(projectActor({x:0,y:0,z:.5},translated),[.75,.5,.5]);
'''
subprocess.run(['node','-e',code],check=True)
print('World signal mapping passed')
