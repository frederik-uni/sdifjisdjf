from pathlib import Path
import subprocess,tempfile
with tempfile.TemporaryDirectory() as d:
    p=Path(d)/'test.cpp';p.write_text('''#include "StereoTiming.h"
#include <cassert>
int main(){using namespace std::chrono;using T=steady_clock::time_point;T n(milliseconds(1000));assert(stereotiming::discard(n-milliseconds(20),n,n)==-1);assert(stereotiming::discard(n-milliseconds(101),n,n)==0);assert(stereotiming::discard(n,n-milliseconds(101),n)==1);assert(stereotiming::discard(n+milliseconds(1),n,n)==0);assert(stereotiming::discard(n-milliseconds(100),n,n)==-1);}
''');subprocess.run(['g++','-std=c++17','-Isrc',str(p),'-o',d+'/test'],check=True);subprocess.run([d+'/test'],check=True)
s=Path('src/NativePhone.cpp').read_text();assert 'slot.captured=Clock::now()' in s and 's.eyeAt[slot.right?1:0]=slot.captured' in s and 's.fresh[discard]=false' in s and 'pairSkewMs' in s
print('v106 stereo timing checks passed')
