from pathlib import Path
import subprocess
s=Path('src/NativePhone.cpp').read_text()
f=s[s.index('function calibrationDocument'):s.index('let sharedBusy=false')]
subprocess.run(['node','-e',"const calibrationIds=['width','height'];function validateSettings(s){if(s.width<64)throw Error('bad');}"+f+"""const a=require('assert');let d=calibrationDocument({width:850,height:850,token:'secret'});a.deepEqual(readCalibration(d),{width:850,height:850});a.throws(()=>readCalibration({...d,settings:{width:850}}));a.throws(()=>readCalibration({...d,settings:{width:1,height:850}}));a.equal(settingsRevision(''),0);a.notEqual(settingsRevision('aa'),settingsRevision('ab'));a.match(connectionAdvice({online:false},1,false),/offline/);a.match(connectionAdvice({online:true,armed:true,ack:2},1,false),/waiting/);a.match(connectionAdvice({online:true,armed:true,ack:1},1,false),/received/);"""],check=True)
assert 'headAck=ack' in s and 'online?headAck:0' in s and "'&ack='+settingsRevision" in s
print('v73 targeted checks passed')
