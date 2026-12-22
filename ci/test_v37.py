from pathlib import Path
import subprocess
s=(Path(__file__).resolve().parents[1]/'src/NativePhone.cpp').read_text()
js=s[s.index('function validDepthPlanes'):s.index('function depthDistance')]
subprocess.run(['node','-e',js+'''const a=require('assert');a(validDepthPlanes([5,4096]));for(const p of [null,[],[0,1],[5,4],[1,Infinity],['1',2]])a(!validDepthPlanes(p));'''],check=True)
assert '/depth-planes' in s and 'not frame matched' in s
print('Projection validation passed')
