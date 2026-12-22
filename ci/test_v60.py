from pathlib import Path
import subprocess
s=Path('src/NativePhone.cpp').read_text()
f=s[s.index('function diagnosticFields'):s.index('function encodeShared')]
subprocess.run(['node','-e',f+'''const a=require('assert');a.deepEqual(diagnosticFields({active:true,width:850,token:'secret',bad:Infinity},['active','width','bad']),{active:true,width:850});a.deepEqual(diagnosticFields(null,['width']),{});'''],check=True)
assert "remotePost('/profiles','&base='+base+'&data='+hex)" in s
assert 'Presets changed; reload and retry' in s
assert 'validateSettings(data);let current=await api' in s
assert 'p=="/shared-backup"' in Path('src/DeviceAccess.h').read_text()
print('v60 diagnostics and recovery checks passed')
