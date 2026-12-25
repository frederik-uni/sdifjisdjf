"""Guided lens calibration: region geometry, the moving line, and who may set the picture."""
import re, subprocess, tempfile
from pathlib import Path
root = Path(__file__).resolve().parents[1]
source = (root / 'src/NativePhone.cpp').read_text()
page = ''.join(re.findall(r'R"HTML\((.*?)\)HTML"', source[source.index('pageParts[]={'):], re.S))
code = page[page.index('function guideLayout('):page.index('function guideDraw(')]
subprocess.run(['node', '-e', code + '''
const a=require('node:assert/strict'),W=2958,H=1440,E=[[100,50,1300,1390],[1600,50,2800,1390]];
let r=guideLayout(W,H,E,[0,0]);a.deepEqual(r,{leftX:100,leftY:50,lw:1200,lh:1340,rightX:1600,rightY:50,rw:1200,rh:1340,width:1200,height:1340});
r=guideLayout(W,H,E,[40,10]);a.equal(r.leftX+r.lw/2,660);a.equal(r.rightX+r.rw/2,2240);a.equal(r.leftY+r.lh/2,710);a.equal(r.rightY+r.rh/2,730);
a.ok(r.rightX+r.rw<=W&&r.leftX+r.lw<=W/2&&r.rightY+r.rh<=H&&r.width%2===0&&r.height%2===0);
r=guideLayout(5000,2400,[[0,0,2500,2400],[2500,0,5000,2400]],[0,0]);a.ok(r.width===2048&&r.height===2048);
a.throws(()=>guideLayout(W,H,[[700,0,720,1440],E[1]],[0,0]));a.throws(()=>guideLayout(W,H,[[],E[1]],[0,0]));
const s={from:500,to:100,speed:100};a.equal(guideLine(s,-5),500);a.equal(guideLine(s,1000),400);a.equal(guideLine(s,9000),100);'''], check=True)
with tempfile.TemporaryDirectory() as d:
    (Path(d) / 't.cpp').write_text('#include "DeviceAccess.h"\nusing namespace deviceaccess;\n'
        'int main(){return !(allowed(Role::controller,"/calibration",true)&&allowed(Role::headset,"/calibration",false)\n'
        '&&!allowed(Role::headset,"/calibration",true)&&!allowed(Role::none,"/calibration",false));}\n')
    subprocess.run(['c++', '-std=c++20', '-I', str(root / 'src'), d + '/t.cpp', '-o', d + '/t'], check=True)
    subprocess.run([d + '/t'], check=True)
print('Guided calibration checks passed')
