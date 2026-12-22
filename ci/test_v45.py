from pathlib import Path
import subprocess
s=(Path(__file__).resolve().parents[1]/'src/NativePhone.cpp').read_text()
js=s[s.index('function resizePresentation'):s.index('function paint(')]
subprocess.run(['node','-e',js+'''const a=require('assert');let c={width:100,height:200};a.equal(resizePresentation(c,100,200),false);a.equal(resizePresentation(c,200,100),true);a.deepEqual(c,{width:200,height:100});'''],check=True)
assert 'pc!==owner' in s and 'video.currentTime!==lastTime' in s and 'c.clearRect(0,0,view.width,view.height)' in s
print('v45 presentation tests passed')
