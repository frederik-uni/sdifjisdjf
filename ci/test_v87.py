from pathlib import Path
import subprocess,tempfile
root=Path(__file__).resolve().parents[1]
s=(root/'src/NativePhone.cpp').read_text(); f=s[s.index('function intentSignal('):s.index('function worldSignal(')]
subprocess.run(['node','-e',f+'''const a=require('assert');
a.equal(intentSignal({facing:1},'attention')[0],1);
a.equal(intentSignal({facing:-1},'attention')[0],0);
a.equal(intentSignal({hostile:false,attack:1},'intent')[0],0);
a.equal(intentSignal({hostile:true,attack:1},'intent')[0],1);
a.equal(intentSignal({hostile:true,tracked:true,approach:300,facing:1},'intent')[0],.8);
a.equal(intentSignal({hostile:true,tracked:false,approach:300,facing:1},'intent')[0],0);'''],check=True)
with tempfile.TemporaryDirectory() as d:
 p=Path(d)/'test.cpp';p.write_text('#include "WorldSignals.h"\n#include <cassert>\nint main(){using namespace worldsignals;assert(facingPlayer({0,-10,0},0)==1);assert(facingPlayer({0,10,0},0)==-1);assert(facingPlayer({},0)==-1);assert(facingPlayer({10,0,0},0)==0);}')
 subprocess.run(['g++','-std=c++17','-I',str(root/'src'),str(p),'-o',str(Path(d)/'test')],check=True);subprocess.run([str(Path(d)/'test')],check=True)
print('v87 proxy logic passed')
