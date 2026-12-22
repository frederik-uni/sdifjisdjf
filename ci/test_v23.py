from pathlib import Path
import subprocess
s=(Path(__file__).resolve().parents[1]/'src/NativePhone.cpp').read_text()
fn=s[s.index('function validRemoteMode('):s.index('async function remotePost(')]
subprocess.run(['node','-e',fn+'''const a=require('node:assert/strict');for(const n of [0,1,2])a.equal(validRemoteMode(n),true);for(const n of [-1,3,1.5,'1',null,NaN])a.equal(validRemoteMode(n),false);'''],check=True)
for marker in ['path=="/headset-status"','path=="/remote-mode"','std::chrono::seconds(4)','if(remoteMode!==1&&active){localStop();}','if(!headsetArmed||!sharedReady)return;','remoteMode===1&&wanted']:
    assert marker in s,marker
print('Remote mode validation and source checks passed')
