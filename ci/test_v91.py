from pathlib import Path
import subprocess
s=Path('src/NativePhone.cpp').read_text()
names=['lightSourceSignal','directionalLightSignal','projectileSignal','blendSignals','intentSignal','sensorySignal','environmentSignal']
# extract complete functions using next top-level function or interval boundary
import re
parts=[]
for name in names:
 start=s.index('function '+name+'(')
 end=re.search(r'\n(?:function |setInterval\()',s[start:]).start()+start
 parts.append(s[start:end])
subprocess.run(['node','-e','\n'.join(parts)+'''\nconst a=require('assert');
a.equal(environmentSignal({distance:0,hostile:true,attack:1},'context')[0],1);
a.equal(environmentSignal({distance:0,projectile:true,tracked:true,speed:500,risk:.8},'environment')[0],.8);
a.equal(environmentSignal({distance:0,light:true},'context')[0],.25);
a.equal(environmentSignal({distance:NaN},'context')[0],0);
a(environmentSignal({distance:0},'context')[0]<environmentSignal({distance:0},'environment')[0]);
'''],check=True)
assert 'return [...worldActors,...worldLights,...worldProjectiles]' in s
assert s.count("||environmentMode(el('worldMode').value)")==2
print('v91 combined environment tests passed')
