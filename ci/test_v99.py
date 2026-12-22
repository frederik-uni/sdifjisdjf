from pathlib import Path
import subprocess
s=(Path(__file__).resolve().parents[1]/'src/NativePhone.cpp').read_text()
f=s[s.index('function fullDepthMode('):s.index('function drawFullDepth(')]+s[s.index('function validDepthPlanes('):s.index('function depthShade(')]
subprocess.run(['node','-e',f+'''const a=require('assert'),p=[1,1000];a(fullDepthMode('fullBands'));a.deepEqual(distanceBand(0,false,p,1),distanceBand(65534,true,p,1));a.equal(distanceBand(65535,false,p,1)[3],0);a.equal(distanceBand(0,false,[0,1],1)[3],0);a.equal(distanceBand(0,false,p,0)[3],0);a.notDeepEqual(distanceBand(0,false,p,1),distanceBand(60000,false,p,1));'''],check=True)
assert 'opts.planes=packet.planes' in s
assert '<option value="fullSilhouette">' in s
subprocess.run(['node', '-e', f+'''
const a=require('assert'), opts={planes:[1,1000],strength:.5};
const grid=[0,63000,0,63000];
const draw=(i,g=grid,r=false,o=opts)=>fullDepthOverlay(g,2,i,r,o,'fullSilhouette');
a(fullDepthMode('fullSilhouette'));
a.equal(draw(0)[3],.5);
a.equal(draw(1)[3],0);
a.deepEqual(draw(0),draw(0,grid.map(v=>65534-v),true));
a.equal(draw(0,[0,65535,0,0])[3],0);
a.equal(draw(0,[1000,1000,1000,1000])[3],0);
a.equal(draw(1,[0,0,63000,0])[3],0); // No wrap from one row to the next.
a.equal(draw(0,grid,false,{...opts,planes:[0,1]})[3],0);
a.equal(draw(0,grid,false,{...opts,strength:0})[3],0);
'''],check=True)
assert '<option value="fullDistance">' in s
subprocess.run(['node', '-e', f+'''
const a=require('assert'), p=[1,1000];
a(fullDepthMode('fullDistance'));
a.equal(centerDepthLabel([0,0,50000,65535],2,p,false),'1.00 game units');
a.equal(centerDepthLabel([65534,65534,15534,65535],2,p,true),'1.00 game units');
a.equal(centerDepthLabel([0,0,65535,65535],2,p,false),'');
a.equal(centerDepthLabel([0,0,0,0],2,[0,1000],false),'');
'''],check=True)
print('v99 distance bands, depth silhouettes, and center readout passed')
