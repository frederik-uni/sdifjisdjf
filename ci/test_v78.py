from pathlib import Path
import re, subprocess
s=(Path(__file__).resolve().parents[1]/'src/NativePhone.cpp').read_text()
code='\n'.join(re.search(r'function '+n+r'\([^\n]+?\}',s).group() for n in ['metadataFallback','recoveryDelay'])
subprocess.run(['node','-e',code+'''
const assert=require('assert');assert(metadataFallback('open',0,351));assert(!metadataFallback('open',0,350));assert(metadataFallback('closed',0,1));assert(metadataFallback('open',-Infinity,1));assert.equal(recoveryDelay(0),3000);assert.equal(recoveryDelay(1),6000);assert.equal(recoveryDelay(99),30000);
'''],check=True)
for x in ['now-lastPresentedAt>8000','performance.now()-jpegLastNew>8000','recoveryAttempts++','cachedFrame(frameCache,stamp','metadataFallback(metadataChannel?.readyState']:
 assert x in s,x
print('v78 recovery policy and integration checks passed')
