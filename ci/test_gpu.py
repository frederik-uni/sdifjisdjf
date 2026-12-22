from pathlib import Path
import tempfile, subprocess, shutil
s=(Path(__file__).resolve().parents[1]/'src/NativePhone.cpp').read_text()
code=s[s.index('function createGPU()'):s.index('el("resetPerception").onclick')]
html='''<body>FAIL<script>'''+code+'''
try{let c=document.createElement('canvas');c.width=8;c.height=4;let ctx=c.getContext('2d');ctx.fillStyle='red';ctx.fillRect(0,0,4,4);ctx.fillStyle='blue';ctx.fillRect(4,0,4,4);let p={gain:1,contrast:1,motion:0,threshold:.06,static:1,trail:0,peripheral:0,acuity:1,local:0,glare:0,lightTrail:0,peripheralAcuity:0,color:'normal'};let out=createGPU().draw(c,[4,4],[p,p]);ctx.drawImage(out,0,0);let l=ctx.getImageData(1,1,1,1).data,r=ctx.getImageData(6,1,1,1).data;if(l[0]<240||r[2]<240)throw Error('wrong stereo colors '+l+' '+r);document.body.textContent='GPU_PASS';}catch(e){document.body.textContent='GPU_FAIL '+e.message;}</script>'''
chrome=shutil.which('chromium') or shutil.which('google-chrome')
if not chrome:raise SystemExit('Chromium required')
with tempfile.TemporaryDirectory() as d:
 p=Path(d)/'test.html';p.write_text(html);r=subprocess.run([chrome,'--headless','--no-sandbox','--disable-dev-shm-usage','--use-angle=swiftshader','--enable-unsafe-swiftshader','--dump-dom',p.as_uri()],capture_output=True,text=True,timeout=30);assert r.returncode == 0 and '<body>GPU_PASS</body>' in r.stdout,r.stdout+r.stderr
print('WebGL stereo smoke passed')
