from pathlib import Path
import subprocess
root=Path(__file__).resolve().parents[1]
s=(root/'src/NativePhone.cpp').read_text()
# Include the dispatch predicates and helpers without executing the browser polling loop.
code=s[s.index('function thermalPersistenceSignal('):s.index('function worldObjects(')]
code+=s[s.index('function blendSignals('):s.index('function projectActor(')]
subprocess.run(['node','-e',code+'''const a=require('node:assert/strict');a.equal(worldSignal({casting:1},'casting')[0],1);a.equal(worldSignal({casting:-1},'casting')[0],0);a.equal(worldSignal({},'casting')[0],0);'''],check=True)
assert 'OMGetRenderTargets(0,nullptr,view.GetAddressOf())' in s
assert '"mixCasting"' in s
print('V32 casting and depth probe source checks passed')
