from pathlib import Path
import subprocess
s=Path('src/NativePhone.cpp').read_text()
f=s[s.index('function validFrameMatch'):s.index('function perceive')]
subprocess.run(['node','-e',f+'''const a=require('assert');let f={rtpTimestamp:4294967295,sequence:1,generation:2,poses:[[1,0,0,0],[1,0,0,0]]};a(validFrameMatch(f,4294967295));a(!validFrameMatch(f,0));a(!validFrameMatch(null,0));f.poses[0]=[0,0,0,0];a(!validFrameMatch(f,4294967295));'''],check=True)
assert 'frameHistory.size()>128' in s and 'frameHistory.clear()' in s and 'f.rtp==requested&&f.generation==s.generation' in s
print('v49 metadata matching tests passed')
