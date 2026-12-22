from pathlib import Path
import subprocess,tempfile
root=Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory() as d:
 p=Path(d)/'test.cpp';p.write_text('''#include "DepthSample.h"
#include <cassert>
int main(){float f=.25f;assert(depthsample::decode(40,&f)==f);std::uint32_t v=0xabffffff;assert(depthsample::decode(45,&v)==1);std::uint16_t z=0;assert(depthsample::decode(55,&z)==0);assert(!depthsample::bytes(20));assert(!depthsample::valid(-1));assert(!depthsample::valid(NAN));}''')
 subprocess.run(['g++','-std=c++17','-I',str(root/'src'),str(p),'-o',str(Path(d)/'test')],check=True);subprocess.run([str(Path(d)/'test')],check=True)
print('Depth format decoding passed')
