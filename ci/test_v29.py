from pathlib import Path
import subprocess,tempfile
root=Path(__file__).resolve().parents[1]
s=(root/'src/NativePhone.cpp').read_text()
# Include the dispatch predicates and helpers without executing the browser polling loop.
code=s[s.index('function thermalPersistenceSignal('):s.index('function worldObjects(')]
code+=s[s.index('function blendSignals('):s.index('function projectActor(')]
subprocess.run(['node','-e',code+'''
const a=require('node:assert/strict');
a.equal(resourceSignal(-1,true),0);a.equal(resourceSignal(null,true),0);a.equal(resourceSignal(NaN,false),0);a.equal(resourceSignal(2,false),0);
a.equal(worldSignal({health:.25},'health')[0],.75);a.equal(worldSignal({stamina:0},'stamina')[0],1);a.equal(worldSignal({magicka:.5},'magicka')[0],.5);
'''],check=True)
with tempfile.TemporaryDirectory() as d:
 p=Path(d)/'test.cpp';p.write_text('''#include "WorldSignals.h"
#include <cassert>
int main(){using worldsignals::resourceFraction;assert(resourceFraction(50,100)==.5);assert(resourceFraction(0,0)==-1);assert(resourceFraction(150,100)==1);assert(resourceFraction(-5,100)==0);assert(resourceFraction(NAN,100)==-1);}
''');subprocess.run(['c++','-std=c++17','-I',str(root/'src'),str(p),'-o',str(Path(d)/'test')],check=True);subprocess.run([str(Path(d)/'test')],check=True)
print('V29 resource tests passed')
