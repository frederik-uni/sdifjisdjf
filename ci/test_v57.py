from pathlib import Path
import subprocess
s=Path('src/NativePhone.cpp').read_text()
f=s[s.index('function migrateProfile('):s.index('function loadSettings(')]
subprocess.run(['node','-e',f+'''function validateSettings(x){if(!x||!x.width)throw Error('invalid')}const a=require('assert');a.deepEqual(migrateProfile({schema:6,settings:{width:850}}),{width:850});a.deepEqual(migrateProfile({schema:7,settings:{width:850}}),{width:850});a.throws(()=>migrateProfile({schema:8,settings:{width:850}}));a.throws(()=>migrateProfile({schema:7}));'''],check=True)
assert "'&base='+lastShared" in s and 'if(old!=base)' in s and 'bak+=L".bak"' in s
print('v57 migration and conflict source checks passed')
