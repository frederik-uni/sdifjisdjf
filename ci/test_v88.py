from pathlib import Path
import subprocess
s=Path('src/NativePhone.cpp').read_text()
f=s[s.index('function lightSourceSignal'):s.index('function projectileMode')]
subprocess.run(['node','-e',f+'''const a=require('assert');
a.equal(directionalLightSignal({light:true,distance:512},'lightProximity')[0],.5);
a.equal(directionalLightSignal({light:true,distance:10,right:0,forward:10},'lightBearing')[1],'hsl(0,90%,65%)');
a.equal(directionalLightSignal({light:true,distance:10,right:10,forward:0},'lightBearing')[1],'hsl(90,90%,65%)');
a.equal(directionalLightSignal({light:true,distance:10,right:0,forward:0},'lightBearing')[0],0);
a.equal(directionalLightSignal({distance:0},'lightProximity')[0],0);
a.equal(lightMode('motion'),false);'''],check=True)
assert 'lightMode(mode)?worldLights' in s
assert "&lights='+((lightMode(el('worldMode').value)||environmentMode(el('worldMode').value))?1:0)" in s
print('v88 light proxies passed')
