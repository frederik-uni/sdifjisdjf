from pathlib import Path
import subprocess
s=(Path(__file__).resolve().parents[1]/'src/NativePhone.cpp').read_text()
# Include the dispatch predicates and helpers without executing the browser polling loop.
code=s[s.index('function thermalPersistenceSignal('):s.index('function worldObjects(')]
code+=s[s.index('function blendSignals('):s.index('function projectActor(')]
code+='''
const assert=require('node:assert/strict');
assert.deepEqual(blendSignals([[1,'#ff0000'],[1,'#0000ff']]),[1,'#800080']);
assert.deepEqual(blendSignals([[0,'#ff0000']]),[0,'#ffffff']);
assert.deepEqual(blendSignals([[.5,'#ff0000'],[.5,'#ff0000']]),[.75,'#ff0000']);
assert.equal(worldSignal({hostile:true,tracked:true,approach:150},'threat')[0],.5);
assert.equal(worldSignal({hostile:false,tracked:true,approach:150},'threat')[0],0);
assert.equal(worldSignal({hostile:true},'hostility')[0],1);
'''
subprocess.run(['node','-e',code],check=True)
print('V28 signal tests passed')
