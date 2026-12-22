from pathlib import Path
import subprocess
s=Path('src/NativePhone.cpp').read_text(); v=Path('src/VideoStream.cpp').read_text()
f=s[s.index('function mergeFrameHistory'):s.index('function perceive')]
subprocess.run(['node','-e',f+'''const a=require('assert'),m=new Map(),f={rtpTimestamp:42,sequence:1,generation:2,poses:[[1,0,0,0],[1,0,0,0]]};mergeFrameHistory(m,[f],100);a.equal(cachedFrame(m,42,101).sequence,1);a.equal(cachedFrame(m,43,101),null);a.equal(cachedFrame(m,42,601),null);a.equal(cachedFrame(m,42,99),null);mergeFrameHistory(m,[f],400);a.equal(cachedFrame(m,42,601),null);mergeFrameHistory(m,[{...f,generation:3,rtpTimestamp:43}],410);a.equal(cachedFrame(m,42,411),null);mergeFrameHistory(m,[f],420);a.equal(cachedFrame(m,42,421),null);for(let i=0;i<100;i++)mergeFrameHistory(m,[{...f,generation:3,rtpTimestamp:i,sequence:i}],430);a(m.size<=64);'''],check=True)
assert 'maxRetransmits=0' in v and 'bufferedAmount()<16384' in v and 'peer.ondatachannel' in s and 'phonevideo::sendMetadata' in s
print('v51 metadata cache tests passed')
