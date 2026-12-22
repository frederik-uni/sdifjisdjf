from pathlib import Path
import subprocess,tempfile
root=Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory() as d:
 p=Path(d)/'test.cpp';p.write_text('''#include "DepthSample.h"
#include <cassert>
int main(){using depthsample::current;assert(current(1,1,2,2,32,32));assert(!current(1,2,2,2,32,32));assert(!current(1,1,2,3,32,32));assert(!current(1,1,2,2,32,64));assert(!current(1,1,2,2,16,16));}''')
 subprocess.run(['g++','-std=c++17','-I',str(root/'src'),str(p),'-o',str(Path(d)/'test')],check=True)
 subprocess.run([str(Path(d)/'test')],check=True)
s=(root/'src/NativePhone.cpp').read_text();assert '++s.depthRevision' in s and 'dr.revision=s.depthRevision' in s and 'depthsample::current(dr.generation' in s
print('Depth revision tests passed')
