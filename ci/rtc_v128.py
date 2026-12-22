"""Real WebRTC loopback in Chrome: does the receive-buffer hint work, and what does it cost?
Runs the page's own applyBufferHint on a live video receiver."""
from pathlib import Path
import http.server, shutil, subprocess, sys, tempfile, threading
s = (Path(__file__).resolve().parents[1] / 'src/NativePhone.cpp').read_text(encoding='utf-8')
js = s[s.index('function applyBufferHint('):s.index('let bufferHint=')]
page = '<!doctype html><canvas id=c width=320 height=240></canvas><script>' + js + r'''
const wait=ms=>new Promise(r=>setTimeout(r,ms));
async function run(){
 // Without camera permission Chrome offers only the default route, which may be a VPN.
 await navigator.mediaDevices.getUserMedia({video:true});
 const g=c.getContext('2d');let n=0;setInterval(()=>{g.fillStyle=`hsl(${n++*7%360},80%,50%)`;g.fillRect(0,0,320,240);},33);
 const a=new RTCPeerConnection(),b=new RTCPeerConnection();const gathered=p=>new Promise(r=>{const f=()=>p.iceGatheringState==='complete'&&r();p.addEventListener('icegatheringstatechange',f);f();});
 const v=document.createElement('video');v.muted=true;v.autoplay=true;document.body.append(v);b.ontrack=e=>{v.srcObject=new MediaStream([e.track]);v.play();};
 a.addTrack(c.captureStream(30).getVideoTracks()[0]);await a.setLocalDescription(await a.createOffer());await gathered(a);await b.setRemoteDescription(a.localDescription);await b.setLocalDescription(await b.createAnswer());await gathered(b);await a.setRemoteDescription(b.localDescription);
 const read=async()=>{for(const r of (await b.getStats()).values())if(r.type==='inbound-rtp'&&r.kind==='video')return [r.jitterBufferDelay,r.jitterBufferEmittedCount];return [0,0];};
 for(let i=0;i<100&&(await read())[1]<30;i++)await wait(100);if((await read())[1]<30)return {error:'no video, connection '+b.iceConnectionState};
 const receiver=b.getReceivers()[0],out={};
 for(const target of [0,80,0]){const ok=applyBufferHint(receiver,target);await wait(2500);const x=await read();await wait(3000);const y=await read(),frames=y[1]-x[1];(out[target]??=[]).push({ok,frames,ms:(y[0]-x[0])/frames*1000});}
 return out;
}
run().catch(e=>({error:String(e)})).then(r=>fetch('/result',{method:'POST',body:JSON.stringify(r)}));
</script>'''
import json
done = threading.Event(); result = {}
class Handler(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        self.send_response(200); self.send_header('Content-Type', 'text/html'); self.end_headers(); self.wfile.write(page.encode())
    def do_POST(self):
        result.update(json.loads(self.rfile.read(int(self.headers['Content-Length'])))); self.send_response(204); self.end_headers(); done.set()
    def log_message(self, *a): pass
chrome = shutil.which('chromium') or shutil.which('google-chrome')
if not chrome: raise SystemExit('Chromium required')
server = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Handler)
threading.Thread(target=server.serve_forever, daemon=True).start()
with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) if sys.version_info >= (3, 10) else tempfile.TemporaryDirectory() as d:
    browser = subprocess.Popen([chrome, '--headless', '--no-sandbox', '--no-first-run', '--disable-features=WebRtcHideLocalIpsWithMdns', '--allow-loopback-in-peer-connection', '--use-fake-ui-for-media-stream', '--use-fake-device-for-media-stream', '--disable-dev-shm-usage', '--autoplay-policy=no-user-gesture-required', '--user-data-dir=' + d + '/profile', f'http://127.0.0.1:{server.server_port}/'], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    finished = done.wait(45); browser.terminate(); browser.wait(timeout=10)
print(json.dumps(result))
if not finished or 'error' in result: raise SystemExit('No measurement')
low, high = max(x['ms'] for x in result['0']), result['80'][0]['ms']
assert all(x['ok'] and x['frames'] > 30 for v in result.values() for x in v), 'hint rejected or video stalled'
assert high > low + 25, 'hint had no measurable effect'
print(f'v128 buffer hint: {low:.0f} ms at target 0, {high:.0f} ms at target 80')
