from pathlib import Path
import subprocess
s=(Path(__file__).resolve().parents[1]/'src/NativePhone.cpp').read_text()
js=s[s.index('function parseDepthPacket'):s.index('function depthDistance')]
subprocess.run(['node','-e',js+'''const a=require('assert');let b=new ArrayBuffer(2056),d=new DataView(b);d.setFloat32(0,5,true);d.setFloat32(4,4096,true);d.setUint16(8,65534,true);d.setUint16(2054,65535,true);let p=parseDepthPacket(b);a(validDepthPlanes(p.planes));a.equal(p.samples[0],65534);a.equal(p.samples[1023],65535);a.throws(()=>parseDepthPacket(new ArrayBuffer(2048)));'''],check=True)
assert 'eye.planes=dr.planes' in s and 'dr.planes=worldsignals::capturePlanes(right)' in s
print('Depth packet tests passed')
