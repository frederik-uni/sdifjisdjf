from pathlib import Path
import subprocess
s=Path('src/NativePhone.cpp').read_text()
f=s[s.index('function opticalParams'):s.index('let opticalGPU')]
subprocess.run(['node','-e', '''const assert=require('assert');let fields={};function el(k){return fields[k]||{value:1,min:0,max:2};}for(let e of ['L','R'])for(let k of ['CA','Margin'])fields['opt'+e+k]={value:0,min:-.08,max:.2};fields.flowMode={value:'off'};fields.worldMode={value:'off'};'''+f+'''assert(opticalNeutral(opticalParams(0)));fields.optRGain={value:9,min:0,max:2};assert.equal(opticalParams(1)[0],2);fields.optLMargin.value=.1;assert.equal(opticalParams(0)[5],.1);fields.flowMode.value='motion';assert.equal(opticalParams(0)[5],0);'''],check=True)
assert 'opticalImage(perceive(img,a),a)' in s and 'UNPACK_FLIP_Y_WEBGL,true' in s
print('v75 optical parameter checks passed')
