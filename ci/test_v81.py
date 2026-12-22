import pathlib, subprocess, tempfile
root=pathlib.Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory() as d:
 p=pathlib.Path(d)/'test.cpp';p.write_text('''#include "EncoderRecovery.h"
#include <cassert>
int main(){phonevideo::EncoderRecovery r;using A=phonevideo::EncoderRecovery::Action;assert(r.failed()==A::wait);r.success();for(int i=0;i<2;++i){assert(r.failed()==A::wait);assert(r.failed()==A::wait);assert(r.failed()==A::restart);}assert(r.failed()==A::wait);assert(r.failed()==A::wait);assert(r.failed()==A::stop);}
''');subprocess.run(['g++','-std=c++17','-I',str(root/'src'),str(p),'-o',str(p.with_suffix(''))],check=True);subprocess.run([str(p.with_suffix(''))],check=True)
s=(root/'src/VideoStream.cpp').read_text();assert 'initializeEncoder(*s)' in s and 'session->bitrate=kbps' in s and 'result==EncodeResult::skipped)return {}' in s
print('v81 recovery policy passed')
