from pathlib import Path
import subprocess
s=(Path(__file__).resolve().parents[1]/'src/NativePhone.cpp').read_text()
code=s[s.index('function movementSignal('):s.index('function worldSignal(')]
subprocess.run(['node','-e',code+"""const a=require('node:assert/strict');let v={tracked:true,vx:180,vy:240,vz:-100,approach:-150};a.equal(movementSignal(v,'locomotion'),1);a.equal(movementSignal(v,'vertical'),.5);a.equal(movementSignal(v,'retreat'),.5);a.equal(movementSignal({...v,tracked:false},'locomotion'),0);a.equal(movementSignal({tracked:true},'vertical'),0);a.equal(movementSignal({...v,approach:100},'retreat'),0);"""],check=True)
for id in ['mixLocomotion','mixVertical','mixRetreat']:
 assert f'id="{id}"' in s and f'"{id}"' in s
print('v42 movement tests passed')
