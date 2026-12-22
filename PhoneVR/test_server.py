import json, subprocess, sys, urllib.request, urllib.error
from pathlib import Path
p=subprocess.Popen([sys.executable,str(Path(__file__).with_name('server.py')),'--port','18766'],stdout=subprocess.PIPE,stderr=subprocess.DEVNULL,text=True)
try:
    token=p.stdout.readline().strip().split('#')[1]; base='http://127.0.0.1:18766'
    def req(path,data=None,method=None,mime='application/json'):
        r=urllib.request.Request(base+path,data=data,method=method,headers={'Content-Type':mime})
        with urllib.request.urlopen(r,timeout=3) as f:return f.status,f.read(),f.headers
    assert req('/')[0]==200 and req('/app.js')[0]==200
    def url(path,role): return '/'+path+'?role='+role+'&token='+token
    obj={'type':'profile','profile':{'width':800,'height':400,'eyes':[[80,70,320,310],[500,80,720,300]]}}
    assert req(url('signal','phone'),json.dumps(obj).encode())[0]==200
    assert json.loads(req(url('signal','sender'))[1])==[obj]
    assert json.loads(req(url('profile','sender'))[1])==obj['profile']
    jpeg=b'\xff\xd8synthetic\xff\xd9'; assert req(url('frame','sender'),jpeg,mime='image/jpeg')[0]==200
    code,body,h=req(url('frame','phone')); assert code==200 and body==jpeg
    assert req(url('frame','phone')+'&after='+h['X-Frame-Sequence'])[0]==204
    assert req(url('frame','sender'),method='DELETE')[0]==200
    assert req(url('frame','phone'))[2]['X-Frame-Active']=='0'
    for path in ['/signal?role=phone&token=bad','/frame?role=phone&token=bad',url('profile','phone')]:
        try:req(path);raise AssertionError('unauthorized access')
        except urllib.error.HTTPError as e:assert e.code==403
    print('PASS HTTP files, token check, calibration persistence, signaling and latest-frame fallback API')
finally:p.terminate();p.wait(timeout=5)
