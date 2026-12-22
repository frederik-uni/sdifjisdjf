"""Logic of the v127 phone features, with the real page functions. GPU parts: ci/gpu_v127.py."""
from pathlib import Path
import subprocess, tempfile

s = (Path(__file__).resolve().parents[1] / 'src/NativePhone.cpp').read_text(encoding='utf-8')
lines = s.splitlines()
helpers = '\n'.join(next(l for l in lines if l.startswith('function ' + n + '(')) for n in
    ['qmul', 'qnorm', 'qinv', 'qlog', 'qexp', 'validDepthPlanes', 'depthDistance', 'angularVelocity'])
v126 = s[s.index('// ---- v126: control socket'):s.index('// ---- Phone thermal pressure')]
v127 = s[s.index('// ---- v127: GPU motion'):s.index('syncShared();setInterval(syncShared,350);')]
js = helpers + r'''
const controls={},listeners=[];function el(id){return controls[id]||(controls[id]={id,checked:false,value:'0',addEventListener(k,f){listeners.push(f)}});}
class HTMLVideoElement{constructor(t){this.currentTime=t}}
const localStorage={getItem(){return null}},role='headset',liveDepthCache=[null,null];let worldActors=[],worldAt=0,buttons={};
let basePose=null,lastPose=null,priorSensor=null,priorTime=0,lastSensor=0,angularRate=null,trackingOn=false,actionStatus={};const statusText=()=>{},sensor=()=>{},resetTracking=()=>{};
function remoteButton(name,f){buttons[name]=f;}const window={removeEventListener(){}};
''' + v126 + v127 + r'''
const A=require('assert'),near=(a,b,e=1e-6)=>A(Math.abs(a-b)<e,a+' vs '+b),Q=[1,0,0,0],cam=(o=[0,0,0],r=[1,0,0,0,1,0,0,0,1])=>[...r,...o,-1,1,-1,1];
// Motion texture decoding.
let px=new Uint8Array(32*6*4);px.set([255,128,255,255],0);px.set([128,0,255,255],(1*32+16)*4);let mv=decodeMotion(px,32,6);A.equal(mv[0].length,1);A.equal(mv[1].length,1);near(mv[0][0].dx,8/128);near(mv[0][0].x,.5/16);near(mv[1][0].dy,-8/48);near(mv[1][0].y,1.5/6);
// Interpolation phase: previous frame at arrival, newest after one interval, no blending over long gaps.
A.equal(interpolationPhase({ready:true,interval:40,at:100},100),0);A.equal(interpolationPhase({ready:true,interval:40,at:100},120),.5);A.equal(interpolationPhase({ready:true,interval:40,at:100},900),1);A.equal(interpolationPhase({ready:true,interval:400,at:100},120),1);A.equal(interpolationPhase({ready:false,interval:40,at:100},120),1);
A.equal(smoothInterval(0,1e6),0);A.equal(smoothInterval(0,40),40);A.equal(smoothInterval(40,60),44);A.equal(smoothInterval(40,900),0);A(!interpolationWanted());el('frameInterpolation').checked=true;A(interpolationWanted());el('rollReproject').checked=true;A(!interpolationWanted());let vid=new HTMLVideoElement(1);A.equal(interpolatedSource(vid,[8,8]),vid);
// Camera extrapolation.
let track=[],frame=(sequence,captureMs,x,generation=1)=>({sequence,generation,captureMs,cameras:[cam([x,0,0]),cam([x,0,0])]});
noteCameras(track,frame(1,1000,0));A.deepEqual(motionOffset(track,0,20),[0,0,0]);noteCameras(track,frame(2,1050,10));noteCameras(track,frame(2,1050,10));A.equal(track.length,2);near(motionOffset(track,0,50)[0],10);near(motionOffset(track,0,5000)[0],20);A.deepEqual(motionOffset(track,0,NaN),[0,0,0]);
noteCameras(track,frame(3,1100,900));A.deepEqual(motionOffset(track,0,50),[0,0,0]);noteCameras(track,frame(4,1150,0,2));A.equal(track.length,1);noteCameras(track,{cameras:[null,null]});A.equal(track.length,1);
let rise=[{captureMs:0,cameras:[cam(),cam()]},{captureMs:100,cameras:[cam([0,10,0]),cam([0,10,0])]}];near(motionOffset(rise,1,100)[1],-10);
// Neck model: eyes sit above and in front of the pivot.
A.deepEqual(neckOffset(Q),[0,0,0]);let down=neckOffset(qexp([-.5,0,0])),right=neckOffset(qexp([0,-.5,0]));A(down[1]<0&&down[2]<0);A(right[0]>0.03);near(right[1],0);A.equal(headPosition(Q),null);el('neckModel').checked=true;A(headPosition(qexp([0,-.5,0]))[0]>.03);
// Room position is expressed in the recentered frame.
let faceRight=qexp([0,-Math.PI/2,0]);let ro=roomOffset(faceRight,[1,1,1],[2,1,1]);near(ro[2],-1,1e-6);near(ro[0],0,1e-6);A.equal(roomOffset(null,[0,0,0],[0,0,0]),null);
acceptXR({w:1,x:0,y:0,z:0},{x:1,y:2,z:3},10);A.deepEqual(xrBase,[1,2,3]);acceptXR({w:1,x:0,y:0,z:0},{x:1.5,y:2,z:3},20);xrSession={};near(headPosition(Q)[0],.5);acceptXR({w:1,x:0,y:0,z:0},{x:9,y:2,z:3},30);A.equal(headPosition(Q)[0],1);listeners.forEach(f=>f());near(headPosition(Q)[0],0);xrSession=null;
// Actor cells: camera looks along world +Y; an actor 200 units ahead covers the middle, not the ground or sky.
const north=cam([0,0,64],[1,0,0,0,0,1,0,1,0]),planes=[1,5000],raw=d=>Math.round(65534*(1-1/d)/(1-1/5000)),n=32,grid=d=>Array(n*n).fill(raw(d));
const actor={id:5,x:0,y:200,z:0,radius:30,height:128,kind:'person',speed:0};let cells=actorCells(grid(200),n,planes,false,north,[actor]);A.equal(cells[16*n+16],1);A.equal(cells[16*n],0);A.equal(cells[2*n+16],0);A.equal(cells[30*n+16],0);
A.equal(actorCells(grid(400),n,planes,false,north,[actor]).some(Boolean),false);A.equal(actorCells(grid(200),n,planes,false,null,[actor]).some(Boolean),false);
cells=actorCells(grid(200),n,planes,false,north,[{...actor,x:25},{...actor,x:-25}]);A.equal(cells[16*n+17],1);A.equal(cells[16*n+14],2);
// Heat: living warm, undead cold, background cool.
A(actorHeat({kind:'person',speed:350})>actorHeat({kind:'person',speed:0}));A(actorHeat({kind:'undead',speed:350})<.2);let img=new Uint8ClampedArray(n*n*4),pack={samples:grid(200),side:n};
paintActors(img,pack,false,{planes,camera:north,strength:1},'fullThermal',[actor]);const at=(x,y)=>[...img.slice((y*n+x)*4,(y*n+x)*4+4)];A(at(16,16)[0]>200);A(at(0,0)[0]<80);A(at(0,0)[3]>200);
paintActors(img,pack,false,{planes,camera:north,strength:1},'fullObjects',[actor]);A.equal(at(0,0)[3],0);A(at(16,16)[3]>100);
worldActors=[actor];worldAt=performance.now();let entry={at:performance.now(),age:0,side:n,samples:grid(200),planes,camera:north};A(actorVisible(entry,actor,false));A(!actorVisible({...entry,cellsAt:-1,samples:grid(100)},actor,false));A(!actorVisible({...entry,age:900},actor,false));A.equal(sourceActor({id:5}),actor);
// Stereo geometry.
let st=stereoConsistency([cam([0,0,0]),cam([3.5,0,0])],3.5);A(st.ok);near(st.baseline,3.5);A(!stereoConsistency([cam(),cam([3.5,0,5])],3.5).ok);A(!stereoConsistency([cam(),cam([3.5,4,0])],3.5).ok);A(!stereoConsistency([cam(),cam([9,0,0])],3.5).ok);A.equal(stereoConsistency([null,cam()],1),null);
let c=Math.cos(.05),z=Math.sin(.05);A(!stereoConsistency([cam(),cam([3.5,0,0],[c,z,0,-z,c,0,0,0,1])],3.5).ok);
// Stage timing and drops.
let sync={offset:1000,rtt:4},stage=stageTimes(sync,{captureMs:1100,sentMs:1110},{receiveTime:115,expectedDisplayTime:130});A.deepEqual(stage,{capture:10,network:5,display:15});A.equal(stageTimes(sync,{captureMs:1100,sentMs:1110},{receiveTime:109,expectedDisplayTime:130}).network,0);A.equal(stageTimes(sync,{captureMs:1100,sentMs:1110},{receiveTime:50,expectedDisplayTime:130}),null);A.equal(stageTimes(null,{},{}),null);recordStages(stage);A(stageLabel().includes('network 5'));
A.deepEqual(dropAttribution({pairs:0,encodedPairs:0,unsentPairs:0,rejectedPairs:0,presented:0},{pairs:100,encodedPairs:90,unsentPairs:4,rejectedPairs:3,presented:85}),{stereo:3,pacing:6,encoder:4,network:5});A.equal(dropAttribution({pairs:5,encodedPairs:0,unsentPairs:0,rejectedPairs:0,presented:0},{pairs:1,encodedPairs:0,unsentPairs:0,rejectedPairs:0,presented:0}),null);
buttons['Start or stop position tracking (WebXR)']().then(()=>A.fail('unsupported browser accepted'),()=>console.log('v127 feature tests passed'));
'''
js = 'const isSecureContext=false;\n' + js
with tempfile.TemporaryDirectory() as d:
    path = Path(d) / 'v127.js'
    path.write_text(js, encoding='utf-8')
    subprocess.run(['node', str(path)], check=True)
