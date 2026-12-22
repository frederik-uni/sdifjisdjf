from pathlib import Path
import subprocess
s=Path('src/NativePhone.cpp').read_text()
f=s[s.index('function adaptiveFPS'):s.index('let adaptFPS=')]
subprocess.run(['node','-e',f+'''const a=require('assert');a.equal(adaptiveFPS(30,60,'Congestion or stall'),21);a.equal(adaptiveFPS(30,60,'Congestion'),25);a.equal(adaptiveFPS(10,60,'Congestion'),10);a.equal(adaptiveFPS(29,30,'Recovery'),30);a.equal(adaptiveFPS(40,20,'Stable'),20);a.equal(adaptiveFPS(10,60,'Manual'),60);'''],check=True)
assert 'if(path=="/frame")s.expires=' in s
assert 'if(old!=base)' in s
assert 'settingsIds.includes(e.target.id)' in s
assert 'p=="/preview"' in Path('src/DeviceAccess.h').read_text()
assert 'session->fps=fps' in Path('src/VideoStream.cpp').read_text()
print('v77 pacing and integration checks passed')
