import subprocess,tempfile
from pathlib import Path
with tempfile.TemporaryDirectory() as d:
 p=Path(d)/'test.cpp';p.write_text('''#include "PresentationPolicy.h"
#include <cassert>
int main(){for(unsigned i=0;i<512;++i){bool v[9];for(int j=0;j<9;++j)v[j]=(i>>j)&1;assert(presentationpolicy::suppress(v[0],v[1],v[2],v[3],v[4],v[5],v[6],v[7],v[8])==(i==255));}}'''); exe=Path(d)/'test';subprocess.run(['g++','-std=c++17','-Isrc',str(p),'-o',str(exe)],check=True);subprocess.run([str(exe)],check=True)
s=Path('src/NativePhone.cpp').read_text();assert 'ctx->Flush();return true;' in s;assert 'PhoneVR-sparse-present.enable' in s;assert 'copied=true' in s
assert Path('src/GameEventHandler.cpp').read_text().count('if (!nativephone::capture(')==2
print('v113 policy and integration passed')
