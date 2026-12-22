from pathlib import Path
import subprocess
s=(Path(__file__).resolve().parents[1]/'src/NativePhone.cpp').read_text()
code=s[s.index('function encodeShared('):s.index('const opticalCalibrationIds=')]
code+='''
const assert=require('node:assert/strict');
const p={width:'850',gpu:true,preset:'owl',label:'é'};
assert.deepEqual(decodeShared(encodeShared(p)),p);
for(const v of ['', 'abz', 'a', '00'.repeat(12001)])assert.throws(()=>decodeShared(v));
'''
subprocess.run(['node','-e',code],check=True)
assert 'PhoneVR-shared.hex' in s and 'MoveFileExW(tmp.c_str(),file.c_str()' in s
assert 'const equipmentBox=' not in s
print('Shared settings codec and source checks passed')
