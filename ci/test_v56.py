from pathlib import Path
import subprocess,tempfile
s=Path('src/NativePhone.cpp').read_text()
f=s.split('function peerNeedsRecovery(')[1].split('function pairRate(')[0]
subprocess.run(['node','-e','function peerNeedsRecovery('+f+'''const a=require('assert');a(peerNeedsRecovery('failed',0,1));a(!peerNeedsRecovery('disconnected',100,3099));a(peerNeedsRecovery('disconnected',100,3100));a(!peerNeedsRecovery('connected',100,9000));'''],check=True)
assert 'if(pc!==peer||!active)return;video.srcObject' in s
assert 'if(path=="/pair-link")' in s
# Verify the permission matrix even if the route shares its policy with another endpoint.
root=Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory() as d:
    source=Path(d)/'pair.cpp'
    executable=Path(d)/'pair'
    source.write_text(r'''#include "DeviceAccess.h"
#include <cassert>
#include <initializer_list>
int main(){
    using namespace deviceaccess;
    assert(allowed(Role::controller,"/pair-link",false));
    assert(!allowed(Role::controller,"/pair-link",true));
    for(auto role: {Role::headset,Role::none}){
        assert(!allowed(role,"/pair-link",false));
        assert(!allowed(role,"/pair-link",true));
    }
}
''')
    subprocess.run(['c++','-std=c++20','-I',str(root/'src'),str(source),'-o',str(executable)],check=True)
    subprocess.run([str(executable)],check=True)
print('v56 recovery and pairing guards passed')
