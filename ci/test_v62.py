from pathlib import Path
import subprocess,tempfile
s=Path('src/NativePhone.cpp').read_text()
f=s[s.index('function projectileMode'):s.index('function worldObjects')]
subprocess.run(['node','-e',f+'''const a=require('assert');let p={projectile:true,tracked:true,speed:1200,approach:10,risk:.5};a.equal(projectileSignal(p,'projectileDanger')[0],.5);a.equal(projectileSignal(p,'projectiles')[0],1);a.equal(projectileSignal({...p,tracked:false},'projectiles')[0],0);a.equal(projectileSignal({...p,risk:NaN},'projectileDanger')[0],0);a.equal(projectileSignal({...p,speed:0},'projectileDanger')[0],0);'''],check=True)
with tempfile.TemporaryDirectory() as d:
 p=Path(d)/'test.cpp';p.write_text('''#include "WorldSignals.h"
#include <cassert>
int main(){using namespace worldsignals;auto a=projectileApproach({1000,0,0},{-1000,0,0});assert(a.time==1&&a.miss==0&&a.risk==.5);assert(projectileApproach({1000,0,0},{1000,0,0}).risk==0);assert(projectileApproach({1000,200,0},{-1000,0,0}).risk==0);assert(projectileApproach({1000,0,0},{-100,0,0}).time==-1);assert(projectileApproach({1000,0,0},{0,0,0}).risk==0);}
''');subprocess.run(['g++','-std=c++17','-Isrc',str(p),'-o',str(Path(d)/'test')],check=True);subprocess.run([str(Path(d)/'test')],check=True)
assert "&projectiles=" in s and 'worldsignals::request(lights==1,projectiles==1)' in s
print('v62 projectile checks passed')
