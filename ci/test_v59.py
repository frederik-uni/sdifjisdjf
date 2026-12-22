from pathlib import Path
import subprocess
s=Path('src/NativePhone.cpp').read_text()
f=s[s.index('function adaptiveDecision'):s.index("el('streamPreset').onchange")]
subprocess.run(['node','-e',f+'''const a=require('assert');const old={id:'a',received:100,lost:0};const r={id:'a',packetsReceived:200,packetsLost:0,jitter:.01};a.equal(adaptiveDecision(old,r,4000,9000,0).next,4000);a.equal(adaptiveDecision(old,r,4000,9000,2).next,4320);a.equal(adaptiveDecision(old,{...r,packetsLost:20},4000,9000,0).next,2600);a.equal(adaptiveDecision(old,{...r,jitter:.05},4000,9000,0).next,3200);a.equal(adaptiveDecision(old,{...r,packetsReceived:100},4000,9000,0).next,2600);a.equal(adaptiveDecision(old,{...r,packetsReceived:1},4000,2000,2).next,2000);a.equal(adaptiveDecision(old,{...r,jitter:.1},500,9000,0).next,500);'''],check=True)
print('v59 adaptive decision passed')
