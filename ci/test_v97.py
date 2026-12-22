from pathlib import Path
import subprocess
s=(Path(__file__).resolve().parents[1]/'src/NativePhone.cpp').read_text()
f=s[s.index('function fullDepthMode('):s.index('function drawFullDepth(')]
subprocess.run(['node','-e',f+'''const a=require('assert'),o={strength:1,cutoff:.25},flat=Array(9).fill(10000),edge=[0,0,65534,0,0,65534,0,0,65534];
a(fullDepthMode('fullSurface'));a.equal(fullDepthOverlay(flat,3,4,false,o,'fullContour')[3],0);a.equal(fullDepthOverlay(edge,3,4,false,o,'fullContour')[3],1);a(fullDepthOverlay(edge,3,4,false,o,'fullSurface')[0]>128);a(fullDepthOverlay(edge,3,4,true,o,'fullSurface')[0]<128);a.equal(fullDepthOverlay(edge,3,5,false,o,'fullForeground')[3],1);a.equal(fullDepthOverlay(edge,3,4,false,o,'fullForeground')[3],0);edge[5]=65535;a.equal(fullDepthOverlay(edge,3,4,false,o,'fullContour')[3],0);a.equal(fullDepthOverlay(flat,3,4,false,{strength:0,cutoff:.25},'fullSurface')[3],0);'''],check=True)
assert 'fullDepthOverlay(packet.samples,packet.side,i,reverse,opts,mode)' in s
print('v97 depth overlay tests passed')
