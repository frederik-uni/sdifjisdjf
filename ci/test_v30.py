from pathlib import Path
import subprocess,tempfile
root=Path(__file__).resolve().parents[1]
s=(root/'src/NativePhone.cpp').read_text()
# Include the dispatch predicates and helpers without executing the browser polling loop.
code=s[s.index('function thermalPersistenceSignal('):s.index('function worldObjects(')]
code+=s[s.index('function blendSignals('):s.index('function projectActor(')]
subprocess.run(['node','-e',code+'''const a=require('node:assert/strict');a.equal(worldSignal({attack:1},'attack')[0],1);a.equal(worldSignal({attack:-1},'attack')[0],0);a.equal(worldSignal({hostile:true,encounter:.5},'encounter')[0],.5);a.equal(worldSignal({hostile:false,encounter:.5},'encounter')[0],0);'''],check=True)
with tempfile.TemporaryDirectory() as d:
 p=Path(d)/'test.cpp';p.write_text('''#include "WorldSignals.h"
#include <cassert>
int main(){using namespace worldsignals;assert(encounterRisk({100,0,0},{-100,0,0})==.5);assert(encounterRisk({100,0,0},{100,0,0})==0);assert(encounterRisk({100,300,0},{-100,0,0})==0);assert(encounterRisk({1000,0,0},{-100,0,0})==0);assert(encounterRisk({NAN,0,0},{-100,0,0})==0);}
''');subprocess.run(['c++','-std=c++17','-I',str(root/'src'),str(p),'-o',str(Path(d)/'test')],check=True);subprocess.run([str(Path(d)/'test')],check=True)
print('V30 encounter tests passed')
