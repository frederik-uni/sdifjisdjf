"""Behaviour of the v126 phone features, with the real page functions."""
from pathlib import Path
import os, re, subprocess, tempfile

root = Path(__file__).resolve().parents[1]
s = (root / 'src/NativePhone.cpp').read_text(encoding='utf-8')
features = s[s.index('// ---- v126: control socket'):s.index('syncShared();setInterval(syncShared,350);')]
names = ['qmul', 'qnorm', 'qinv', 'qlog', 'qexp', 'validDepthPlanes', 'depthDistance', 'matchedRoll', 'matchedShift', 'rollFirst']
helpers = '\n'.join(next(l for l in s.splitlines() if l.startswith('function ' + n + '(')) for n in names)
# Stop before the browser-only blocks; those are covered by the syntax and integration tests.
pure = features[:features.index('// ---- Phone thermal pressure')]
js = helpers + '''
const localStorage={getItem(){return null}},role='headset',liveDepthCache=[null,null];
''' + pure + '''
function withController''' + features.split('function withController', 1)[1].splitlines()[0] + r'''
const A=require('assert'),near=(a,b,e=1e-6)=>A(Math.abs(a-b)<e,a+' vs '+b);
// Clock and latency: keep the tightest exchange, reject impossible ones.
let c=clockSample(null,100,120,5110);A.equal(c.offset,5000);A.equal(clockSample(c,200,260,9999),c);
near(clockSample(c,200,210,5206).offset,5001);A.equal(clockSample(c,5,1,0),c);
A.equal(streamLatency(c,{captureMs:5100},150),50);A.equal(streamLatency(c,{captureMs:6000},150),null);A.equal(streamLatency(null,{},1),null);
A.equal(percentile([5,1,3],.5),3);A.equal(percentile([],.5),null);
// Binary depth layout shared with queueDepth() in NativePhone.cpp.
let buf=new ArrayBuffer(96+2048),dv=new DataView(buf);dv.setUint32(0,1,true);dv.setUint32(4,1,true);dv.setFloat64(8,77,true);dv.setFloat64(16,12.5,true);for(let i=0;i<18;i++)dv.setFloat32(24+i*4,i+1,true);dv.setUint16(98,4660,true);
let m=parseSocketDepth(buf);A.equal(m.eye,1);A.equal(m.serial,77);A.equal(m.age,12.5);A.deepEqual(m.packet.planes,[17,18]);A.equal(m.camera[15],16);A.equal(m.packet.samples[1],4660);A.throws(()=>parseSocketDepth(new ArrayBuffer(97)));
// Cameras: identity looks along +Z with 90 degree frustum.
const cam=(o=[0,0,0],r=[1,0,0,0,1,0,0,0,1])=>[...r,...o,-1,1,-1,1],I=cam();
A(validCamera(I));A(!validCamera(null));A(!validCamera(I.with?I.with(0,NaN):[NaN,...I.slice(1)]));
let p=projectWorld(I,[5,5,10]);near(p[0],.75);near(p[1],.25);A.equal(projectWorld(I,[0,0,-1]),null);
let q=cam([3,-2,7],[0,0,1,0,1,0,-1,0,0]),w=viewToWorld(q,cameraRay(q,.3,.6).map(v=>v*20)),back=projectWorld(q,w);near(back[0],.3);near(back[1],.6);near(back[2],20);
// A flat wall at 100 units; moving 50 forward leaves it at 50, sideways shifts it.
const planes=[1,1000],raw=(d,rev)=>{let z=(1-1/d)/(1-1/1000);return Math.round(65534*(rev?1-z:z));},wall=d=>Array(1024).fill(raw(d));
for(const rev of [false,true]){let g=alignDepth(Array(1024).fill(raw(100,rev)),32,planes,rev,I,cam([0,0,50]));near(rawDistance(g[16*32+16],planes,rev),50,1);}
let side=alignDepth(wall(100),32,planes,false,I,cam([100,0,0]));A.equal(side[16*32+31],65535);A(side[16*32+2]<65535);A.equal(alignDepth(wall(100),32,planes,false,null,I),null);
// Forward motion produces depth-dependent expansion that camera flow removes; an independent mover survives.
const from=I,to=cam([0,0,10]),depth={side:32,samples:wall(100),planes},vs=[];
for(let y=.2;y<.9;y+=.3)for(let x=.2;x<.9;x+=.3){let r=cameraRay(to,x,y),o=projectWorld(from,viewToWorld(to,r.map(v=>v*100)));vs.push({x,y,vx:(x-o[0])/.1,vy:(y-o[1])/.1});}
let flow=cameraFlow(vs,from,to,depth,.1,1,false);A(flow.every(v=>Math.hypot(v.vx,v.vy)<.01));
let mixed=vs.map(v=>({...v}));mixed[0].vx+=1;near(cameraFlow(mixed,from,to,depth,.1,1,false)[0].vx,1,.01);
A.equal(cameraFlow(vs,from,from,depth,.1,1,false),vs);A.equal(cameraFlow(vs.map(v=>({...v,vx:0,vy:0})),from,to,depth,.1,1,false)[0].vx,0);
// Frame-synchronized depth selection.
let h=[{serial:1,at:0,age:0},{serial:2,at:100,age:0}];A(pickDepth(h,1,120).exact);A(!pickDepth(h,9,120).exact);A.equal(pickDepth(h,1,5000),null);A.equal(pickDepth(h,9,900),null);A.equal(pickDepth([{serial:0,at:100,age:0}],0,110).exact,false);
// Normals: the wall faces the camera; world axes follow camera rotation.
let nrm=surfaceNormal(wall(100),32,16*32+16,false,planes,I);near(nrm[2],-1,1e-3);
nrm=surfaceNormal(wall(100),32,16*32+16,false,planes,q);near(nrm[0],-1,1e-3);A.equal(surfaceNormal(wall(100),32,0,false,planes,I),null);A.equal(surfaceNormal(wall(100),32,528,false,planes,null),null);
// Echo pulse is brightest as it passes.
let echo=t=>echoOverlay(raw(100),false,{planes,strength:1,now:t})[3];A(echo(65)>.8);A(echo(1)<.05);A(echo(900)<.05);A.equal(echoOverlay(65535,false,{planes,strength:1})[3],0);
// Map: bounded, expiring, heading-relative.
let map=new Map();A(mapDepth(map,{camera:I,planes,side:32,samples:wall(100)},0,false)>0);let size=map.size;A(size>0);mapDepth(map,{camera:I,planes,side:32,samples:Array(1024).fill(65535)},mapAge+1,false);A.equal(map.size,0);A.equal(mapDepth(map,{camera:null,planes},0,false),0);
let north=cam([0,0,0],[1,0,0,0,0,1,0,1,0]);let mp=mapPoint(north,[0,8,0],2048);A(mp[1]>.2);A(Math.abs(mp[0])<.05);A(mapPoint(north,[8,0,0],2048)[0]>.2);A.equal(mapPoint(north,[100,0,0],2048),null);
// Overscan crop keeps the optical centre.
A.deepEqual(croppedFrustum(I,1),[-1,1,-1,1]);let cf=croppedFrustum([...I.slice(0,12),-1.5,.9,-1.2,1.2],1.2);near(cf[0],-1.3);near(cf[1],.7);
// Head rotation: looking right is -Y in the device frame and samples further right.
let Q=[1,0,0,0],warp=headWarp(Q,qexp([0,-.05,0])),ray=qmul(qmul(warp,[0,0,0,1]),qinv(warp));A(ray[1]>.04);
warp=headWarp(Q,qexp([.05,0,0]));ray=qmul(qmul(warp,[0,0,0,1]),qinv(warp));A(ray[2]<-.04);A.equal(headWarp(Q,qexp([.5,0,0])),null);
// The small-angle paths agree: looking right moves content left, up moves it down, tilting right turns it counter-clockwise.
let legacy=(v,f)=>f(rollFirst(Q),rollFirst(qexp(v)));A(legacy([0,-.05,0],(a,b)=>matchedShift(a,b,1,1)).x<-.04);A(legacy([.05,0,0],(a,b)=>matchedShift(a,b,1,1)).y>.04);A(legacy([0,0,-.05],matchedRoll)<-.04);
// Trails.
let tr=new Map();updateTrails(tr,[{id:1,x:0,y:0,z:0}],0);updateTrails(tr,[{id:1,x:10,y:0,z:0}],100);A.equal(tr.get(1).length,1);updateTrails(tr,[{id:1,x:100,y:0,z:0,tracked:true,speed:350}],200);A.equal(tr.get(1).length,2);
let to2=trailObjects(tr,[0,-100,0,0],200,'heat');near(to2[0].forward,100);near(to2[0].right,0);A(trailSignal(to2[1])[0]>.9);A(trailSignal({...to2[1],age:20000})[0]<.1);A.deepEqual(trailObjects(tr,null,0,'scent'),[]);updateTrails(tr,[],99999);A.equal(tr.size,0);
// Context switching: combat immediately, otherwise with hold.
A.equal(contextMode({interior:true},[]),'traps');A.equal(contextMode({weather:'snow'},[]),'movementSound');A.equal(contextMode({gameHour:23},[]),'attention');A.equal(contextMode(null,[]),'environment');
A.equal(updateAutoMode({interior:true},[],0),'traps');A.equal(updateAutoMode({},[],1000),'traps');A.equal(updateAutoMode({},[{hostile:true,targetsPlayer:true}],1001),'context');A.equal(updateAutoMode({},[],5000),'environment');
// Signals.
A(extraSignal({trap:'trap',distance:0},'traps')[0]===1);A.equal(extraSignal({sound:'bow',ageMs:3000,distance:1},'soundEvents')[0],0);A.equal(extraSignal({},'motion'),null);A.equal(nativeGait({state:'constructor'}),null);A(nativeGait({state:'sprint'})[0]===1);
A(detectionSignal(10)[0]>detectionSignal(-5)[0]);A.equal(detectionSignal(-1000)[0],0);A.equal(lightBrightness({light:true,radius:100,fade:1,distance:100}),0);A.equal(lightBrightness({light:true,distance:1}),null);A.equal(materialLabel('snow'),'Ground: Snow');A.equal(materialLabel('<b>'),'');
// Axis calibration from three gestures, including a rotated, mirrored-label sensor.
A.deepEqual(axesFromGestures([.5,0,0],[0,-.5,0],[0,0,-.5]),identityAxes);let ax=axesFromGestures([0,.5,.02],[.5,0,0],[0,.01,-.5]);A.deepEqual(ax,[[1,1],[0,-1],[2,1]]);
let up=qlog(remapPose(qexp([0,.3,0]),ax));near(up[0],.3);A.equal(axesFromGestures([.5,0,0],[.5,0,0],[0,0,.5]),null);A.equal(axesFromGestures([.05,0,0],[0,.5,0],[0,0,.5]),null);A.equal(axesFromGestures([.4,.4,0],[0,.5,0],[0,0,.5]),null);
// Drift: only while still and nearly centered, never past center.
let off=qexp([0,.1,0]),still=[0,0,0],b1=driftStep(Q,off,60,still,100);near(qlog(qmul(qinv(b1),off))[1],.1-Math.PI/1800,1e-6);A.equal(driftStep(Q,off,0,still,100),Q);A.equal(driftStep(Q,off,60,[0,.001,0],100),Q);A.equal(driftStep(Q,qexp([0,1,0]),60,still,100),Q);
// Settings receipt.
let ap={width:8,height:8,separation:3.5,convergence:0,overscan:.1,left:[0,0,0,0,0,0,0],right:[0,0,0,0,0,0,0],active:true,quality:80,black:true,fps:20,bitrate:3000,independent:false},st={width:'8',height:'8',separation:'3.5',convergence:'0',overscan:'0.1',quality:'80',black:true,rtcMode:true,adaptive:true,fps:'30',bitrate:'4000',independent:false};
for(const e of ['left','right'])for(const k of ['yaw','pitch','roll','fov','x','y','z'])st[e+k]='0';A.deepEqual(appliedDifferences(ap,st),[]);A.equal(appliedDifferences(ap,{...st,adaptive:false}).length,2);A.equal(appliedDifferences(ap,{...st,rightyaw:'5'}).length,1);
let bench=benchmarkSummary({applied:{pairs:10,encodedPairs:0},health:{processCpuTimeMs:0}},{applied:{pairs:310,encodedPairs:300},health:{processCpuTimeMs:20000}},10,[40,50,60]);A.equal(bench.pairsPerSecond,30);A.equal(bench.processCpuCores,2);A.equal(bench.latencyP50Ms,50);A.equal(bench.unsentPerSecond,null);
A.equal(withController('/shared?token=x&base=&data=aa','0'),'/shared?ctl=0&token=x&base=&data=aa');
'''
with tempfile.TemporaryDirectory() as d:
    path = Path(d) / 'v126.js'
    path.write_text(js, encoding='utf-8')
    subprocess.run(['node', str(path)], check=True)
    exe = str(Path(d) / 'v126')
    subprocess.run([os.environ.get('CXX', 'g++'), '-std=c++20', str(root / 'tests/v126_test.cpp'), '-o', exe], check=True)
    subprocess.run([exe], check=True)
# MSVC rejects any string literal over 16380 bytes.
literals = re.findall(r'R"HTML\((.*?)\)HTML"', s, re.S)
assert len(literals) > 1 and max(len(x.encode()) for x in literals) <= 16380
assert ''.join(literals).count('<script>') == 1 and ''.join(literals).endswith('</script>')
print('v126 feature tests passed')
