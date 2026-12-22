from pathlib import Path
import subprocess
s=(Path(__file__).resolve().parents[1]/'src/NativePhone.cpp').read_text()
f=s[s.index('function centeredRegions('):s.index('function remoteCenter(')]
subprocess.run(['node','-e',f+'''const a=require('node:assert/strict');a.deepEqual(centeredRegions(2400,1080,[850,850,800,900]),[175,115,1400,90]);a.equal(centeredRegions(1000,900,[850,850,800,900]),null);a.equal(centeredRegions(2400,1080,[0,850,800,900]),null);'''],check=True)
assert 'path=="/remote-recenter"' in s
assert 'const localStop=()=>{' in s
print('Remote calibration geometry and source checks passed')
