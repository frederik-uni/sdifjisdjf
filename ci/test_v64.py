from pathlib import Path
import subprocess
root=Path(__file__).resolve().parents[1]
s=(root/'src/NativePhone.cpp').read_text()
f=s[s.index('function liveDepthFresh('):s.index('const liveDepthCache=')]
subprocess.run(['node','-e',f+'''const a=require('assert');let e={mode:'gray',reverse:false,at:100};a(liveDepthFresh(e,1600,'gray',false));a(!liveDepthFresh(e,1601,'gray',false));a(!liveDepthFresh(e,99,'gray',false));a(!liveDepthFresh(e,200,'color',false));a(!liveDepthFresh(e,200,'gray',true));a(!liveDepthFresh(null,200,'gray',false));'''],check=True)
assert 'drawLiveDepth(c,layout)' in s and 'drawLiveDepth(c,[...a.slice' in s
assert 'if(p=="/depth-packet")return !post;' in (root/'src/DeviceAccess.h').read_text()
print('v64 freshness and integration checks passed')
