from pathlib import Path
import subprocess,tempfile
root=Path(__file__).resolve().parents[1]
s=(root/'src/NativePhone.cpp').read_text(); h=(root/'src/RenderInventory.h').read_text()
for method in ['OMGetRenderTargets','PSGetShaderResources','VSGetShaderResources','CSGetShaderResources']:
    assert method in h
assert 'Attach(views[i])' in h and 'Attach(raw[i])' in h
assert 'CopyResource(' not in h and '->Map(' not in h
assert 'renderinventory::inspect(ctx.Get())' in s and 'inventoryUntil' in s
with tempfile.TemporaryDirectory() as d:
    p=Path(d)/'test.cpp';p.write_text('''#include "DeviceAccess.h"
#include <cassert>
int main(){using namespace deviceaccess;assert(allowed(Role::controller,"/render-inventory",false));assert(!allowed(Role::controller,"/render-inventory",true));assert(!allowed(Role::headset,"/render-inventory",false));assert(!allowed(Role::none,"/render-inventory",false));}''')
    subprocess.run(['g++','-std=c++17','-I'+str(root/'src'),str(p),'-o',str(Path(d)/'test')],check=True)
    subprocess.run([str(Path(d)/'test')],check=True)
print('v112 inventory integration and access checks passed')
