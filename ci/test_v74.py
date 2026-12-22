from pathlib import Path
import subprocess
s=Path('src/NativePhone.cpp').read_text()
f=s[s.index('function jpegSample'):s.index('let battery=null;')]+s[s.index('function batteryCode'):s.index('if(typeof navigator.getBattery')]+s[s.index('function batteryLabel'):s.index('function currentPresentation')]
subprocess.run(['node','-e',f+'''const a=require('assert');let p=jpegSample(null,'1:1',0);p=jpegSample(p,'1:1',500);p=jpegSample(p,'1:2',1000);a.equal(p.fps,1);a.equal(p.gaps,1);a.equal(jpegSample(p,'2:1',1100).fps,0);a.equal(jpegSample(p,'bad',1200),null);a.equal(jpegSample(p,'1:3',5000).fps,0);a.equal(batteryCode({level:0,charging:false}),1);a.equal(batteryCode({level:1,charging:true}),202);a.equal(batteryLabel(202),'100% charging');a.equal(batteryLabel(0),'unavailable');a.equal(batteryCode({level:NaN}),0);'''],check=True)
assert 'X-PhoneVR-Pair: {}:{}' in s and 'r.headers.get("X-PhoneVR-Pair")' in s and 'online?headBattery:0' in s
print('v74 targeted checks passed')
