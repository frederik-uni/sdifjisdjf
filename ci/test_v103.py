from pathlib import Path
import subprocess
s=(Path(__file__).resolve().parents[1]/'src/NativePhone.cpp').read_text()
js=s[s.index('function frameTiming('):s.index('function currentPresentation(')]+s[s.index('function validFrameMatch('):s.index('function matchedRoll(')]
subprocess.run(['node','-e',js+'''
const assert=require('assert');
let m={expectedDisplayTime:100,captureTime:30,receiveTime:80,processingDuration:.005,rtpTimestamp:42};
let f={rtpTimestamp:42,generation:1,sequence:1,poses:[[1,0,0,0],[-1,0,0,0]]};
let t=frameTiming(95,m,f);assert.equal(t.captureToExpected,70);assert.equal(t.receiveToExpected,20);assert.equal(t.decode,5);assert.equal(t.stereoDegrees,0);
assert(!('stereoDegrees' in frameTiming(95,m,{...f,rtpTimestamp:43})));
assert(!('captureToExpected' in frameTiming(95,{...m,captureTime:110},null)));
assert.equal(timingLabel(t,3100),'');assert(timingLabel(t,100).includes('estimated capture-to-display'));
assert.deepEqual(frameTiming(1,{},null),{at:1});
'''],check=True)
assert 'timingSample=frameTiming(now,m,cachedFrame' in s
print('v103 timing tests passed')
