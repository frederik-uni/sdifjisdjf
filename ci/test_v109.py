import subprocess,tempfile
from pathlib import Path
with tempfile.TemporaryDirectory() as d:
 p=Path(d)/'test.cpp';p.write_text('''#include "FramePacer.h"
#include <cassert>
int main(){phonevr::FramePacer p; auto t=phonevr::FramePacer::Clock::time_point{}; assert(p.next(t)==t); assert(p.next(t)==t+p.period); auto late=t+10*p.period; assert(p.next(late)==late); p.reset(); assert(p.next(t)==t);}
'''); exe=Path(d)/'test'; subprocess.run(['g++','-std=c++17','-Isrc',str(p),'-o',str(exe)],check=True); subprocess.run([str(exe)],check=True)
s=Path('src/GameEventHandler.cpp').read_text();assert s.count('now() < deadline && context->GetData')==4;assert 'presentInterval = 0' not in s;assert 'pacer.reset()' in s
print('v109 pacing and bounded wait checks passed')
