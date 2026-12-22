from pathlib import Path
import subprocess
s=(Path(__file__).resolve().parents[1]/'src/NativePhone.cpp').read_text()
f=s[s.index('function fullDepthMode('):s.index('function drawFullDepth(')]
subprocess.run(['node','-e',f+'''const a=require('assert');a(fullDepthMode('fullFog'));a(!fullDepthMode('fog'));a.deepStrictEqual(fullDepthCell(65535,false,1,'fullFog'),[0,0,0,0]);a.equal(fullDepthCell(65534,false,1,'fullFog')[3],1);a.equal(fullDepthCell(65534,true,1,'fullFog')[3],0);a.equal(fullDepthCell(32767,false,0,'fullColor')[3],0);a.equal(fullDepthCell(32767,false,1,'fullAcuity')[3],.5);'''],check=True)
print('Fullscreen depth signal tests passed')
