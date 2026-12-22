from pathlib import Path
import subprocess
s=Path('src/NativePhone.cpp').read_text()
js=s[s.index('function metric('):s.index('let diagnosticsBusy=')]
subprocess.run(['node','-e',js+'''
const a=require('assert'),owner={};
let p={id:'x',timestamp:1000,bytesReceived:100,framesDecoded:10,framesDropped:2,packetsLost:1,packetsReceived:10,totalDecodeTime:.1,jitterBufferDelay:.2,jitterBufferEmittedCount:10};
let r={...p,timestamp:2000,bytesReceived:125100,framesDecoded:40,framesDropped:4,packetsLost:3,packetsReceived:108,totalDecodeTime:.4,jitterBufferDelay:.8,jitterBufferEmittedCount:40};
let d=networkInterval({owner,report:p},owner,r);a.equal(d.kbps,1000);a.equal(d.fps,30);a.equal(d.drops,2);a.equal(d.loss,2);a(Math.abs(d.decode-10)<1e-8);a(Math.abs(d.buffer-20)<1e-8);
a.equal(networkInterval({owner,report:p},{},r),null);a.equal(networkInterval({owner,report:p},owner,p),null);a.equal(networkInterval({owner,report:p},owner,{...r,timestamp:12000}),null);a.equal(networkInterval({owner,report:p},owner,{...r,framesDropped:0}).drops,null);a.equal(metric(null,' ms'),'n/a');
'''],check=True)
assert 'finally{diagnosticsBusy=false;}' in s
print('v92 interval diagnostics passed')
