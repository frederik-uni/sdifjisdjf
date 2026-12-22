from pathlib import Path
import sys,tempfile,json,subprocess
root=Path(__file__).resolve().parents[1];sys.path.insert(0,str(root/'PhoneVR'))
from supervise_mac import consume
with tempfile.TemporaryDirectory() as d:
 p=Path(d)/'request'; assert consume(p,'a') is None
 for nonce,expected in [('b',None),('a',(850,850))]:
  p.write_text(json.dumps(dict(nonce=nonce,schema=2,renderWidth=850,renderHeight=850)));assert consume(p,'a')==expected;assert not p.exists()
s=(root/'src/NativePhone.cpp').read_text();f=s[s.index('function delayedSample'):s.index('function createGPU')];subprocess.run(['node','-e',f+'''\nconst assert=require('assert');let a=[{time:0},{time:100},{time:200}];assert.equal(delayedSample(a,250,100).time,100);assert.equal(delayedSample(a,250,500).time,0);assert.equal(delayCapacity(2048,2048),2);assert.equal(delayCapacity(850,850),11);'''],check=True)
print('V18 delay selection and restart request tests passed')
