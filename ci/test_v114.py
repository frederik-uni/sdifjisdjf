from pathlib import Path
s=Path('src/NativePhone.cpp').read_text()
a=s.index('if(s.actualWidth!=d.Width||s.actualHeight!=d.Height||s.actualFormat')
b=s.index('if(Clock::now()>=s.expires)',a)
block=s[a:b]
for x in ['++s.generation','s.pair.clear()','s.frameHistory.clear()','s.sentAt={}','s.eyeDepth={}','s.eyeProbe={}','s.inventory={}','readback()=Readback{}','depthReadback()=DepthReadback{}','s.actualSamples=d.SampleDesc.Count']:
 assert x in block,x
assert b<s.index('if(d.Width!=s.width',b)
print('v114 surface transition source checks passed')
