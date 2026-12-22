from pathlib import Path
import subprocess
s=Path('src/NativePhone.cpp').read_text()
f=s[s.index('function timewarpEligible'):s.index('function perspectiveCorrect')]
subprocess.run(['node','-e',f+'''const a=require('assert'),m={mediaTime:1,observedAt:100};a(timewarpEligible(m,1,200,190));a(!timewarpEligible(m,2,200,190));a(!timewarpEligible(m,1,251,240));a(!timewarpEligible(m,1,200,20));a(!timewarpEligible(null,1,200,190));a(!timewarpEligible(m,1,90,80));'''],check=True)
assert 'c.drawImage(warpBase,0,0);warpDirty=' in s
print('v105 freshness and immutable-source checks passed')
