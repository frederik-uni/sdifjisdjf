import subprocess,tempfile
from pathlib import Path
with tempfile.TemporaryDirectory() as d:
 p=Path(d)/'test.cpp';p.write_text(r'''
#include "PositionalWarp.h"
#include <cassert>
using namespace positionalwarp;
int main(){Projection p{4,4,2,1};std::vector<uint16_t> d(8,0);auto a=forward(d,4,2,p,p,{0,0,0},1,100,false);assert(a.size()==8);for(int i=0;i<8;i++)assert(a[i].source==i);
 auto b=forward(d,4,2,p,p,{.25,0,0},1,100,false);assert(b[0].source==1&&b[3].source==-1);
 d[1]=65535; b=forward(d,4,2,p,p,{0,0,0},1,100,false);assert(b[1].source==-1);
 assert(linearDepth(0,1,100,false)==linearDepth(65534,1,100,true));assert(std::isnan(linearDepth(65535,1,100,false)));
 assert(forward(d,4,2,p,p,{NAN,0,0},1,100,false).empty());
 d.assign(8,32767);d[1]=0;b=forward(d,4,2,p,p,{.25,0,0},1,100,false);assert(b[0].source==1); // nearer splat wins when colliding
}
'''); exe=Path(d)/'test';subprocess.run(['g++','-std=c++17','-Isrc',str(p),'-o',str(exe)],check=True);subprocess.run([str(exe)],check=True)
print('v107 reference warp tests passed')
