from pathlib import Path
import subprocess
s=(Path(__file__).resolve().parents[1]/'src/NativePhone.cpp').read_text()
js=s[s.index('function depthDistance'):s.index('const remotePanel=')]
subprocess.run(['node','-e',js+'''
const a=require('assert'),m=Array(1024).fill(0);m[0]=65535;m[2]=65534;
const run=(mode,k=.5)=>depthVisualize(m,5,100,false,false,mode,k);
a.deepEqual(Array.from(run('gray').slice(0,4)),[255,0,255,255]);
a.deepEqual(Array.from(run('color').slice(8,12)),[0,0,255,255]);
a.equal(run('contour')[4],255);a.equal(run('contour')[100],0);
a.equal(run('fog',0)[8],0);a(run('fog',1)[8]>0);
a.equal(run('acuity').length,4096);a.throws(()=>depthVisualize([],5,100,false,false,'gray',1));
a.deepEqual(Array.from(depthVisualize(m,100,5,false,true,'gray',1).slice(4,8)),[255,0,255,255]);
'''],check=True)
print('Depth visualization modes passed')
