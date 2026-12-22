from pathlib import Path
import subprocess
root=Path(__file__).resolve().parents[1]
s=(root/'src/NativePhone.cpp').read_text()
f=s[s.index('function creatureSignal('):s.index('function behaviorSignal(')]
subprocess.run(['node','-e',f+'''
const a=require('assert');
a.equal(creatureSignal({raceId:0},'raceSignature')[0],0);
a.deepStrictEqual(creatureSignal({raceId:123},'raceSignature'),creatureSignal({raceId:123},'raceSignature'));
a.equal(creatureSignal({tracked:false},'gait')[0],0);
a.equal(creatureSignal({tracked:true,vx:0,vy:0,vz:0},'gait')[1],'#777777');
a.equal(creatureSignal({tracked:true,vx:50,vy:0,vz:0},'gait')[1],'#55ddaa');
a.equal(creatureSignal({tracked:true,vx:400,vy:0,vz:0},'gait')[0],1);
a.equal(creatureSignal({tracked:true,vx:0,vy:0,vz:300},'gait')[1],'#aa88ff');
a.equal(creatureSignal({tracked:true,vx:100,vy:0,vz:0,turn:Math.PI},'turning')[0],1);
a.equal(creatureSignal({tracked:true,vx:100,vy:0,vz:0,turn:-1},'turning')[0],0);
'''],check=True)
assert 'actor->GetRace()' in (root/'src/WorldSignals.cpp').read_text()
print('v86 perception logic passed')
