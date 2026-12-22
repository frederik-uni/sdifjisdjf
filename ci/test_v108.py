import subprocess,tempfile
from pathlib import Path
with tempfile.TemporaryDirectory() as d:
 p=Path(d)/'test.cpp';p.write_text(r'''
#include "PositionalWarp.h"
#include <cassert>
using namespace positionalwarp;
int main(){auto p=fromFrustum(-1,3,-2,2,1,8,8);assert(valid(p));assert(p.fx==2&&p.fy==2&&p.cx==2&&p.cy==4);auto q=fromFrustum(-2,2,-1,3,1,8,8);assert(q.cx==4&&q.cy==6);assert(!valid(fromFrustum(1,1,-1,1,1,8,8)));assert(!valid(fromFrustum(-1,1,-1,1,NAN,8,8)));std::vector<uint16_t> d(64,0);auto a=forward(d,8,8,p,q,{0,0,0},1,100,false);assert(a[2*8+2].source==0);assert(a[0].source==-1);}
''');exe=Path(d)/'test';subprocess.run(['g++','-std=c++17','-Isrc',str(p),'-o',str(exe)],check=True);subprocess.run([str(exe)],check=True)
print('v108 asymmetric frustum tests passed')
