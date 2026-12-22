from pathlib import Path
import subprocess
s=Path('src/NativePhone.cpp').read_text()
f=s[s.index('function presentationSample'):s.index('let presentationStats')]
subprocess.run(['node','-e',f+'''const a=require('assert');let p=presentationSample(null,100,1);a.equal(p.fps,0);let q=presentationSample(p,1100,31);a.equal(q.fps,30);a.equal(q.gaps,29);a.equal(presentationSample(q,1200,1).fps,0);a.equal(presentationSample(q,5000,50).fps,0);a.equal(presentationSample(q,NaN,50),null);a.equal(presentationSample(q,1200,-1),null);'''],check=True)
assert 'm.presentedFrames' in s and 'headFps=std::min' in s and 'j.pfps/10' in s
print('v71 presentation tests passed')
