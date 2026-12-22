from pathlib import Path
import subprocess
s=Path('src/NativePhone.cpp').read_text()
f=s[s.index('function controlVisibility'):s.index('function updateControls')]
subprocess.run(['node','-e',f+'''const a=require('assert');let v={rtcMode:true,worldMode:'off',flowMode:'off',liveDepth:'off',independentOptics:false};let x=controlVisibility(v);a.equal(x.quality,false);a.equal(x.worldRange,false);a.equal(x.liveDepthStrength,false);a.equal(x.distortion,true);v={...v,rtcMode:false,worldMode:'combined',worldPlacement:'projected',worldTrails:true,flowMode:'light',liveDepth:'layers',independentOptics:true};x=controlVisibility(v);a.equal(x.quality,true);a.equal(x.predictionMs,true);a.equal(x.signalMix,true);a.equal(x.lightThreshold,true);a.equal(x.flowCompensation,false);a.equal(x.liveDepthCutoff,true);a.equal(x.leftDistortion,true);'''],check=True)
assert 'organizeController();' in s
for name in ['deer','wolf','eagle','rabbit','shark','dragonfly']: assert name+':{' in s
print('v72 visibility and integration checks passed')
