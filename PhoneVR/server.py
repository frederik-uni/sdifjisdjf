#!/usr/bin/env python3
import argparse, json, secrets, socket, threading, time
from collections import deque
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import urlparse, parse_qs
ROOT=Path(__file__).resolve().parent
TOKEN=secrets.token_urlsafe(16)
queues={'sender':deque(maxlen=64),'phone':deque(maxlen=64)}
lock=threading.Lock()
frame={'data':b'', 'seq':0, 'at':0.0}
latest_profile=None
class Handler(BaseHTTPRequestHandler):
    def log_message(self, fmt,*args):
        if not self.path.startswith(('/signal','/frame')): super().log_message(fmt,*args)
    def send_data(self, status, data, mime='application/json', headers=None):
        self.send_response(status); self.send_header('Content-Type',mime); self.send_header('Cache-Control','no-store'); self.send_header('Content-Length',str(len(data)));
        for k,v in (headers or {}).items(): self.send_header(k,str(v))
        self.end_headers(); self.wfile.write(data)
    def auth(self):
        q=parse_qs(urlparse(self.path).query); role=q.get('role',[''])[0]
        return role if role in queues and secrets.compare_digest(q.get('token',[''])[0],TOKEN) else None
    def do_GET(self):
        p=urlparse(self.path).path
        if p=='/profile':
            if self.auth()!='sender': return self.send_data(403,b'{}')
            with lock: data=latest_profile
            return self.send_data(200,json.dumps(data).encode())
        if p=='/frame':
            if self.auth()!='phone': return self.send_data(403,b'{}')
            after=parse_qs(urlparse(self.path).query).get('after',[''])[0]
            with lock: data,seq,at=frame['data'],frame['seq'],frame['at']
            active=bool(data) and time.monotonic()-at<3
            if not active or str(seq)==after: return self.send_data(204,b'',headers={'X-Frame-Active':int(active)})
            return self.send_data(200,data,'image/jpeg',{'X-Frame-Sequence':seq,'X-Frame-Active':1})
        if p=='/signal':
            role=self.auth()
            if not role: return self.send_data(403,b'{}')
            with lock: items=list(queues[role]); queues[role].clear()
            return self.send_data(200,json.dumps(items).encode())
        files={'/':'index.html','/index.html':'index.html','/app.js':'app.js','/style.css':'style.css'}
        if p not in files: return self.send_data(404,b'Not found','text/plain')
        mime={'.html':'text/html; charset=utf-8','.js':'text/javascript; charset=utf-8','.css':'text/css; charset=utf-8'}
        f=ROOT/files[p]; self.send_data(200,f.read_bytes(),mime[f.suffix])
    def do_DELETE(self):
        if urlparse(self.path).path!='/frame' or self.auth()!='sender': return self.send_data(403,b'{}')
        with lock: frame.update(data=b'',at=0)
        self.send_data(200,b'{}')
    def do_POST(self):
        global latest_profile
        role=self.auth()
        if urlparse(self.path).path=='/frame':
            if role!='sender': return self.send_data(403,b'{}')
            try:
                n=int(self.headers.get('Content-Length','0'))
                if not 4<=n<=8_000_000 or self.headers.get('Content-Type')!='image/jpeg': raise ValueError()
                data=self.rfile.read(n)
                if len(data)!=n or not data.startswith(b'\xff\xd8') or not data.endswith(b'\xff\xd9'): raise ValueError()
            except ValueError: return self.send_data(400,b'{}')
            with lock: frame.update(data=data,seq=frame['seq']+1,at=time.monotonic())
            return self.send_data(200,b'{}')
        if urlparse(self.path).path!='/signal' or not role: return self.send_data(403,b'{}')
        try:
            n=int(self.headers.get('Content-Length','0')); assert 0<n<=200000
            obj=json.loads(self.rfile.read(n)); assert isinstance(obj,dict) and obj.get('type') in ('hello','profile','offer','answer','bye','jpeg')
        except (ValueError, AssertionError, UnicodeError): return self.send_data(400,b'{}')
        other='phone' if role=='sender' else 'sender'
        with lock:
            queues[other].append(obj)
            if role=='phone' and obj.get('type') in ('profile','hello') and isinstance(obj.get('profile'),dict): latest_profile=obj['profile']
        self.send_data(200,b'{}')
def local_ips():
    ips=set()
    try:
        with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as s: s.connect(('192.0.2.1',9)); ips.add(s.getsockname()[0])
    except OSError: pass
    try: ips.update(x[4][0] for x in socket.getaddrinfo(socket.gethostname(),None,socket.AF_INET) if not x[4][0].startswith('127.'))
    except OSError: pass
    return sorted(ips)
if __name__=='__main__':
    ap=argparse.ArgumentParser(); ap.add_argument('--port',type=int,default=8765); a=ap.parse_args()
    print(f'PC/Mac: http://localhost:{a.port}/?role=sender#'+TOKEN,flush=True)
    for ip in local_ips(): print(f'Phone:  http://{ip}:{a.port}/?role=phone#'+TOKEN,flush=True)
    print('Use trusted local Wi-Fi only. Ctrl+C to stop.',flush=True)
    ThreadingHTTPServer(('0.0.0.0',a.port),Handler).serve_forever()
