from pathlib import Path
import subprocess,tempfile
root=Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory() as d:
 p=Path(d)/'test.cpp';p.write_text('''#include "DeviceAccess.h"
#include <cassert>
using namespace deviceaccess;
int main(){auto c=Role::controller,h=Role::headset;assert(allowed(c,"/shared",true));assert(!allowed(h,"/shared",true));assert(allowed(h,"/shared",false));assert(!allowed(c,"/pose",true));assert(allowed(h,"/pose",true));assert(!allowed(h,"/restart",true));assert(!allowed(c,"/frame",false));assert(allowed(h,"/frame",false));assert(!allowed(h,"/profiles",false));assert(allowed(c,"/profiles",true));assert(!allowed(Role::none,"/",false));assert(!allowed(c,"/unknown",false));}''')
 subprocess.run(['c++','-std=c++20','-I',str(root/'src'),str(p),'-o',str(Path(d)/'test')],check=True)
 subprocess.run([str(Path(d)/'test')],check=True)
print('Device permission tests passed')
