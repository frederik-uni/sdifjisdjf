#include "NativePhone.h"
#include "ScopeExit.h"
#include "RuntimeHealth.h"
#include "PresentationPolicy.h"
#include "DeviceAccess.h"
#include "DepthSample.h"
#include "RenderInventory.h"
#include "StereoTiming.h"
#include "SceneReport.h"
#include "WorldSignals.h"
#include "VideoStream.h"
#include "EncoderCapabilities.h"
#include "EyeProfile.h"
#include "EyeProfileRuntime.h"
#include "CameraMath.h"
#include "ControllerLease.h"
#include "GpuDepth.h"
#include "GpuNv12.h"
#include "GpuShare.h"
#include "StereoI420.h"
#include "WebSocket.h"
#include <winsock2.h>
#include <ws2tcpip.h>
#include <psapi.h>
#pragma comment(lib, "Psapi.lib")
#include <d3d11.h>
#include <dxgi.h>
#include <wrl/client.h>
#include <bcrypt.h>
#include <charconv>
#include <turbojpeg.h>
#include <shlobj.h>
#include <fstream>
#include <array>
#include <cstring>
#include <algorithm>
#include <cmath>
#include <thread>
#include <mutex>
#include <deque>
#include <sstream>
using Microsoft::WRL::ComPtr;
namespace nativephone {
namespace {
using phonevr::HealthEvent;
void health(HealthEvent e) noexcept {phonevr::runtimeHealth().record(e);}
using Clock = std::chrono::steady_clock;
struct SharedPair;
struct State {
    std::mutex lock;
    std::mutex lifecycle;
    std::atomic<bool> running{false};
    std::atomic<bool> independent{false};
    std::thread worker;
    std::string token, headsetToken;
    unsigned width=0,height=0;
    Clock::time_point expires{};
    std::vector<unsigned char> eyes[2], pair;
    bool fresh[2]{};
    unsigned generation=0;
    unsigned quality=80;
    unsigned bitrate=4000,fps=30;
    unsigned long long sequence=0;
    Clock::time_point pairAt{}, eyeAt[2]{};
    double pairSkewMs=-1; unsigned long long rejectedPairs=0;
    using Cameras=std::array<cameramath::Camera,2>; using Serials=std::array<unsigned long long,2>;
    // Per-eye state captured with the image, then carried to the encoder and phone.
    struct PairInfo { Serials serials{}; Cameras cameras{}; double captureMs=0; };
    struct FrameRecord { unsigned generation,rtp; unsigned long long sequence; double processing; Clock::time_point at; std::array<std::array<float,4>,2> poses; PairInfo info{}; }; std::deque<FrameRecord> frameHistory;
    unsigned sentGeneration=0, sentRtp=0; unsigned long long sentSequence=0; double sentProcessingMs=0; Clock::time_point sentAt{}; std::array<std::array<float,4>,2> sentPose{}; PairInfo sentInfo{};
    Serials eyeSerial{}; Cameras eyeCamera{}; PairInfo pairInfo{};
    bool eyePlanar[2]{}, pairPlanar=false, gpuNv12=false, gpuNv12Failed=false, gpuDepth=false;
    unsigned long long encodedPairs=0,unsentPairs=0;
    // Newest stereo texture for an encoder on the GPU; replaces `pair` while sharing works.
    std::shared_ptr<SharedPair> sharedPair; unsigned long long sharedSequence=0;
    std::array<std::array<float,4>,2> eyePose{}, pairPose{};
    unsigned actualWidth=0,actualHeight=0;
    unsigned actualFormat=0,actualSamples=0;
    unsigned depthWidth=0,depthHeight=0,depthFormat=0,depthSamples=0;
    Clock::time_point depthProbe{};
    unsigned depthValid=0; float depthMin=0,depthMax=0;
    bool depthRead=false; unsigned depthSide=32,depthHz=1; unsigned depthRevision=0;
    struct EyeDepth { std::vector<unsigned char> grid; unsigned side=32; Clock::time_point at{}; unsigned generation=0, valid=0; std::array<float,2> planes{}; unsigned long long serial=0; cameramath::Camera camera{}; }; std::array<EyeDepth,2> eyeDepth{}; std::array<Clock::time_point,2> eyeProbe{};
    std::array<std::string,2> inventory{};
    std::array<Clock::time_point,2> inventoryAt{};
    Clock::time_point inventoryUntil{};
    bool black=true;
    bool sparsePresent=false;
    Clock::time_point lastPresent{};
    bool rtcActive=false;
    HWND window=nullptr;
    std::array<float,4> pose{1,0,0,0}; std::array<float,3> position{}; Clock::time_point poseTime{};
};
struct SharedPair : phonevideo::SharedStereo {
    unsigned generation=0,width=0,height=0;
    bool has[2]{};
    Clock::time_point at[2]{};
    std::array<std::array<float,4>,2> poses{};
    State::Serials serials{};
    State::Cameras cameras{};
};
// Requires State::lock.
bool sharedCurrent(const State& s){return s.sharedPair&&s.sharedSequence==s.sequence&&s.sharedPair->generation==s.generation;}
State& state(){ static auto* s=new State; return *s; }
double clockMs(Clock::time_point t){return std::chrono::duration<double,std::milli>(t.time_since_epoch()).count();}
std::string cameraJson(const cameramath::Camera& c){
    if(!c.valid)return "null";
    std::string out="[";auto add=[&](float v){if(out.size()>1)out+=',';out+=std::format("{}",v);};
    for(float v:c.rotation)add(v);for(float v:c.origin)add(v);for(float v:c.frustum)add(v);
    return out+"]";
}
std::string frameJson(const State::FrameRecord& f){
    const auto& a=f.poses[0];const auto& b=f.poses[1];
    return std::format("{{\"generation\":{},\"sequence\":{},\"rtpTimestamp\":{},\"processingMs\":{},\"captureMs\":{:.3f},\"sentMs\":{:.3f},\"serials\":[{},{}],\"cameras\":[{},{}],\"poses\":[[{},{},{},{}],[{},{},{},{}]]}}",
        f.generation,f.sequence,f.rtp,f.processing,f.info.captureMs,clockMs(f.at),f.info.serials[0],f.info.serials[1],cameraJson(f.info.cameras[0]),cameraJson(f.info.cameras[1]),a[0],a[1],a[2],a[3],b[0],b[1],b[2],b[3]);
}
// Desired headset state, shared by the HTTP worker and the control socket.
std::atomic<unsigned> remoteMode{0},recenterSerial{0};
controllerlease::Lease lease; // HTTP worker only
constexpr unsigned maxSide=2048;
double poseDelta(const std::array<float,4>& a,const std::array<float,4>& b){double dot=0,aa=0,bb=0;for(unsigned i=0;i<4;++i){dot+=double(a[i])*b[i];aa+=double(a[i])*a[i];bb+=double(b[i])*b[i];}if(!std::isfinite(dot)||!std::isfinite(aa)||!std::isfinite(bb)||aa<1e-8||bb<1e-8)return -1;return 2*std::acos(std::clamp(std::abs(dot)/std::sqrt(aa*bb),0.0,1.0))*180/3.141592653589793;}

// Encode on the HTTP worker, never on the render thread.
std::vector<unsigned char> jpeg(const std::vector<unsigned char>& pixels,unsigned w,unsigned h,unsigned quality){
    auto handle=tjInitCompress(); if(!handle){health(HealthEvent::jpegFailed);return {};}
    unsigned char* buffer=nullptr; unsigned long size=0;
    phonevr::ScopeExit cleanup([&]() noexcept { if(buffer)tjFree(buffer);tjDestroy(handle); });
    int result=tjCompress2(handle,pixels.data(),static_cast<int>(w),0,static_cast<int>(h),TJPF_BGRA,&buffer,&size,TJSAMP_420,static_cast<int>(quality),TJFLAG_FASTDCT);
    std::vector<unsigned char> out;
    if(result==0 && buffer)out.assign(buffer,buffer+size);else health(HealthEvent::jpegFailed);
    return out;
}
struct DepthReadback { ComPtr<ID3D11Texture2D> texture; bool pending=false; unsigned format=0,generation=0,side=32,width=0,height=0,revision=0; bool right=false; std::array<float,2> planes{}; Clock::time_point captured{}; ComPtr<ID3D11Device> device; unsigned long long serial=0; cameramath::Camera camera{}; phonedepth::Reducer reducer; };
DepthReadback& depthReadback(){static auto* r=new DepthReadback;return *r;}
struct Slot { ComPtr<ID3D11Texture2D> texture,nv12; bool pending=false,right=false,rgba=false,planar=false; cameramath::Camera camera{}; unsigned generation=0; unsigned long long serial=0; std::array<float,4> pose{}; Clock::time_point captured{}; };
struct Readback { Slot slots[3]; ComPtr<ID3D11Device> device; unsigned w=0,h=0; DXGI_FORMAT format=DXGI_FORMAT_UNKNOWN; unsigned long long serial=0, latest[2]{}; phonevideo::Nv12Processor processor;
    // Shared textures: one is filled, some wait for the GPU, the encoder may hold the newest two.
    std::array<std::shared_ptr<SharedPair>,6> ring; std::shared_ptr<SharedPair> filling; std::deque<std::shared_ptr<SharedPair>> waiting; ComPtr<ID3D11Texture2D> eyeNv12; };
Readback& readback(){static auto* r=new Readback;return *r;}
bool sendall(SOCKET c,const char* p,size_t n){auto deadline=Clock::now()+std::chrono::seconds(3);while(n){if(!state().running||Clock::now()>=deadline)return false;int k=send(c,p,static_cast<int>(std::min<size_t>(n,65536)),0);if(k<=0)return false;p+=k;n-=static_cast<size_t>(k);}return true;}
void reply(SOCKET c,const char* status,const char* type,const char* p,size_t n,std::string_view extra={}){auto h=std::format("HTTP/1.1 {}\r\nContent-Type: {}\r\nContent-Length: {}\r\nCache-Control: no-store\r\nConnection: close\r\nX-Content-Type-Options: nosniff\r\nReferrer-Policy: no-referrer\r\n{}\r\n",status,type,n,extra);if(sendall(c,h.data(),h.size()))sendall(c,p,n);}
void msg(SOCKET c,const char* status,std::string_view s){reply(c,status,"text/plain",s.data(),s.size());}
// MSVC rejects literals over 16380 bytes (C2026): join parts at startup. Seams sit in JavaScript line comments.
constexpr std::string_view pageParts[]={R"HTML(<!doctype html><meta name="viewport" content="width=device-width,initial-scale=1"><style>:root{color-scheme:light dark;--bg:light-dark(#f5f7f6,#111615);--side:light-dark(#e4ebe8,#182120);--ink:light-dark(#15201e,#e9efed);--soft:light-dark(#4f605c,#a3b3af);--line:light-dark(#cfdad6,#2c3a37);--main:light-dark(#0f5c4d,#8fd3bd);--on:light-dark(#fff,#0c1f1a);--warn:light-dark(#9a3412,#f0a27c)}
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--ink);font:16px/1.5 system-ui,sans-serif}[hidden]{display:none!important}
#view{position:fixed;inset:0;width:100%;height:100%;background:black;display:none}
button,input,select{font:inherit;color:inherit}button{min-height:44px;padding:8px 18px;border-radius:10px;border:1px solid var(--line);background:var(--bg);cursor:pointer}button:hover{border-color:var(--main)}button:disabled{opacity:.45;cursor:default}button.main{background:var(--main);color:var(--on);border-color:var(--main);font-weight:650}
:focus-visible{outline:3px solid var(--main);outline-offset:2px}a{color:var(--main)}
input[type=number],input[type=text],input:not([type]),select{min-height:44px;padding:6px 10px;border:1px solid var(--line);border-radius:10px;background:var(--bg)}input[type=number]{width:92px}select{max-width:min(320px,100%)}input[type=range]{accent-color:var(--main);width:150px;min-height:32px}
input[type=checkbox]{appearance:none;flex:none;width:52px;height:30px;margin:0;border-radius:15px;background:var(--line);position:relative;cursor:pointer}input[type=checkbox]::after{content:"";position:absolute;left:3px;top:3px;width:24px;height:24px;border-radius:50%;background:#fff;transition:left .12s}input[type=checkbox]:checked{background:var(--main)}input[type=checkbox]:checked::after{left:25px}
#app{display:grid;grid-template-columns:216px minmax(0,1fr);min-height:100vh}#app nav{background:var(--side);padding:22px 12px;position:sticky;top:0;height:100vh;display:flex;flex-direction:column;gap:2px;overflow:auto}#app nav b{font-size:20px;padding:0 12px 14px}#app nav button{text-align:start;border:0;background:none;padding:8px 12px;flex:none}#app nav button[aria-current]{background:var(--main);color:var(--on);font-weight:600}
#app main{max-width:820px;width:100%;padding:0 clamp(16px,4vw,44px) 120px}#bar{position:sticky;top:0;z-index:2;background:var(--bg);display:flex;align-items:center;gap:14px;padding:14px 0;border-bottom:1px solid var(--line)}#bar span{flex:1;min-width:0}
h1{font-size:clamp(28px,4vw,38px);line-height:1.1;margin:30px 0 8px;text-wrap:balance}h2{font-size:19px;margin:34px 0 2px}.intro,.row small,.note{color:var(--soft)}.intro{margin:0 0 6px;max-width:62ch}.note{margin:10px 0;overflow-wrap:anywhere}
.row{display:flex;flex-wrap:wrap;align-items:center;gap:8px 12px;padding:13px 0;border-bottom:1px solid var(--line)}.row>.txt{flex:1 1 270px;min-width:0}.row label,.row strong{font-weight:600;display:block}.row small{display:block;font-size:14px;line-height:1.4;max-width:60ch}.row:not(:has(.eye:not([hidden]))):has(.eye){display:none}.unit{color:var(--soft);min-width:2.2em}
.eye{display:flex;align-items:center;gap:6px;font-size:14px;color:var(--soft)}.eye button{min-width:44px;padding:4px}.eye input[type=number]{width:78px}.eye select{max-width:150px}
details.more{margin-top:26px;border-top:2px solid var(--line)}details.more>summary{cursor:pointer;font-weight:650;font-size:17px;padding:14px 0}
#next{padding:clamp(20px,4vw,34px);margin:24px 0 0;border-radius:18px;background:var(--side)}#next h1{margin-top:0}#next p{margin:0 0 18px;max-width:56ch;font-size:17px}#next.warn h1{color:var(--warn)}#link{display:block;overflow-wrap:anywhere;user-select:all;padding:12px;margin:0 0 14px;border-radius:10px;background:var(--bg)}
#steps{list-style:none;margin:18px 0 0;padding:0;display:grid;grid-template-columns:repeat(4,minmax(0,1fr));gap:12px}#steps li{border-top:5px solid var(--line);padding-top:8px;font-weight:600}#steps li small{display:block;font-weight:400;color:var(--soft)}#steps li.ok{border-color:var(--main)}#steps li.now{border-color:var(--warn)}
#tiles{display:grid;grid-template-columns:repeat(auto-fill,minmax(150px,1fr));gap:10px;margin:14px 0}#tiles button{text-align:start;padding:14px;height:100%;display:flex;flex-direction:column}#tiles small{display:block;color:var(--soft);line-height:1.35}#tiles button[aria-pressed=true]{border:2px solid var(--main);padding:13px;background:var(--side)}
#previewImage{border-radius:14px}#depthCanvas{position:static!important}#toast{position:fixed;left:50%;bottom:22px;transform:translateX(-50%);max-width:min(640px,calc(100vw - 32px));padding:12px 18px;border-radius:12px;background:var(--ink);color:var(--bg);z-index:5;overflow-wrap:anywhere}
#hs{min-height:100vh;display:flex;flex-direction:column;justify-content:center;gap:14px;max-width:620px;margin:auto;padding:24px max(20px,env(safe-area-inset-left))}#hs h1{margin:0}#hs p{margin:0;color:var(--soft)}#hs ol{margin:0;padding-left:1.3em}#hs button.main{min-height:64px;font-size:20px}#hs details button{margin:0 8px 8px 0}#hs summary{cursor:pointer;padding:10px 0;font-weight:600}
#guide{position:fixed;inset:0;z-index:5;overflow:auto;background:var(--bg);display:flex;flex-direction:column;justify-content:safe center;gap:20px;padding:32px max(24px,calc(50vw - 400px));font-size:20px;outline:none}#guide h1{font-size:clamp(34px,6vw,58px);margin:0}#guide p{margin:0;max-width:60ch}#guide .keys{font-weight:650}#guide .track{height:8px;border-radius:4px;background:var(--line);overflow:hidden}#guide .track i{display:block;height:100%;width:0;background:var(--main)}#guide .choices,#guide .foot{display:flex;flex-wrap:wrap;align-items:center;gap:12px}#guide .foot{font-size:17px}#guide .foot button{margin-inline-start:auto}#next button+button{margin-inline-start:10px}
@media(max-width:760px){#app{display:block}#app nav{position:static;height:auto;flex-direction:row;padding:10px}#app nav b{display:none}#app nav button{white-space:nowrap}#steps{grid-template-columns:1fr 1fr}.row>.txt{flex-basis:100%}}
@media(prefers-reduced-motion:reduce){*{transition:none!important}}
//)HTML",R"HTML(
</style><h2>PhoneVR native v128</h2><p>Enter actual game per-eye resolution. Coordinates are physical screen pixels in landscape.</p><div id="fields"></div><fieldset><legend>Lens regions (width / height)</legend><input id="lw" type="number" value="850"><input id="lh" type="number" value="850"><input id="rw" type="number" value="850"><input id="rh" type="number" value="850"><button id="fit">Fit screen halves</button><button id="derive">Calculate common resolution</button></fieldset><fieldset><legend>Video</legend><label>kbps <input id="bitrate" type="number" min="500" max="20000" value="4000"></label><label>FPS <input id="fps" type="number" min="10" max="60" value="30"></label><label>Radial distortion <input id="distortion" type="number" min="-0.3" max="0.5" step="0.01" value="0"></label><label><input id="independentOptics" type="checkbox">Independent eye distortion</label><label>Left <input id="leftDistortion" type="number" min="-0.3" max="0.5" step="0.01" value="0"></label><label>Right <input id="rightDistortion" type="number" min="-0.3" max="0.5" step="0.01" value="0"></label><label>L optical Gain <input id="optLGain" type="number" min="0" max="2" step="0.05" value="1"></label><label>L optical Red <input id="optLRed" type="number" min="0" max="2" step="0.05" value="1"></label><label>L optical Green <input id="optLGreen" type="number" min="0" max="2" step="0.05" value="1"></label><label>L optical Blue <input id="optLBlue" type="number" min="0" max="2" step="0.05" value="1"></label><label>L optical CA <input id="optLCA" type="number" min="-0.08" max="0.08" step="0.005" value="0"></label><label>L optical Margin <input id="optLMargin" type="number" min="0" max="0.2" step="0.01" value="0"></label><label>R optical Gain <input id="optRGain" type="number" min="0" max="2" step="0.05" value="1"></label><label>R optical Red <input id="optRRed" type="number" min="0" max="2" step="0.05" value="1"></label><label>R optical Green <input id="optRGreen" type="number" min="0" max="2" step="0.05" value="1"></label><label>R optical Blue <input id="optRBlue" type="number" min="0" max="2" step="0.05" value="1"></label><label>R optical CA <input id="optRCA" type="number" min="-0.08" max="0.08" step="0.005" value="0"></label><label>R optical Margin <input id="optRMargin" type="number" min="0" max="0.2" step="0.01" value="0"></label><label>Optical preset <select id="optics"><option value="0">Neutral</option><option value="0.12">Gentle barrel</option><option value="0.25">Wide barrel</option><option value="-0.15">Pincushion</option></select></label><label><input id="reconnect" type="checkbox">Reconnect after disconnect</label><label><input id="adaptive" type="checkbox">Adaptive bitrate</label><label>Stream preset <select id="streamPreset"><option value="custom">Custom</option><option value="low">Low bandwidth</option><option value="balanced">Balanced</option><option value="high">High quality</option></select></label><span id="adaptStatus"></span><p id="diag"></p><button id="tracking">Enable head tracking</button><button id="recenter">Recenter</button><span id="trackingStatus"></span><fieldset><legend>Head tracking tuning</legend><label>Update rate (Hz) <input type="number" id="trackHz" min="20" max="60" value="50" step="1"></label> <label>Smoothing (ms) <input type="number" id="trackSmooth" min="0" max="200" value="25" step="1"></label> <label>Prediction (ms) <input type="number" id="trackPredict" min="0" max="80" value="20" step="1"></label> <label>Yaw sensitivity (%) <input type="number" id="trackYaw" min="0" max="200" value="100" step="1"></label> <label>Pitch sensitivity (%) <input type="number" id="trackPitch" min="0" max="200" value="100" step="1"></label> <label>Roll sensitivity (%) <input type="number" id="trackRoll" min="0" max="200" value="100" step="1"></label> <label>Rotation limit (degrees) <input type="number" id="trackLimit" min="10" max="180" value="180" step="1"></label> <label>Dead zone (degrees) <input type="number" id="trackDead" min="0" max="10" value="0" step="1"></label> <label>Drift correction (degrees/minute) <input type="number" id="trackDrift" min="0" max="60" value="0" step="1"></label> </fieldset><label><input id="gpu" type="checkbox" checked>GPU perception</label><label><input id="rollReproject" type="checkbox">Experimental matched-frame roll correction</label><label><input id="shiftReproject" type="checkbox">Also test yaw/pitch screen shift (requires roll correction, neutral optics)</label><label><input id="perspectiveReproject" type="checkbox">Experimental perspective warp (neutral optics, no overlays)</label><label><input id="depthReproject" type="checkbox">Also correct movement with depth (needs native depth)</label><label><input id="frameInterpolation" type="checkbox">Frame interpolation (one frame more latency; off with roll correction)</label><label><input id="lensGrid" type="checkbox">Lens grid (adjust distortion until lines look straight)</label><label><input id="neckModel" type="checkbox">Move the camera with head rotation (neck model)</label><label>Yaw shift gain <input id="shiftYaw" type="number" min="-2" max="2" step="0.1" value="0"></label><label>Pitch shift gain <input id="shiftPitch" type="number" min="-2" max="2" step="0.1" value="0"></label><button id="restartPlan">Download restart plan</button></fieldset><fieldset><legend>Settings on next restart</legend><label><input type="checkbox" id="independent">Desktop-independent rendering (60 draw cycles/s cap)</label><br><label><input type="checkbox" id="ao">AO</label><label><input type="checkbox" id="ssr">Reflections</label><label><input type="checkbox" id="dof">Depth of field</label><label><input type="checkbox" id="flare">Lens flare</label></fieldset><fieldset><legend>Animal vision</legend><select id="preset"><option>human</option><option>horse-gentle</option><option>horse</option><option>horse-wide</option><option>predator</option><option>chameleon</option><option>custom</option></select><button id="loadPreset">Load preset</button><div id="eyeFields"></div><button id="applyProfile">Apply camera profile</button></fieldset><fieldset><legend>Perception engine (phone image effects)</legend><select id="perceptionPreset"><option>neutral</option><option>horse</option><option>owl</option><option>motion</option><option>spectral</option><option>contours</option></select><div id="perception"></div><button id="resetPerception">Reset temporal history</button></fieldset><fieldset><legend>Experimental headset depth (not frame synchronized)</legend><label>Depth view <select id="liveDepth"><option value="off">Off</option><option value="fullContour">Fullscreen depth contours</option><option value="fullForeground">Fullscreen foreground emphasis</option><option value="fullSilhouette">Fullscreen depth silhouettes (experimental)</option><option value="fullDistance">Center depth readout (game units)</option><option value="fullBands">Fullscreen distance bands (experimental)</option><option value="fullNormals">Fullscreen world surface normals</option><option value="fullObjects">Fullscreen actor shapes</option><option value="fullThermal">Fullscreen heat image (simulated)</option><option value="fullEcho">Fullscreen echolocation pulse</option><option value="spatialMap">Spatial map (remembers 60 s)</option><option value="fullSurface">Fullscreen relative surface slope</option><option value="fullFog">Fullscreen fog (experimental)</option><option value="fullColor">Fullscreen depth color (experimental)</option><option value="fullAcuity">Fullscreen distance acuity (experimental)</option><option value="gray">Distance grayscale</option><option value="color">Distance color</option><option value="contour">Depth contours</option><option value="fog">Distance fog</option><option value="acuity">Distance acuity</option><option value="foreground">Foreground emphasis</option><option value="surface">Relative surface slope</option><option value="boundary">Near/far boundaries</option><option value="relief">Local depth relief</option><option value="echoBands">Echo depth bands (simulated)</option><option value="layers">Depth layers</option><option value="occlusion">Occlusion boundaries</option></select></label><label>Strength <input id="liveDepthStrength" type="number" min="0" max="100" value="50"></label><label>Foreground cutoff (%) <input id="liveDepthCutoff" type="number" min="1" max="100" value="25"></label><label><input type="checkbox" id="liveDepthReverse"> Reversed Z</label><p>Requires native depth opt-in. Experimental inset and fullscreen effects; not suitable for navigation.</p></fieldset><fieldset><legend>Game-aware signals (player-relative radar, not visible-only)</legend><label>Mode <select id="worldMode"><option value="off">Off</option><option value="projectiles">Projectile motion (experimental)</option><option value="projectileDanger">Projectile danger (experimental)</option><option value="movementSound">Movement sound proxy</option><option value="scentProximity">Scent proximity proxy</option><option value="lightAim">Spotlights aimed at you</option><option value="sunDirection">Sun direction</option><option value="lightBearing">Light source bearing</option><option value="lightProximity">Light proximity (estimated)</option><option value="lightSources">Native light sources (experimental)</option><option value="thermal">Living actors</option><option value="thermalPersistence">Persistent exertion heat (simulated)</option><option value="weather">Outdoor weather</option><option value="gameTime">In-game time of day</option><option value="motion">Actor speed</option><option value="approach">Approach</option><option value="combat">Combat state</option><option value="acceleration">Acceleration</option><option value="hostility">Hostility</option><option value="threat">Approaching hostile actors (estimate)</option><option value="health">Health depletion</option><option value="stamina">Stamina depletion</option><option value="magicka">Magical energy</option><option value="attack">Attack animation</option><option value="encounter">Predicted hostile encounter</option><option value="casting">Casting animation (experimental)</option><option value="locomotion">Actor locomotion</option><option value="vertical">Vertical actor movement</option><option value="retreat">Receding actor</option><option value="attention">Facing-player proxy</option><option value="intent">Hostile action proxy</option><option value="raceSignature">Race signature (color)</option><option value="gait">Locomotion pattern</option><option value="turning">Direction changes</option><option value="behavior">Behavior signature</option><option value="exertion">Physical exertion</option><option value="readiness">Combat activity</option><option value="environment">Combined environment</option><option value="context">Adaptive threat context</option><option value="combined">Combined (blended)</option><option value="auto">Automatic context</option><option value="traps">Traps and hazards</option><option value="soundEvents">Combat sound events</option><option value="creatureKind">Creature kind</option><option value="scentTrail">Scent trails (simulated)</option><option value="heatTrail">Heat trails (simulated)</option><option value="material">Ground material</option></select></label><label>Range <input id="worldRange" type="number" min="256" max="4096" value="2048"></label><label>Strength <input id="worldStrength" type="number" min="0" max="1" step="0.1" value="0.8"></label><label>Placement <select id="worldPlacement"><option value="radar">Radar</option><option value="projected">Experimental projected markers (not occlusion tested)</option><option value="occluded">Projected markers with approximate depth filtering</option></select></label><label>Distance encoding <select id="worldDepth"><option value="none">Off</option><option value="size">Size</option><option value="color">Color</option><option value="fade">Distance fade</option><option value="rings">Distance rings</option><option value="label">Distance label (game units)</option></select></label><label><input id="worldTrails" type="checkbox">Projected velocity prediction</label><span id="worldStatus"></span></fieldset><fieldset><legend>Device profiles and calibration</legend><input id="deviceName" maxlength="64" placeholder="Profile name"><button id="deviceSave">Save named profile</button><select id="deviceList"></select><button id="deviceLoad">Load</button><button id="deviceDelete">Delete</button><button id="recoverProfile">Restore previous settings</button><button id="centerRegions">Center lens regions</button><label>Prediction ms <input id="predictionMs" type="number" min="0" max="1000" value="250"></label><label>Signal mix <input id="signalMix" type="number" min="0" max="1" step="0.1" value="1"></label><label>Living <input id="mixThermal" type="number" min="0" max="1" step="0.05" value="0.25"></label><label>Motion <input id="mixMotion" type="number" min="0" max="1" step="0.05" value="1"></label><label>Approach <input id="mixApproach" type="number" min="0" max="1" step="0.05" value="1"></label><label>Acceleration <input id="mixAccel" type="number" min="0" max="1" step="0.05" value="0"></label><label>Combat <input id="mixCombat" type="number" min="0" max="1" step="0.05" value="1"></label><label>Hostility <input id="mixHostile" type="number" min="0" max="1" step="0.05" value="1"></label><label>Health depletion <input id="mixHealth" type="number" min="0" max="1" step="0.05" value="0"></label><label>Stamina depletion <input id="mixStamina" type="number" min="0" max="1" step="0.05" value="0"></label><label>Magical energy <input id="mixMagicka" type="number" min="0" max="1" step="0.05" value="0"></label><label>Attack animation <input id="mixAttack" type="number" min="0" max="1" step="0.05" value="0"></label><label>Predicted hostile encounter <input id="mixEncounter" type="number" min="0" max="1" step="0.05" value="0"></label><label>Casting <input id="mixCasting" type="number" min="0" max="1" step="0.05" value="0"></label><label>Locomotion <input id="mixLocomotion" type="number" min="0" max="1" step="0.05" value="0"></label><label>Vertical movement <input id="mixVertical" type="number" min="0" max="1" step="0.05" value="0"></label><label>Receding <input id="mixRetreat" type="number" min="0" max="1" step="0.05" value="0"></label><p id="extraDiag"></p></fieldset><button id="exportProfile">Export settings</button><label>Import settings <input id="importProfile" type="file" accept="application/json"></label><button id="cal">Info / verify</button> <button id="save">Save calibration</button> <button id="plan">Download resolution plan</button> <button id="applyRes">Apply resolution to Skyrim</button> <button id="restartGame">Restart with resolution (supervisor)</button> <button id="quitGame">Request game quit</button> <button id="check">Check game resolution</button> <label>JPEG quality <input id="quality" type="number" min="40" max="95" value="80"></label> <label>Black desktop <input id="black" type="checkbox" checked></label> <label><input id="rtcMode" type="checkbox" checked> WebRTC H.264</label><button id="go">Stream</button><video id="remote" muted playsinline style="display:none"></video><p id="status"></p><canvas id="view"></canvas><script>
//)HTML",R"HTML(
const t=new URLSearchParams(location.search).get('token'), names=['width','height','leftX','leftY','rightX','rightY'];const defaults=[850,850,0,0,850,0];for(let i=0;i<names.length;i++){let l=document.createElement('label');l.textContent=names[i]+' ';let x=document.createElement('input');x.type='number';x.id=names[i];x.value=defaults[i];l.append(x);fields.append(l,document.createElement('br'));}let active=false,pc=null,heartbeat=null;const values=()=>names.map(n=>Number(document.getElementById(n).value));try{let saved=JSON.parse(localStorage.getItem('phonevr-native'));if(Array.isArray(saved)&&saved.length===names.length)names.forEach((n,i)=>document.getElementById(n).value=saved[i]);}catch{};save.onclick=()=>{localStorage.setItem('phonevr-native',JSON.stringify(values()));document.getElementById('status').textContent='Saved on this phone';};cal.onclick=()=>{let a=values();view.style.display='block';view.width=Math.round(innerWidth*devicePixelRatio);view.height=Math.round(innerHeight*devicePixelRatio);let c=view.getContext('2d');c.fillStyle='black';c.fillRect(0,0,view.width,view.height);for(let i of [2,4]){let x=a[i],y=a[i+1];let e=(i-2)/2,w=Number(el(regionIds[e*2]).value),h=Number(el(regionIds[e*2+1]).value);c.save();c.beginPath();c.rect(x,y,w,h);c.clip();c.strokeStyle='#777';c.lineWidth=1;for(let j=0;j<w;j+=10){c.beginPath();c.moveTo(x+j,y);c.lineTo(x+j,y+h);c.stroke();}for(let j=0;j<h;j+=10){c.beginPath();c.moveTo(x,y+j);c.lineTo(x+w,y+j);c.stroke();}c.strokeStyle='white';c.strokeRect(x+.5,y+.5,w-1,h-1);c.fillStyle='white';c.font='20px monospace';c.fillText(x+','+y,x+8,y+24);c.restore();}};const api=(p)=>fetch(p+(p.includes('?')?'&':'?')+'token='+encodeURIComponent(t),{cache:'no-store',signal:AbortSignal.timeout(4000)});plan.onclick=()=>{let a=values();if(!a.slice(0,2).every(n=>Number.isInteger(n)&&n>=64&&n<=2048))return;let u=URL.createObjectURL(new Blob([JSON.stringify({schema:2,renderWidth:a[0],renderHeight:a[1]},null,2)],{type:'application/json'}));let link=document.createElement('a');link.href=u;link.download='phonevr-resolution.json';link.click();setTimeout(()=>URL.revokeObjectURL(u),1000);};applyRes.onclick=async()=>{let a=values();if(!a.slice(0,2).every(n=>Number.isInteger(n)&&n>=64&&n<=2048&&n%2===0)){statusText("Use even dimensions 64–2048");return;}if(!confirm("Update SkyrimPrefs.ini to "+a[0]+" × "+a[1]+"? Save and restart Skyrim manually afterwards."))return;try{localStorage.setItem("phonevr-native",JSON.stringify(a));let r=await fetch("/apply-resolution?w="+a[0]+"&h="+a[1]+"&independent="+(document.getElementById("independent").checked?1:0)+"&effects="+effectMask()+"&token="+encodeURIComponent(t),{method:"POST",cache:"no-store"});statusText(await r.text());}catch(e){statusText(String(e));}};const statusText=m=>document.getElementById("status").textContent=m;check.onclick=async()=>{try{let r=await api('/status');let j=await r.json();document.getElementById('status').textContent='Game: '+j.actualWidth+' × '+j.actualHeight+'; requested: '+values().slice(0,2).join(' × ');}catch{document.getElementById('status').textContent='Status unavailable';}};go.onclick=async()=>{let a=names.map(n=>Number(document.getElementById(n).value));if(!a.every(Number.isInteger)||a.some(n=>n<0)||a[0]<64||a[1]<64)return;let st=await api("/status");let dims=await st.json();if(dims.actualWidth!==a[0]||dims.actualHeight!==a[1]){statusText("Game is "+dims.actualWidth+" × "+dims.actualHeight+". Apply resolution and restart first.");return;}let r=await api('/start?w='+a[0]+'&h='+a[1]+'&quality='+document.getElementById('quality').value+'&black='+(document.getElementById('black').checked?1:0)+'&bitrate='+document.getElementById('bitrate').value+'&fps='+document.getElementById('fps').value);if(!r.ok){document.getElementById('status').textContent=await r.text();return;}resetPerception();active=true;view.style.display='block';try{if(role!=='headset')await view.requestFullscreen()}catch{};if(document.getElementById('rtcMode').checked){try{pc=new RTCPeerConnection({iceServers:[]});const video=document.getElementById('remote');const frameCache=new Map(),peer=pc;let metadataChannel=null,lastMetadataAt=-Infinity,unmatchedFrame=null;latencySamples=[];depthHistory[0].length=depthHistory[1].length=0;peer.ondatachannel=e=>{if(pc!==peer||e.channel.label!=='phonevr-meta'){e.channel.close();return;}metadataChannel=e.channel;metadataChannel.onmessage=m=>{if(!active||pc!==peer||typeof m.data!=='string'||m.data.length>4096)return;try{const f=JSON.parse(m.data);if(validFrameMatch(f,f.rtpTimestamp)){lastMetadataAt=performance.now();mergeFrameHistory(frameCache,[f],lastMetadataAt);if(unmatchedFrame&&unmatchedFrame.stamp===f.rtpTimestamp&&lastMetadataAt-unmatchedFrame.at<150){window.phonevrFrameMatch={...f,mediaTime:unmatchedFrame.mediaTime,observedAt:unmatchedFrame.at};window.phonevrMatchStatus='Exact RTP match (late metadata)';recordLatency(streamLatency(clockSync,f,unmatchedFrame.display));unmatchedFrame=null;} }}catch{}};};pc.ontrack=e=>{if(pc!==peer||!active)return;video.srcObject=new MediaStream([e.track]);video.play().catch(()=>{});};let offer=await api('/rtc-offer');if(!offer.ok)throw Error(await offer.text());await pc.setRemoteDescription({type:'offer',sdp:await offer.text()});await pc.setLocalDescription(await pc.createAnswer());await new Promise((resolve,reject)=>{if(pc.iceGatheringState==='complete')return resolve();let timer=setTimeout(()=>reject(Error('ICE timeout')),5000);pc.addEventListener('icegatheringstatechange',()=>{if(pc&&pc.iceGatheringState==='complete'){clearTimeout(timer);resolve();}});});let hex=Array.from(new TextEncoder().encode(pc.localDescription.sdp),b=>b.toString(16).padStart(2,'0')).join('');let answer=await api('/rtc-answer?sdp='+hex);if(!answer.ok)throw Error(await answer.text());heartbeat=setInterval(()=>api('/rtc-keepalive').then(r=>{if(r.status===409&&pc===peer)peer.close();}).catch(()=>{}),1000);let owner=pc,lastTime=-1;presentationStats=null;let presentationBase=null,presentationGaps=0,presentationWindow=null;let disconnectedAt=0,lastPresentedAt=performance.now();const monitorPeer=()=>{if(!active||pc!==owner)return;let now=performance.now(),state=owner.connectionState;disconnectedAt=state==='disconnected'?(disconnectedAt||now):0;if(peerNeedsRecovery(state,disconnectedAt,now)||(!document.hidden&&now-lastPresentedAt>8000)){active=false;clearInterval(heartbeat);pc=null;owner.close();video.srcObject=null;view.style.display='none';statusText('Video connection lost; waiting for recovery');return;}setTimeout(monitorPeer,500);};monitorPeer();let metaBusy=false,lastLookup=0,frameSerial=0;let historyBusy=false;const pollHistory=async()=>{if(!active||pc!==owner)return;if(!historyBusy&&metadataFallback(metadataChannel?.readyState,lastMetadataAt,performance.now())){historyBusy=true;try{const r=await fetch('/frame-history?token='+encodeURIComponent(t),{cache:'no-store',signal:AbortSignal.timeout(500)});if(r.ok&&active&&pc===owner)mergeFrameHistory(frameCache,await r.json(),performance.now());}catch{}finally{historyBusy=false;}}if(active&&pc===owner)setTimeout(pollHistory,100);};pollHistory();timingSample=null;window.phonevrFrameMatch=null;window.phonevrMatchStatus='Waiting for browser RTP timestamp';if(typeof video.requestVideoFrameCallback==='function'){const observe=(now,m)=>{if(!active||pc!==owner)return;video.requestVideoFrameCallback(observe);lastPresentedAt=now;recoveryAttempts=0;const serial=++frameSerial;timingSample=frameTiming(now,m,cachedFrame(frameCache,m.rtpTimestamp,now));if(Number.isSafeInteger(m.presentedFrames)){presentedTotal=m.presentedFrames;let sample=presentationSample(presentationBase,now,m.presentedFrames);if(sample){presentationGaps+=sample.gaps;presentationBase=sample;if(!presentationWindow||now-presentationWindow.now>3000||m.presentedFrames<presentationWindow.count)presentationWindow=sample;else if(now-presentationWindow.now>=1000){let rate=presentationSample(presentationWindow,now,m.presentedFrames);presentationStats={fps:rate.fps,gaps:presentationGaps,at:now};presentationWindow=sample;}}}if(!Number.isInteger(m.rtpTimestamp)||m.rtpTimestamp<0||m.rtpTimestamp>4294967295){window.phonevrMatchStatus='Browser RTP timestamp unavailable';return;}if(metaBusy||now-lastLookup<4)return;lastLookup=now;metaBusy=true;const stamp=m.rtpTimestamp;Promise.resolve(cachedFrame(frameCache,stamp,performance.now())).then(f=>{if(!active||pc!==owner)return;window.phonevrFrameMatch=validFrameMatch(f,stamp)?{...f,mediaTime:m.mediaTime,observedAt:now}:null;unmatchedFrame=window.phonevrFrameMatch?null:{stamp,mediaTime:m.mediaTime,at:now,display:m.expectedDisplayTime};if(window.phonevrFrameMatch){recordLatency(streamLatency(clockSync,f,m.expectedDisplayTime));recordStages(stageTimes(clockSync,f,m));}window.phonevrMatchStatus=window.phonevrFrameMatch?'Exact sampled RTP match':'No exact sampled RTP match';if(!el('perspectiveReproject').checked&&window.phonevrFrameMatch&&el('rollReproject').checked&&serial===frameSerial&&trackingOn&&filteredPose&&performance.now()-lastSensor<150&&performance.now()-now<80&&lastTime===m.mediaTime&&video.currentTime===lastTime){if(correctMatchedRoll(view,[...a.slice(0,2),...values().slice(2)],f.poses,filteredPose))window.phonevrMatchStatus='Experimental matched-frame screen correction';}}).catch(()=>{if(pc===owner){window.phonevrFrameMatch=null;window.phonevrMatchStatus='Metadata request failed';}}).finally(()=>{metaBusy=false;});};video.requestVideoFrameCallback(observe);}else window.phonevrMatchStatus='Video frame callback unavailable';let warpBase=null,warpLayout=null,warpDirty=false;let draw=()=>{if(!active||pc!==owner)return;if(video.readyState>=2){let resized=resizePresentation(view,Math.round(innerWidth*devicePixelRatio),Math.round(innerHeight*devicePixelRatio));const fresh=resized||video.currentTime!==lastTime;if(fresh||interpolationPending()){if(fresh){lastTime=video.currentTime;lastPresentedAt=performance.now();recoveryAttempts=0;}let c=view.getContext('2d');c.clearRect(0,0,view.width,view.height);let layout=[...a.slice(0,2),...values().slice(2)];paint(c,lensGrid(layout)||interpolatedSource(video,layout),layout);if(fullDepthMode(el("liveDepth").value))drawLiveDepth(c,layout);drawFlow(c,video,layout);drawWorld(c,layout);if(!fullDepthMode(el("liveDepth").value))drawLiveDepth(c,layout);warpDirty=false;warpLayout=null;if(el('rollReproject').checked&&el('perspectiveReproject').checked){warpBase=warpBase||document.createElement('canvas');if(warpBase.width!==view.width||warpBase.height!==view.height){warpBase.width=view.width;warpBase.height=view.height;}warpBase.getContext('2d').drawImage(view,0,0);warpLayout=layout;}}if(warpLayout&&warpBase){let now=performance.now(),match=window.phonevrFrameMatch;let eligible=el('rollReproject').checked&&el('perspectiveReproject').checked&&!document.hidden&&trackingOn&&filteredPose&&timewarpEligible(match,lastTime,now,lastSensor)&&video.currentTime===lastTime;if(eligible||warpDirty){let c=view.getContext('2d');c.drawImage(warpBase,0,0);warpDirty=!!(eligible&&perspectiveCorrect(view,warpLayout,match.poses,filteredPose,match.cameras));}}}requestAnimationFrame(draw);};draw();return;}catch(e){active=false;view.style.display='none';if(pc)pc.close();pc=null;api('/stop');document.getElementById('status').textContent=String(e);return;}}jpegStats=null;let jpegLastNew=performance.now(),jpegLastPair=null;while(active){try{let r=await api('/frame');if(!r.ok){document.getElementById('status').textContent=await r.text();if(!view.dataset.ready)view.style.display='none';}else{view.style.display='block';view.dataset.ready='1';}if(r.ok){let im=await createImageBitmap(await r.blob());if(!active){im.close();break;}resizePresentation(view,Math.round(innerWidth*devicePixelRatio),Math.round(innerHeight*devicePixelRatio));let c=view.getContext('2d');c.clearRect(0,0,view.width,view.height);paint(c,im,[...a.slice(0,2),...values().slice(2)]);if(fullDepthMode(el("liveDepth").value))drawLiveDepth(c,[...a.slice(0,2),...values().slice(2)]);drawFlow(c,im,[...a.slice(0,2),...values().slice(2)]);drawWorld(c,[...a.slice(0,2),...values().slice(2)]);if(!fullDepthMode(el("liveDepth").value))drawLiveDepth(c,[...a.slice(0,2),...values().slice(2)]);const pairId=r.headers.get("X-PhoneVR-Pair");if(pairId&&pairId!==jpegLastPair){jpegLastPair=pairId;jpegLastNew=performance.now();recoveryAttempts=0;}jpegStats=jpegSample(jpegStats,pairId,performance.now());im.close();}}catch{}if(!document.hidden&&performance.now()-jpegLastNew>8000){active=false;view.style.display="none";statusText("JPEG stalled; waiting for recovery");break;}await new Promise(r=>setTimeout(r,10));}};view.onclick=()=>{let wasActive=active;wanted=false;active=false;clearInterval(heartbeat);if(pc)pc.close();pc=null;view.style.display='none';if(wasActive)api('/stop');if(document.fullscreenElement)document.exitFullscreen();};
//)HTML",R"HTML(
const el=id=>document.getElementById(id);const effectMask=()=>['ao','ssr','dof','flare'].reduce((m,id,i)=>m+(el(id).checked?1<<i:0),0);
el('restartGame').onclick=async()=>{if(!confirm('Save your game first. Restart using the configured Mac supervisor?'))return;let a=values();try{wanted=el('reconnect').checked;let r=await fetch('/restart?token='+encodeURIComponent(t)+'&w='+a[0]+'&h='+a[1],{method:'POST'});statusText(await r.text());}catch(e){statusText('Restart request interrupted; check supervisor');}};
el('quitGame').onclick=async()=>{if(!confirm('Have you saved your game? Request Skyrim to close now?'))return;try{wanted=el('reconnect').checked;let r=await fetch('/quit?token='+encodeURIComponent(t),{method:'POST'});statusText(await r.text());}catch(e){statusText('Close request interrupted; check Skyrim');}};
const regionIds=['lw','lh','rw','rh'];const even=n=>Math.ceil(n/2)*2;
function deriveResolution(v){if(v.length!==4||!v.every(n=>Number.isInteger(n)&&n>=64&&n<=2048))throw Error('Lens dimensions must be integers 64–2048');return [even(Math.max(v[0],v[2])),even(Math.max(v[1],v[3]))];}
el('fit').onclick=()=>{let w=Math.min(2048,Math.floor(innerWidth*devicePixelRatio/4)*2),h=Math.min(2048,Math.floor(innerHeight*devicePixelRatio/2)*2);if(w<64||h<64)return;for(const id of ['lw','rw','width'])el(id).value=w;for(const id of ['lh','rh','height'])el(id).value=h;el('leftX').value=el('leftY').value=el('rightY').value=0;el('rightX').value=Math.floor(innerWidth*devicePixelRatio/2);document.dispatchEvent(new Event('change'));statusText('Screen estimate only; verify inside headset');};
el('derive').onclick=()=>{try{let [w,h]=deriveResolution(regionIds.map(id=>Number(el(id).value)));el('width').value=w;el('height').value=h;statusText('Common render size '+w+' × '+h);}catch(e){statusText(e.message);}};
el('optics').onchange=()=>el('distortion').value=el('optics').value;
function lensPoint(x,y,w,h,k){let u=2*x/w-1,v=2*y/h-1,r=Math.hypot(u,v);if(!k||!r)return [x,y];let lo=0,hi=Math.min(Math.SQRT2,k<0?Math.sqrt(-1/(3*k)):Math.SQRT2);if(r>hi*(1+k*hi*hi))return null;for(let i=0;i<24;i++){let m=(lo+hi)/2;if(m*(1+k*m*m)<r)lo=m;else hi=m;}let f=(lo+hi)/2/r;return [(u*f+1)*w/2,(v*f+1)*h/2];}
function opticalCoefficient(shared,left,right,independent,e){let k=Number(independent?(e===0?left:right):shared);return Number.isFinite(k)?Math.max(-.3,Math.min(.5,k)):0;}
function lensK(e){return opticalCoefficient(el('distortion').value,el('leftDistortion').value,el('rightDistortion').value,el('independentOptics').checked,e);}
// Browser presentation counters, independent of native capture rate.
function presentationSample(prev,now,count){if(!Number.isFinite(now)||!Number.isSafeInteger(count)||count<0)return null;if(!prev||now<=prev.now||count<prev.count||now-prev.now>3000)return {now,count,fps:0,gaps:0};let dt=now-prev.now,delta=count-prev.count;return {now,count,fps:1000*delta/dt,gaps:Math.max(0,delta-1)};}
let presentationStats=null,jpegStats=null;
function jpegSample(prev,key,now){if(!/^\d+:\d+$/.test(key||'')||!Number.isFinite(now))return null;let generation=key.split(':')[0];if(!prev||prev.generation!==generation||now<prev.at||now-prev.at>3000)return {generation,key,at:now,base:now,count:0,repeats:0,fps:0,gaps:0};let same=key===prev.key,count=prev.count+Number(!same),repeats=prev.repeats+Number(same),dt=now-prev.base;return {generation,key,at:now,base:dt>=1000?now:prev.base,count:dt>=1000?0:count,repeats:dt>=1000?0:repeats,fps:dt>=1000?1000*count/dt:prev.fps,gaps:dt>=1000?repeats:prev.gaps};}
let battery=null;
function batteryCode(b){return b&&Number.isFinite(b.level)&&b.level>=0&&b.level<=1?Math.round(b.level*100)+1+(b.charging===true?101:0):0;}
if(typeof navigator.getBattery==='function')Promise.resolve().then(()=>navigator.getBattery()).then(b=>{battery=b;}).catch(()=>{});
function batteryLabel(code){return Number.isInteger(code)&&code>=1&&code<=202?((code-1)%101)+'%'+(code>101?' charging':''):'unavailable';}
// Browser clock-domain estimates only; not photon latency.
let timingSample=null;
function frameTiming(now,m,f){
 const out={};const delta=(key,a,b)=>{if(Number.isFinite(a)&&Number.isFinite(b)&&a>=b&&a-b<=10000)out[key]=a-b;};
 delta('captureToExpected',m.expectedDisplayTime,m.captureTime);
 delta('receiveToExpected',m.expectedDisplayTime,m.receiveTime);
 if(Number.isFinite(m.processingDuration)&&m.processingDuration>=0&&m.processingDuration<=10)out.decode=m.processingDuration*1000;
 if(validFrameMatch(f,m.rtpTimestamp)){let [a,b]=f.poses;let dot=a.reduce((sum,v,i)=>sum+v*b[i],0)/(Math.hypot(...a)*Math.hypot(...b));out.stereoDegrees=2*Math.acos(Math.min(1,Math.abs(dot)))*180/Math.PI;}
 return {at:now,...out};
}
function timingLabel(sample,now){if(!sample||now<sample.at||now-sample.at>3000)return '';return [['captureToExpected','estimated capture-to-display',' ms'],['receiveToExpected','receive-to-expected-display',' ms'],['decode','frame decode',' ms'],['stereoDegrees','matched stereo pose delta','°']].filter(([k])=>Number.isFinite(sample[k])).map(([k,label,unit])=>label+' '+sample[k].toFixed(2)+unit).join(' | ');}
function currentPresentation(){let p=pc?presentationStats:jpegStats;return active&&p&&performance.now()-p.at<3000?p:null;}

function resizePresentation(canvas,w,h){if(canvas.width===w&&canvas.height===h)return false;canvas.width=w;canvas.height=h;return true;}
function opticalParams(e){let side=e?'R':'L';return ['Gain','Red','Green','Blue','CA','Margin'].map((k,i)=>{let f=el('opt'+side+k),v=Number(f.value);if(k==='Margin'&&(el('flowMode').value!=='off'||(el('worldMode').value!=='off'&&!conditionMode(el('worldMode').value)&&el('worldPlacement').value==='projected')))return 0;return Number.isFinite(v)?Math.max(Number(f.min),Math.min(Number(f.max),v)):(i<4?1:0);});}
function opticalNeutral(p){return p.every((v,i)=>v===(i<4?1:0));}
let opticalGPU=null,opticalFailed=false;
function opticalImage(img,a){let configs=[opticalParams(0),opticalParams(1)];if(configs.every(opticalNeutral)||opticalFailed)return img;try{if(!opticalGPU)opticalGPU=createOpticalGPU();return opticalGPU(img,a,configs);}catch(e){opticalFailed=true;statusText('Optical GPU unavailable; neutral fallback');return img;}}
function createOpticalGPU(){let canvas=document.createElement('canvas'),gl=canvas.getContext('webgl2',{alpha:false,preserveDrawingBuffer:true});if(!gl)throw Error('WebGL2 required');let program=gl.createProgram();for(let [type,src] of [[gl.VERTEX_SHADER,`#version 300 es
out vec2 uv;void main(){vec2 p=vec2(float((gl_VertexID<<1)&2),float(gl_VertexID&2));uv=p;gl_Position=vec4(p*2.-1.,0.,1.);}`],[gl.FRAGMENT_SHADER,`#version 300 es
precision highp float;in vec2 uv;out vec4 color;uniform sampler2D image;uniform vec4 gains;uniform float eye,ca,margin;uniform vec2 size;
vec3 sampleEye(vec2 p){if(any(lessThan(p,vec2(0)))||any(greaterThan(p,vec2(1))))return vec3(0);p=clamp(p,.5/size,1.-.5/size);return texture(image,vec2((p.x+eye)*.5,p.y)).rgb;}
void main(){vec2 d=(uv-.5)/(1.-margin);vec2 p=d+.5;vec3 c=vec3(sampleEye(p+d*ca).r,sampleEye(p).g,sampleEye(p-d*ca).b);color=vec4(clamp(c*gains.xyz*gains.w,0.,1.),1.);}`]]){let sh=gl.createShader(type);gl.shaderSource(sh,src);gl.compileShader(sh);if(!gl.getShaderParameter(sh,gl.COMPILE_STATUS))throw Error(gl.getShaderInfoLog(sh));gl.attachShader(program,sh);gl.deleteShader(sh);}gl.linkProgram(program);if(!gl.getProgramParameter(program,gl.LINK_STATUS))throw Error(gl.getProgramInfoLog(program));gl.useProgram(program);gl.bindVertexArray(gl.createVertexArray());let tex=gl.createTexture();gl.bindTexture(gl.TEXTURE_2D,tex);for(let k of [gl.TEXTURE_MIN_FILTER,gl.TEXTURE_MAG_FILTER])gl.texParameteri(gl.TEXTURE_2D,k,gl.LINEAR);for(let k of [gl.TEXTURE_WRAP_S,gl.TEXTURE_WRAP_T])gl.texParameteri(gl.TEXTURE_2D,k,gl.CLAMP_TO_EDGE);gl.pixelStorei(gl.UNPACK_FLIP_Y_WEBGL,true);let loc=k=>gl.getUniformLocation(program,k);return (img,a,configs)=>{if(gl.isContextLost())throw Error('context lost');if(canvas.width!==a[0]*2||canvas.height!==a[1]){canvas.width=a[0]*2;canvas.height=a[1];}gl.texImage2D(gl.TEXTURE_2D,0,gl.RGBA,gl.RGBA,gl.UNSIGNED_BYTE,img);gl.uniform2f(loc('size'),a[0],a[1]);for(let e=0;e<2;e++){let [gain,r,g,b,ca,margin]=configs[e];gl.viewport(e*a[0],0,a[0],a[1]);gl.uniform4f(loc('gains'),r,g,b,gain);gl.uniform1f(loc('eye'),e);gl.uniform1f(loc('ca'),ca);gl.uniform1f(loc('margin'),margin);gl.drawArrays(gl.TRIANGLES,0,3);}return canvas;};}
// GPU radial warp of the cropped lens region; retain tiled fallback.
let radialGPU=null,radialFailed=false;
function createRadialGPU(){
 const canvas=document.createElement('canvas'),gl=canvas.getContext('webgl2',{alpha:false,preserveDrawingBuffer:true});if(!gl)throw Error('WebGL2 unavailable');
 const program=gl.createProgram();for(const [type,source] of [[gl.VERTEX_SHADER,`#version 300 es
 out vec2 uv;void main(){vec2 p=vec2(float((gl_VertexID<<1)&2),float(gl_VertexID&2));uv=p;gl_Position=vec4(p*2.-1.,0.,1.);}`],[gl.FRAGMENT_SHADER,`#version 300 es
 precision highp float;in vec2 uv;out vec4 color;uniform sampler2D image;uniform vec2 origin,extent,sourceSize;uniform float k;
 void main(){vec2 d=uv*2.-1.;vec2 p=(d*(1.+k*dot(d,d))+1.)*.5;if(any(lessThan(p,vec2(0)))||any(greaterThan(p,vec2(1)))){color=vec4(0,0,0,1);return;}vec2 q=origin+clamp(p*extent,vec2(.5),extent-.5);color=texture(image,q/sourceSize);}`]]){const sh=gl.createShader(type);gl.shaderSource(sh,source);gl.compileShader(sh);if(!gl.getShaderParameter(sh,gl.COMPILE_STATUS))throw Error(gl.getShaderInfoLog(sh));gl.attachShader(program,sh);gl.deleteShader(sh);}
//)HTML",R"HTML(
 gl.linkProgram(program);if(!gl.getProgramParameter(program,gl.LINK_STATUS))throw Error(gl.getProgramInfoLog(program));gl.useProgram(program);gl.bindVertexArray(gl.createVertexArray());const tex=gl.createTexture();gl.bindTexture(gl.TEXTURE_2D,tex);gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_MIN_FILTER,gl.LINEAR);gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_MAG_FILTER,gl.LINEAR);gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_WRAP_S,gl.CLAMP_TO_EDGE);gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_WRAP_T,gl.CLAMP_TO_EDGE);gl.pixelStorei(gl.UNPACK_FLIP_Y_WEBGL,true);const loc=n=>gl.getUniformLocation(program,n);
 return (img,a,e,w,h,k)=>{if(gl.isContextLost())throw Error('context lost');if(canvas.width!==Math.ceil(w)||canvas.height!==Math.ceil(h)){canvas.width=Math.ceil(w);canvas.height=Math.ceil(h);}gl.viewport(0,0,canvas.width,canvas.height);gl.texImage2D(gl.TEXTURE_2D,0,gl.RGBA,gl.RGBA,gl.UNSIGNED_BYTE,img);gl.uniform2f(loc('sourceSize'),a[0]*2,a[1]);gl.uniform2f(loc('origin'),e*a[0]+(a[0]-w)/2,(a[1]-h)/2);gl.uniform2f(loc('extent'),w,h);gl.uniform1f(loc('k'),k);gl.drawArrays(gl.TRIANGLES,0,3);if(gl.getError()!==gl.NO_ERROR)throw Error('radial warp failed');return canvas;};
}
function paint(c,img,a){img=opticalImage(perceive(img,a),a);for(let e=0;e<2;e++){let k=lensK(e);let w=Math.min(a[0],Math.max(1,Number(el(regionIds[e*2]).value)||a[0])),h=Math.min(a[1],Math.max(1,Number(el(regionIds[e*2+1]).value)||a[1]));let x=a[2+e*2],y=a[3+e*2],S=overscanScale(),cw=w/S,ch=h/S,sx=e*a[0]+(a[0]-cw)/2,sy=(a[1]-ch)/2;if(!k){c.drawImage(img,sx,sy,cw,ch,x,y,w,h);continue;}if(el('gpu').checked&&!radialFailed){try{if(!radialGPU)radialGPU=createRadialGPU();c.drawImage(radialGPU(img,a,e,cw,ch,k),x,y,w,h);continue;}catch(err){radialFailed=true;radialGPU=null;}}let n=32;for(let j=0;j<n;j++)for(let i=0;i<n;i++){let u=(i+.5)/n*2-1,v=(j+.5)/n*2-1,f=1+k*(u*u+v*v),px=(u*f+1)/2,py=(v*f+1)/2;if(px<0||px>1||py<0||py>1)continue;let sw=cw/n,sh=ch/n,tx=Math.max(0,Math.min(cw-sw,px*cw-sw/2)),ty=Math.max(0,Math.min(ch-sh,py*ch-sh/2));if(sw>0&&sh>0)c.drawImage(img,sx+tx,sy+ty,sw,sh,x+i*w/n,y+j*h/n,Math.ceil(w/n),Math.ceil(h/n));}}}
const eyeKeys=['yaw','pitch','roll','fov','x','y','z'];const ranges=[[-180,180],[-89,89],[-180,180],[0,165],[-100,100],[-100,100],[-100,100]];const cameraIds=['separation','convergence'];function field(id,min,max,value){let l=document.createElement('label');l.textContent=id+' ';let x=document.createElement('input');x.id=id;x.type='number';x.min=min;x.max=max;x.step='any';x.value=value;l.append(x);el('eyeFields').append(l,document.createElement('br'));}field('separation',0,100,3.5);field('convergence',-.25,.25,.005);field('overscan',0,.3,0);for(let side of ['left','right'])eyeKeys.forEach((key,i)=>{let id=side+key;cameraIds.push(id);field(id,...ranges[i],0);});
el('loadPreset').onclick=()=>{let p=el('preset').value, pair=({'horse-gentle':[20,110],horse:[55,150],'horse-wide':[70,160],predator:[10,100],chameleon:[90,125]})[p]||[0,0];cameraIds.forEach(id=>el(id).value=0);el('separation').value=3.5;el('convergence').value=pair[0]?0:.005;el('leftyaw').value=-pair[0];el('rightyaw').value=pair[0];el('leftfov').value=el('rightfov').value=pair[1];};
el('applyProfile').onclick=async()=>{try{let ini='[General]\nPreset='+el('preset').value+'\nSeparation='+el('separation').value+'\nConvergence='+el('convergence').value+'\nOverscan='+el('overscan').value+'\n';for(let side of ['left','right']){ini+='['+side+'Eye]\n';for(let key of eyeKeys)ini+=key+'='+el(side+key).value+'\n';}let hex=Array.from(new TextEncoder().encode(ini),b=>b.toString(16).padStart(2,'0')).join('');let r=await fetch('/profile?ini='+hex+'&token='+encodeURIComponent(t),{method:'POST'});statusText(await r.text());}catch(e){statusText(e.message);}};
const perceptionKeys=['gain','contrast','adapt','motion','threshold','static','trail','peripheral','acuity','color','local','glare','lightTrail','peripheralAcuity','hz','delay'];
const perceptionDefaults=[1,1,0,0,0.06,1,0,0,1,'normal',0,0,0,0,0,0];
const perceptionIds=[];const perceptionState=[{},{}];let perceptionComposite=null;
for(const side of ['L','R']){const group=document.createElement('fieldset');group.innerHTML='<legend>'+side+' eye perception</legend>';el('perception').append(group);perceptionKeys.forEach((key,i)=>{const label=document.createElement('label');label.textContent=key+' ';const x=document.createElement(key==='color'?'select':'input');x.id='p'+side+key;perceptionIds.push(x.id);if(key==='color'){for(const mode of ['normal','mono','dichromatic','falsecolor','edges','red','green','blue'])x.add(new Option(mode,mode));}else{x.type='number';x.min=0;x.max=[4,3,1,1,1,1,0.95,1,1,0,1,1,1,1,60,500][i];x.step=i>=14?1:.01;}x.value=perceptionDefaults[i];label.append(x);group.append(label,document.createElement('br'));});}
const perceptionPresets={neutral:perceptionDefaults,horse:[1.2,1.1,.3,.65,.05,.8,.15,.8,.75,'dichromatic'],owl:[2,1.3,.7,.5,.04,.8,.1,.2,1,'mono'],motion:[1,1,0,1,.04,.08,.6,.3,.8,'normal'],spectral:[1.1,1.3,.2,0,.06,1,0,0,1,'falsecolor'],contours:[1,1,0,0,.06,1,0,0,1,'edges']};
el('perceptionPreset').onchange=()=>{const p=perceptionPresets[el('perceptionPreset').value];for(const side of ['L','R'])perceptionKeys.forEach((k,i)=>el('p'+side+k).value=p[i]??perceptionDefaults[i]);resetPerception();document.dispatchEvent(new Event('change'));};
function resetPerception(){flowState[0]={};flowState[1]={};if(gpuEngine)gpuEngine.reset();for(let i=0;i<2;i++)perceptionState[i]={};}
function clamp01(v){return Math.max(0,Math.min(1,v));}
function localLuminance(data,w,h){const tile=32,cols=Math.ceil(w/tile),rows=Math.ceil(h/tile),sum=new Float32Array(cols*rows),count=new Uint32Array(cols*rows);for(let y=0;y<h;y++)for(let x=0;x<w;x++){let i=(y*w+x)*4,k=Math.floor(y/tile)*cols+Math.floor(x/tile);sum[k]+=(.2126*data[i]+.7152*data[i+1]+.0722*data[i+2])/255;count[k]++;}for(let i=0;i<sum.length;i++)sum[i]/=count[i];return (x,y)=>{let u=Math.max(0,Math.min(cols-1,x/tile-.5)),v=Math.max(0,Math.min(rows-1,y/tile-.5)),a=Math.floor(u),b=Math.floor(v),c=Math.min(a+1,cols-1),d=Math.min(b+1,rows-1),f=u-a,g=v-b;return (sum[b*cols+a]*(1-f)+sum[b*cols+c]*f)*(1-g)+(sum[d*cols+a]*(1-f)+sum[d*cols+c]*f)*g;};}
function transformPixels(data,previous,history,w,h,p,exposure){const out=new Uint8ClampedArray(data.length),next=new Float32Array(w*h),local=(p.local||p.glare)?localLuminance(data,w,h):null;for(let y=0;y<h;y++)for(let x=0;x<w;x++){let i=y*w+x,j=i*4,r=data[j]/255,g=data[j+1]/255,b=data[j+2]/255,l=.2126*r+.7152*g+.0722*b;next[i]=l;let delta=previous?Math.abs(l-previous[i]):0;let m=clamp01((delta-p.threshold)*5);let radial=Math.min(1,Math.hypot((x+.5)/w-.5,(y+.5)/h-.5)*1.414);m=clamp01(m*(1+p.peripheral*radial*2));let old=history?history[i]:0;let signal=Math.max(m,old*Math.max(p.trail,(p.lightTrail||0)*.9));if(p.peripheralAcuity){let step=1+Math.floor(radial*p.peripheralAcuity*12),q=(Math.floor(y/step)*step*w+Math.floor(x/step)*step)*4;r=data[q]/255;g=data[q+1]/255;b=data[q+2]/255;}if(p.color==='red'){g=b=0;}else if(p.color==='green'){r=b=0;}else if(p.color==='blue'){r=g=0;}else if(p.color==='mono')r=g=b=l;else if(p.color==='dichromatic'){r=g=(r+g)/2;}else if(p.color==='falsecolor'){r=clamp01(2*l);g=clamp01(1-Math.abs(2*l-1));b=clamp01(2*(1-l));}else if(p.color==='edges'){let q=x?i-1:i, z=y?i-w:i;let lum=k=> (.2126*data[k*4]+.7152*data[k*4+1]+.0722*data[k*4+2])/255;r=g=b=clamp01((Math.abs(l-lum(q))+Math.abs(l-lum(z)))*4);}let ambient=local?local(x,y):.35,localGain=1+(p.local||0)*(Math.max(.5,Math.min(3,.35/Math.max(.03,ambient)))-1),glare=1-(p.glare||0)*clamp01((ambient-.55)*2);let visibility=1-p.motion*(1-p.static)*(1-signal);for(let c=0;c<3;c++){let v=c===0?r:c===1?g:b;v=clamp01((v*exposure*p.gain*localGain-.5)*p.contrast+.5);out[j+c]=255*clamp01(v*visibility*glare+p.motion*signal*.35+(p.lightTrail||0)*signal*Math.max(l,previous?previous[i]:0)*.5);}out[j+3]=255;if(history)history[i]=signal;}return {out,next};}
function metadataFallback(state,last,now){return state!=='open'||!Number.isFinite(last)||now-last>350;}
function mergeFrameHistory(cache,records,now){if(!Array.isArray(records)||records.length>16)return;for(const f of records){if(!f||!validFrameMatch(f,f.rtpTimestamp))continue;const generation=cache.generation;if(generation!==undefined&&f.generation<generation)continue;if(generation!==f.generation){cache.clear();cache.generation=f.generation;}const old=cache.get(f.rtpTimestamp);if(!old||old.frame.generation!==f.generation||old.frame.sequence<f.sequence)cache.set(f.rtpTimestamp,{frame:f,received:now});}for(const [k,v] of cache)if(now-v.received>500)cache.delete(k);while(cache.size>64)cache.delete(cache.keys().next().value);}
function cachedFrame(cache,stamp,now){const v=cache.get(stamp);return v&&now>=v.received&&now-v.received<=500?v.frame:null;}
function validFrameMatch(f,stamp){return !!f&&Number.isInteger(stamp)&&stamp>=0&&stamp<=4294967295&&f.rtpTimestamp===stamp&&Number.isSafeInteger(f.sequence)&&Number.isInteger(f.generation)&&Array.isArray(f.poses)&&f.poses.length===2&&f.poses.every(q=>Array.isArray(q)&&q.length===4&&q.every(Number.isFinite)&&Math.abs(Math.hypot(...q)-1)<.1);}
//)HTML",R"HTML(
// Pinhole inverse mapping. Device axes mapped provisionally to camera axes.
function warpRotation(render,current){
 if(![render,current].every(q=>Array.isArray(q)&&q.length===4&&q.every(Number.isFinite)&&Math.abs(Math.hypot(...q)-1)<.1))return null;
 let v=qlog(qmul(qinv(qnorm(render)),qnorm(current)));if(Math.hypot(...v)>.08)return null;
 return qexp([v[0],v[2],-v[1]]);
}
function warpRay(q,x,y,aspect){let r=qmul(qmul(q,[0,x*aspect,y,1]),qinv(q));return r[3]>.01?[r[1]/r[3]/aspect,r[2]/r[3]]:null;}
let perspectiveGPU=null,perspectiveFailed=false;
function createPerspectiveGPU(){
 const canvas=document.createElement('canvas'),gl=canvas.getContext('webgl2',{alpha:false,preserveDrawingBuffer:true});if(!gl)throw Error('WebGL2 unavailable');
 const program=gl.createProgram();for(const [type,source] of [[gl.VERTEX_SHADER,`#version 300 es
 out vec2 uv;void main(){vec2 p=vec2(float((gl_VertexID<<1)&2),float(gl_VertexID&2));uv=p;gl_Position=vec4(p*2.-1.,0.,1.);}`],[gl.FRAGMENT_SHADER,`#version 300 es
 precision highp float;in vec2 uv;out vec4 color;uniform sampler2D image;uniform vec4 q,frustum;
 void main(){vec3 r=vec3(mix(frustum.x,frustum.y,uv.x),-mix(frustum.z,frustum.w,uv.y),1.);r+=2.*cross(q.yzw,cross(q.yzw,r)+q.x*r);vec2 s=r.xy/max(.01,r.z),t=vec2((s.x-frustum.x)/(frustum.y-frustum.x),(s.y+frustum.w)/(frustum.w-frustum.z));if(r.z<=.01||any(lessThan(t,vec2(0)))||any(greaterThan(t,vec2(1)))){color=vec4(0,0,0,1);return;}color=texture(image,t);}`]]){let sh=gl.createShader(type);gl.shaderSource(sh,source);gl.compileShader(sh);if(!gl.getShaderParameter(sh,gl.COMPILE_STATUS))throw Error(gl.getShaderInfoLog(sh));gl.attachShader(program,sh);gl.deleteShader(sh);}
 gl.linkProgram(program);if(!gl.getProgramParameter(program,gl.LINK_STATUS))throw Error(gl.getProgramInfoLog(program));gl.useProgram(program);gl.bindVertexArray(gl.createVertexArray());gl.bindTexture(gl.TEXTURE_2D,gl.createTexture());for(let k of [gl.TEXTURE_MIN_FILTER,gl.TEXTURE_MAG_FILTER])gl.texParameteri(gl.TEXTURE_2D,k,gl.LINEAR);for(let k of [gl.TEXTURE_WRAP_S,gl.TEXTURE_WRAP_T])gl.texParameteri(gl.TEXTURE_2D,k,gl.CLAMP_TO_EDGE);
 return (img,q,frustum)=>{if(gl.isContextLost())throw Error('context lost');canvas.width=img.width;canvas.height=img.height;gl.viewport(0,0,canvas.width,canvas.height);gl.texImage2D(gl.TEXTURE_2D,0,gl.RGBA,gl.RGBA,gl.UNSIGNED_BYTE,img);gl.uniform4fv(gl.getUniformLocation(program,'q'),q);gl.uniform4fv(gl.getUniformLocation(program,'frustum'),frustum||[-img.width/img.height,img.width/img.height,-1,1]);gl.drawArrays(gl.TRIANGLES,0,3);if(gl.getError()!==gl.NO_ERROR)throw Error('warp failed');return canvas;};
}
// Refresh from an immutable presentation, never from a previously warped image.
function timewarpEligible(match,mediaTime,now,sensorAt){return !!match&&match.mediaTime===mediaTime&&now-match.observedAt>=0&&now-match.observedAt<=150&&now-sensorAt>=0&&now-sensorAt<150;}
function perspectiveCorrect(canvas,a,poses,current,cameras=window.phonevrFrameMatch?.cameras){
 if(perspectiveFailed||!el('gpu').checked||el('worldMode').value!=='off'||el('flowMode').value!=='off'||el('liveDepth').value!=='off'||![0,1].every(e=>lensK(e)===0&&opticalNeutral(opticalParams(e)))||!['left','right'].every(side=>['yaw','pitch','roll'].every(k=>Number(el(side+k).value)===0)))return false;
 const frustums=cameras&&poses.map((_,e)=>croppedFrustum(cameras[e],overscanScale())),calibrated=!!frustums&&frustums.every(Boolean);let qs=poses.map(q=>headWarp(q,current));let moves=null;if(calibrated&&depthWarpWanted()){const match=window.phonevrFrameMatch;noteCameras(cameraTrack,match);const age=clockSync&&match?performance.now()+clockSync.offset-match.captureMs:NaN;moves=[0,1].map(e=>motionOffset(cameraTrack,e,age));}
 if(qs.some(q=>!q)||qs.every(q=>Math.hypot(...q.slice(1))<.0005)&&!moves?.some(m=>Math.hypot(...m)>.1))return false;
 let regions=[0,1].map(e=>[a[2+e*2],a[3+e*2],Math.min(a[0],Math.max(1,Number(el(regionIds[e*2]).value)||a[0])),Math.min(a[1],Math.max(1,Number(el(regionIds[e*2+1]).value)||a[1]))]);
 if(regions.some(([x,y,w,h])=>![x,y,w,h].every(Number.isInteger)||w!==a[0]||h!==a[1]||x<0||y<0||x+w>canvas.width||y+h>canvas.height||w/h<.25||w/h>4))return false;
 try{if(!perspectiveGPU)perspectiveGPU=createPerspectiveGPU();let outputs=regions.map(([x,y,w,h],e)=>{let eye=document.createElement('canvas');eye.width=w;eye.height=h;eye.getContext('2d').drawImage(canvas,x,y,w,h,0,0,w,h);let warped=moves&&depthWarped(eye,e,qs[e],frustums[e],cameras[e],moves[e],performance.now())||perspectiveGPU(eye,qs[e],calibrated?frustums[e]:null);eye.getContext('2d').drawImage(warped,0,0);return eye;});let c=canvas.getContext('2d');regions.forEach(([x,y],e)=>c.drawImage(outputs[e],x,y));return true;}catch(e){perspectiveFailed=true;return false;}
}
function matchedRoll(render,current){if(![render,current].every(q=>Array.isArray(q)&&q.length===4&&q.every(Number.isFinite)&&Math.abs(Math.hypot(...q)-1)<.1))return null;let v=qlog(qmul(qinv(qnorm(render)),qnorm(current)));if(Math.hypot(...v)>.12||Math.hypot(v[0],v[2])>.025)return null;return -v[1];}
// Small-angle screen-space approximation, not perspective timewarp.
function matchedShift(render,current,yaw,pitch){if(![render,current].every(q=>Array.isArray(q)&&q.length===4&&q.every(Number.isFinite)&&Math.abs(Math.hypot(...q)-1)<.1))return null;if(![yaw,pitch].every(v=>Number.isFinite(v)&&Math.abs(v)<=2))return null;let v=qlog(qmul(qinv(qnorm(render)),qnorm(current)));if(Math.hypot(...v)>.08)return null;let x=v[2]*yaw,y=v[0]*pitch;if(Math.hypot(x,y)>.06)return null;return {x,y,roll:-v[1]};}
// matchedRoll/matchedShift expect roll on axis 1 and yaw on axis 2; device poses use Y for yaw and Z for roll.
function rollFirst(q){return Array.isArray(q)&&q.length===4?[q[0],q[1],-q[3],q[2]]:q;}
function correctMatchedRoll(canvas,a,poses,current){if(el('perspectiveReproject').checked)return perspectiveCorrect(canvas,a,poses,current);poses=poses.map(rollFirst);current=rollFirst(current);let shift=el('shiftReproject').checked&&[0,1].every(e=>lensK(e)===0)&&['left','right'].every(side=>['yaw','pitch','roll'].every(k=>Number(el(side+k).value)===0));let transforms=poses.map(q=>shift?matchedShift(q,current,Number(el('shiftYaw').value),Number(el('shiftPitch').value)):(()=>{let roll=matchedRoll(q,current);return roll===null?null:{x:0,y:0,roll};})());if(transforms.some(v=>v===null)||transforms.every(v=>Math.hypot(v.x,v.y,v.roll)<.001))return false;let copy=document.createElement('canvas');copy.width=canvas.width;copy.height=canvas.height;copy.getContext('2d').drawImage(canvas,0,0);let c=canvas.getContext('2d');for(let e=0;e<2;e++){let w=Math.min(a[0],Math.max(1,Number(el(regionIds[e*2]).value)||a[0])),h=Math.min(a[1],Math.max(1,Number(el(regionIds[e*2+1]).value)||a[1])),x=a[2+e*2],y=a[3+e*2],v=transforms[e];c.save();c.beginPath();c.rect(x,y,w,h);c.clip();c.clearRect(x,y,w,h);c.translate(x+w/2+v.x*w,y+h/2+v.y*h);c.rotate(v.roll);c.drawImage(copy,x,y,w,h,-w/2,-h/2,w,h);c.restore();}return true;}
function perceive(img,a){let gpuResult=gpuPerceive(img,a);if(gpuResult)return gpuResult;let result=null;for(let e=0;e<2;e++){let side=e?'R':'L',p={};perceptionKeys.forEach(k=>{let f=el('p'+side+k);p[k]=k==='color'?f.value:Math.max(Number(f.min),Math.min(Number(f.max),Number(f.value)||0));});let neutral=perceptionKeys.every((k,i)=>p[k]===perceptionDefaults[i]);if(neutral){perceptionState[e]={};continue;}if(!result){result=perceptionComposite||(perceptionComposite=document.createElement('canvas'));if(result.width!==a[0]*2||result.height!==a[1]){result.width=a[0]*2;result.height=a[1];}result.getContext('2d').drawImage(img,0,0,result.width,result.height);}let s=perceptionState[e],scale=Math.min(1,480/Math.max(a[0],a[1]))*Math.max(.15,p.acuity),w=Math.max(1,Math.round(a[0]*scale)),h=Math.max(1,Math.round(a[1]*scale));if(!s.canvas||s.canvas.width!==w||s.canvas.height!==h){s=perceptionState[e]={canvas:document.createElement('canvas'),history:new Float32Array(w*h),exposure:1};s.canvas.width=w;s.canvas.height=h;}let ctx=s.canvas.getContext('2d',{willReadFrequently:true});let stamp=img instanceof HTMLVideoElement?img.currentTime:null;let signature=JSON.stringify(p);if(s.signature!==signature){s.queue=[];s.lastDraw=0;}let now=performance.now();if((!p.hz||!s.lastDraw||now-s.lastDraw>=1000/p.hz)&&(stamp===null||stamp!==s.stamp||signature!==s.signature)){s.lastDraw=now;ctx.drawImage(img,e*a[0],0,a[0],a[1],0,0,w,h);let frame=ctx.getImageData(0,0,w,h),sum=0;if(p.delay){s.queue=s.queue||[];s.queue.push({time:now,frame});while(s.queue.length>64)s.queue.shift();while(s.queue.length>1&&s.queue[1].time<=now-p.delay)s.queue.shift();frame=s.queue[0].frame;}else s.queue=[];for(let i=0;i<frame.data.length;i+=4)sum+=(.2126*frame.data[i]+.7152*frame.data[i+1]+.0722*frame.data[i+2])/255;let target=Math.max(.5,Math.min(4,.35/Math.max(.02,sum/(w*h))));s.exposure+=.12*(target-s.exposure);let r=transformPixels(frame.data,s.previous,s.history,w,h,p,1+p.adapt*(s.exposure-1));s.previous=r.next;ctx.putImageData(new ImageData(r.out,w,h),0,0);s.stamp=stamp;s.signature=signature;}result.getContext('2d').drawImage(s.canvas,e*a[0],0,a[0],a[1]);}return result||img;}
//)HTML",R"HTML(

function gpuPerceive(img,a){
 if(!el('gpu').checked)return null;
 const configs=['L','R'].map(side=>Object.fromEntries(perceptionKeys.map(k=>[k,k==='color'?el('p'+side+k).value:Number(el('p'+side+k).value)])));

 if(configs.every(p=>perceptionKeys.every((k,i)=>p[k]===perceptionDefaults[i]))){if(gpuEngine)gpuEngine.reset();return img;}
 try{if(!gpuEngine)gpuEngine=createGPU();return gpuEngine.draw(img,a,configs);}catch(e){el('gpu').checked=false;statusText('GPU unavailable; CPU fallback: '+e.message);return null;}
}
let gpuEngine=null;
// Choose the latest sample at or before the requested time; never use future samples.
function delayedSample(samples,now,delay){for(let j=samples.length-1;j>=0;j--)if(samples[j].time<=now-delay)return samples[j];return samples[0]||null;}
function delayCapacity(w,h){return Math.min(64,Math.floor(64*1024*1024/(w*h*8)));}
function createGPU(){const canvas=document.createElement('canvas'),gl=canvas.getContext('webgl2',{alpha:false,antialias:false,preserveDrawingBuffer:true});if(!gl)throw Error('WebGL2 required');
 const vs=`#version 300 es
 out vec2 uv;void main(){vec2 p=vec2(float((gl_VertexID<<1)&2),float(gl_VertexID&2));uv=p;gl_Position=vec4(p*2.-1.,0,1);}`;
 const fs=`#version 300 es
 precision highp float;in vec2 uv;out vec4 outColor;uniform sampler2D src,prev,signalPrev;uniform vec2 size;uniform float eye,gain,contrast,motion,threshold,staticV,trail,peripheral,acuity,localV,glare,lightTrail,peripheralAcuity;uniform int mode,history;uniform float adapt;uniform sampler2D exposureTex;
 float lum(vec3 c){return dot(c,vec3(.2126,.7152,.0722));}vec3 sampleEye(vec2 p){return texture(src,vec2((clamp(p.x,0.5/size.x,1.-0.5/size.x)+eye)*.5,clamp(p.y,.5/size.y,1.-.5/size.y))).rgb;}
 void main(){vec2 p=uv;float radial=min(1.,length(p-.5)*1.414);vec3 c=sampleEye(p);float l=lum(c);float old=lum(texture(prev,vec2((p.x+eye)*.5,p.y)).rgb);float m=history==0?0.:clamp((abs(l-old)-threshold)*5.*(1.+peripheral*radial*2.),0.,1.);m=max(m,history==0?0.:texture(signalPrev,vec2((p.x+eye)*.5,p.y)).a*max(trail,lightTrail*.9));float stepV=max(1.,1./max(.15,acuity)+radial*peripheralAcuity*12.);c=sampleEye((floor(p*size/stepV)*stepV+.5)/size);if(mode==1)c=vec3(l);if(mode==2)c.rg=vec2((c.r+c.g)*.5);if(mode==3)c=clamp(vec3(2.*l,1.-abs(2.*l-1.),2.*(1.-l)),0.,1.);if(mode==4)c=vec3(clamp((abs(l-lum(sampleEye(p-vec2(1./size.x,0))))+abs(l-lum(sampleEye(p-vec2(0,1./size.y)))))*4.,0.,1.));if(mode==5)c.gb=vec2(0);if(mode==6)c.rb=vec2(0);if(mode==7)c.rg=vec2(0);float ambient=0.;for(int y=-1;y<=1;y++)for(int x=-1;x<=1;x++)ambient+=lum(sampleEye(p+vec2(float(x),float(y))*16./size))/9.;float lg=mix(1.,clamp(.35/max(.03,ambient),.5,3.),localV);float g=1.-glare*clamp((ambient-.55)*2.,0.,1.);c=clamp((c*gain*lg*mix(1.,texture(exposureTex,vec2((eye+.5)*.5,.5)).r*4.,adapt)-.5)*contrast+.5,0.,1.);outColor=vec4(clamp(c*(1.-motion*(1.-staticV)*(1.-m))*g+motion*m*.35+lightTrail*m*max(l,old)*.5,0.,1.),m);}`;
 function shader(type,source){let sh=gl.createShader(type);gl.shaderSource(sh,source);gl.compileShader(sh);if(!gl.getShaderParameter(sh,gl.COMPILE_STATUS))throw Error(gl.getShaderInfoLog(sh));return sh;}let program=gl.createProgram();gl.attachShader(program,shader(gl.VERTEX_SHADER,vs));gl.attachShader(program,shader(gl.FRAGMENT_SHADER,fs));gl.linkProgram(program);if(!gl.getProgramParameter(program,gl.LINK_STATUS))throw Error(gl.getProgramInfoLog(program));gl.useProgram(program);gl.bindVertexArray(gl.createVertexArray());
 function texture(){let t=gl.createTexture();gl.bindTexture(gl.TEXTURE_2D,t);for(let k of [gl.TEXTURE_MIN_FILTER,gl.TEXTURE_MAG_FILTER])gl.texParameteri(gl.TEXTURE_2D,k,gl.LINEAR);for(let k of [gl.TEXTURE_WRAP_S,gl.TEXTURE_WRAP_T])gl.texParameteri(gl.TEXTURE_2D,k,gl.CLAMP_TO_EDGE);return t;}let current=texture(),previous=texture(),signal=texture(),target=texture(),fb=gl.createFramebuffer(),copyFB=gl.createFramebuffer(),valid=false,lastStamp=null,lastEye=[-Infinity,-Infinity];let delayFrames=[],delayFree=[],delayLast=-Infinity;function clearDelay(){for(const f of delayFrames)gl.deleteTexture(f.tex);for(const t of delayFree)gl.deleteTexture(t);delayFrames=[];delayFree=[];delayLast=-Infinity;}const meterProgram=gl.createProgram();gl.attachShader(meterProgram,shader(gl.VERTEX_SHADER,vs));gl.attachShader(meterProgram,shader(gl.FRAGMENT_SHADER,`#version 300 es
precision highp float;out vec4 outColor;uniform sampler2D src,oldMeter;uniform int validMeter;void main(){float eye=floor(gl_FragCoord.x),sum=0.;for(int y=0;y<16;y++)for(int x=0;x<16;x++){vec2 p=(vec2(float(x),float(y))+.5)/16.;sum+=dot(texture(src,vec2((p.x+eye)*.5,p.y)).rgb,vec3(.2126,.7152,.0722));}float target=clamp(.35/max(.02,sum/256.),.5,4.)/4.;float old=validMeter==0?.25:texelFetch(oldMeter,ivec2(int(eye),0),0).r;outColor=vec4(mix(old,target,.12),0.,0.,1.);}`));gl.linkProgram(meterProgram);if(!gl.getProgramParameter(meterProgram,gl.LINK_STATUS))throw Error(gl.getProgramInfoLog(meterProgram));let meterA=texture(),meterB=texture(),meterFB=gl.createFramebuffer(),meterValid=false;for(const tex of [meterA,meterB]){gl.bindTexture(gl.TEXTURE_2D,tex);gl.texImage2D(gl.TEXTURE_2D,0,gl.RGBA8,2,1,0,gl.RGBA,gl.UNSIGNED_BYTE,new Uint8Array([64,0,0,255,64,0,0,255]));}function updateMeter(){gl.useProgram(meterProgram);gl.activeTexture(gl.TEXTURE4);gl.bindTexture(gl.TEXTURE_2D,meterA);gl.uniform1i(gl.getUniformLocation(meterProgram,'src'),0);gl.uniform1i(gl.getUniformLocation(meterProgram,'oldMeter'),4);gl.uniform1i(gl.getUniformLocation(meterProgram,'validMeter'),meterValid?1:0);gl.bindFramebuffer(gl.FRAMEBUFFER,meterFB);gl.framebufferTexture2D(gl.FRAMEBUFFER,gl.COLOR_ATTACHMENT0,gl.TEXTURE_2D,meterB,0);if(gl.checkFramebufferStatus(gl.FRAMEBUFFER)!==gl.FRAMEBUFFER_COMPLETE)throw Error('Exposure framebuffer incomplete');gl.viewport(0,0,2,1);gl.drawArrays(gl.TRIANGLES,0,3);[meterA,meterB]=[meterB,meterA];meterValid=true;gl.bindTexture(gl.TEXTURE_2D,meterA);gl.useProgram(program);gl.bindFramebuffer(gl.FRAMEBUFFER,fb);}
 const loc=k=>gl.getUniformLocation(program,k),f=(k,v)=>gl.uniform1f(loc(k),v),i=(k,v)=>gl.uniform1i(loc(k),v);i('src',0);i('prev',1);i('signalPrev',2);i('exposureTex',4);
 return {reset(){clearDelay();valid=false;lastStamp=null;meterValid=false;lastEye=[-Infinity,-Infinity];},draw(img,a,ps){if(gl.isContextLost())throw Error('GPU context lost');let w=a[0],h=a[1];if(canvas.width!==2*w||canvas.height!==h){clearDelay();canvas.width=2*w;canvas.height=h;valid=false;lastEye=[-Infinity,-Infinity];lastStamp=null;meterValid=false;for(const tex of [signal,target]){gl.activeTexture(gl.TEXTURE2);gl.bindTexture(gl.TEXTURE_2D,tex);gl.texImage2D(gl.TEXTURE_2D,0,gl.RGBA8,2*w,h,0,gl.RGBA,gl.UNSIGNED_BYTE,null);}}let stamp=img instanceof HTMLVideoElement?img.currentTime:null;let signature=JSON.stringify(ps);let changed=signature!==this.signature;let now=performance.now();if(stamp!==null&&stamp===lastStamp&&signature===this.signature)return canvas;this.signature=signature;gl.pixelStorei(gl.UNPACK_FLIP_Y_WEBGL,true);gl.activeTexture(gl.TEXTURE0);gl.bindTexture(gl.TEXTURE_2D,current);gl.texImage2D(gl.TEXTURE_2D,0,gl.RGBA,gl.RGBA,gl.UNSIGNED_BYTE,img);gl.activeTexture(gl.TEXTURE1);gl.bindTexture(gl.TEXTURE_2D,valid?previous:current);gl.activeTexture(gl.TEXTURE2);gl.bindTexture(gl.TEXTURE_2D,signal);gl.bindFramebuffer(gl.FRAMEBUFFER,fb);gl.framebufferTexture2D(gl.FRAMEBUFFER,gl.COLOR_ATTACHMENT0,gl.TEXTURE_2D,target,0);if(gl.checkFramebufferStatus(gl.FRAMEBUFFER)!==gl.FRAMEBUFFER_COMPLETE)throw Error('GPU framebuffer incomplete');if(ps.some(p=>p.adapt))updateMeter();else{meterValid=false;gl.activeTexture(gl.TEXTURE4);gl.bindTexture(gl.TEXTURE_2D,meterA);}gl.uniform2f(loc('size'),w,h);i('history',valid?1:0);for(let e=0;e<2;e++){gl.viewport(e*w,0,w,h);let p=ps[e];if(valid&&!changed&&p.hz&&now-lastEye[e]<1000/p.hz){gl.bindFramebuffer(gl.READ_FRAMEBUFFER,copyFB);gl.framebufferTexture2D(gl.READ_FRAMEBUFFER,gl.COLOR_ATTACHMENT0,gl.TEXTURE_2D,signal,0);gl.blitFramebuffer(e*w,0,(e+1)*w,h,e*w,0,(e+1)*w,h,gl.COLOR_BUFFER_BIT,gl.NEAREST);gl.bindFramebuffer(gl.FRAMEBUFFER,fb);continue;}lastEye[e]=now;f('eye',e);f('adapt',p.adapt||0);for(let k of ['gain','contrast','motion','threshold','trail','peripheral','acuity','glare','lightTrail','peripheralAcuity'])f(k,p[k]);f('staticV',p.static);f('localV',p.local);i('mode',['normal','mono','dichromatic','falsecolor','edges','red','green','blue'].indexOf(p.color));gl.drawArrays(gl.TRIANGLES,0,3);}gl.bindFramebuffer(gl.READ_FRAMEBUFFER,fb);gl.bindFramebuffer(gl.DRAW_FRAMEBUFFER,null);if(ps.some(p=>p.delay>0)){
 const cap=delayCapacity(w,h);if(cap<2)throw Error('GPU delay exceeds texture budget');
 const interval=Math.max(1000/30,Math.max(...ps.map(p=>p.delay))/(cap-1));
 if(now-delayLast>=interval||!delayFrames.length){let tex;if(delayFrames.length>=cap)tex=delayFrames.shift().tex;else tex=delayFree.pop()||texture();gl.activeTexture(gl.TEXTURE3);gl.bindTexture(gl.TEXTURE_2D,tex);gl.copyTexImage2D(gl.TEXTURE_2D,0,gl.RGBA,0,0,2*w,h,0);delayFrames.push({time:now,tex});delayLast=now;}
//)HTML",R"HTML(
 for(let e=0;e<2;e++){let sample=ps[e].delay>0?delayedSample(delayFrames,now,ps[e].delay):null;gl.bindFramebuffer(gl.READ_FRAMEBUFFER,sample?copyFB:fb);if(sample)gl.framebufferTexture2D(gl.READ_FRAMEBUFFER,gl.COLOR_ATTACHMENT0,gl.TEXTURE_2D,sample.tex,0);gl.blitFramebuffer(e*w,0,(e+1)*w,h,e*w,0,(e+1)*w,h,gl.COLOR_BUFFER_BIT,gl.NEAREST);}
 }else{if(delayFrames.length)clearDelay();gl.blitFramebuffer(0,0,2*w,h,0,0,2*w,h,gl.COLOR_BUFFER_BIT,gl.NEAREST);}gl.bindFramebuffer(gl.FRAMEBUFFER,null);[signal,target]=[target,signal];if(gl.getError()!==gl.NO_ERROR)throw Error('WebGL draw failed');[current,previous]=[previous,current];valid=true;lastStamp=stamp;return canvas;}};
}

el("resetPerception").onclick=resetPerception;
for(const [name,overrides] of Object.entries({nocturnal:{gain:2,local:.8,adapt:.7,color:'mono'},glare:{glare:.9},firefly:{lightTrail:.9,trail:.8},raptor:{peripheralAcuity:.8},redfilter:{color:'red'},slowvision:{hz:12,delay:150}})){perceptionPresets[name]=perceptionKeys.map((k,i)=>overrides[k]??perceptionDefaults[i]);el('perceptionPreset').add(new Option(name,name));}
function controlVisibility(v){const rtc=v.rtcMode,world=v.worldMode!=='off',spatial=world&&v.worldMode!=='weather'&&v.worldMode!=='gameTime'&&v.worldMode!=='material'&&v.worldMode!=='sunDirection',flow=v.flowMode!=='off',vector=flow&&v.flowMode!=='light',depth=v.liveDepth!=='off',shift=v.rollReproject&&v.shiftReproject;return {bitrate:rtc,fps:rtc,adaptive:rtc,streamPreset:rtc,quality:!rtc,distortion:!v.independentOptics,optics:!v.independentOptics,leftDistortion:v.independentOptics,rightDistortion:v.independentOptics,shiftReproject:v.rollReproject,perspectiveReproject:v.rollReproject,depthReproject:v.rollReproject,frameInterpolation:rtc&&!v.rollReproject,shiftYaw:shift,shiftPitch:shift,worldRange:spatial,worldStrength:world,worldPlacement:spatial,worldDepth:spatial,worldTrails:spatial&&v.worldPlacement!=='radar',predictionMs:spatial&&v.worldPlacement!=='radar'&&v.worldTrails,signalMix:v.worldMode==='combined',liveDepthStrength:depth,liveDepthCutoff:['foreground','layers','fullForeground'].includes(v.liveDepth),liveDepthReverse:depth,flowStrength:flow,lightThreshold:v.flowMode==='light',flowCompensation:vector,flowRotation:vector&&v.flowCompensation>0,flowExpansion:vector&&v.flowCompensation>0};}
function updateControls(){const values={};for(const id of ['rtcMode','independentOptics','rollReproject','shiftReproject','worldMode','worldPlacement','worldTrails','liveDepth','flowMode','flowCompensation']){let f=el(id);if(f)values[id]=f.type==='checkbox'?f.checked:f.value;}const visibility=controlVisibility(values);for(const id of ['mixThermal','mixMotion','mixApproach','mixAccel','mixCombat','mixHostile','mixHealth','mixStamina','mixMagicka','mixAttack','mixEncounter','mixCasting','mixLocomotion','mixVertical','mixRetreat'])visibility[id]=values.worldMode==='combined';for(const side of ['L','R']){let motion=Number(el('p'+side+'motion').value),light=Number(el('p'+side+'lightTrail').value);for(const k of ['threshold','trail','peripheral','static'])visibility['p'+side+k]=!!(motion||light);}for(const [id,visible] of Object.entries(visibility)){let f=el(id);if(f)f.parentElement.hidden=!visible;}}
function organizeController(){for(const field of Array.from(document.body.children).filter(n=>n.tagName==='FIELDSET')){const legend=field.querySelector(':scope > legend');if(!legend)continue;const section=document.createElement('details'),summary=document.createElement('summary');summary.textContent=legend.textContent;section.open=['Video','Animal vision'].includes(summary.textContent);field.before(section);section.append(summary,field);}const mix=el('mixThermal').closest('fieldset'),world=el('worldMode').closest('fieldset');for(const id of ['predictionMs','signalMix','mixThermal','mixMotion','mixApproach','mixAccel','mixCombat','mixHostile','mixHealth','mixStamina','mixMagicka','mixAttack','mixEncounter','mixCasting','mixLocomotion','mixVertical','mixRetreat'])world.append(el(id).parentElement);updateControls();}
document.addEventListener('change',updateControls);document.addEventListener('input',updateControls);
function estimateFlow(prev,cur,w,h,dt,old){
 const out=[]; if(!prev||prev.length!==cur.length||dt<.015||dt>.5)return out;
 for(let y=8;y<h-8;y+=8)for(let x=8;x<w-8;x+=8){
 let mean=0,sq=0;for(let j=-2;j<=2;j++)for(let i=-2;i<=2;i++){let v=cur[(y+j)*w+x+i];mean+=v;sq+=v*v;}if(sq/25-(mean/25)**2<.001)continue;
 let best=Infinity,second=Infinity,dx=0,dy=0,zero=0;
 for(let v=-4;v<=4;v++)for(let u=-4;u<=4;u++){let cost=0;for(let j=-2;j<=2;j++)for(let i=-2;i<=2;i++)cost+=Math.abs(cur[(y+j)*w+x+i]-prev[(y+j-v)*w+x+i-u]);if(!u&&!v)zero=cost;if(cost<best){second=best;best=cost;dx=u;dy=v;}else if(cost<second)second=cost;}
 if(best/25>.12||second-best<.08||zero-best<.12||Math.abs(dx)===4||Math.abs(dy)===4)continue;
 let vx=dx/w/dt,vy=dy/h/dt,p=old?.find(q=>Math.abs(q.x-(x-dx)/w)<4/w&&Math.abs(q.y-(y-dy)/h)<4/h);out.push({x:x/w,y:y/h,vx,vy,acc:p?Math.hypot(vx-p.vx,vy-p.vy)/dt:null});
 }return out;
}
function compensateFlow(vectors,strength){
 if(vectors.length<6||!strength)return vectors;
 const median=a=>{a.sort((x,y)=>x-y);let m=Math.floor(a.length/2);return a.length%2?a[m]:(a[m-1]+a[m])/2;};
 let x=median(vectors.map(v=>v.vx)),y=median(vectors.map(v=>v.vy));
 let tolerance=Math.max(.04,Math.hypot(x,y)*.35),support=vectors.filter(v=>Math.hypot(v.vx-x,v.vy-y)<=tolerance).length;
 if(support/vectors.length<.6)return vectors;
 return vectors.map(v=>({...v,vx:v.vx-x*strength,vy:v.vy-y*strength,acc:null}));
}
// Robust screen-space translation plus roll-like motion; not a camera pose estimate.
function compensateRotation(vectors,strength,aspect){
 if(!strength||vectors.length<6||!Number.isFinite(aspect)||aspect<=0)return vectors;
 if(vectors.some(v=>![v.x,v.y,v.vx,v.vy].every(Number.isFinite)))return vectors;
 const median=a=>{a.sort((x,y)=>x-y);let m=a.length>>1;return a.length%2?a[m]:(a[m-1]+a[m])/2;};
 let slopes=[];for(let i=0;i<vectors.length;i++)for(let j=i+1;j<vectors.length;j++){let a=vectors[i],b=vectors[j],dx=(b.x-a.x)*aspect,dy=b.y-a.y,r=dx*dx+dy*dy;if(r>.04)slopes.push((dx*(b.vy-a.vy)-dy*(b.vx-a.vx)*aspect)/r);}
 if(slopes.length<6)return compensateFlow(vectors,strength);
 let omega=median(slopes);if(!Number.isFinite(omega)||Math.abs(omega)>8)return compensateFlow(vectors,strength);
 let tx=median(vectors.map(v=>v.vx+omega*(v.y-.5)/aspect)),ty=median(vectors.map(v=>v.vy-omega*(v.x-.5)*aspect));
 let residual=v=>Math.hypot((v.vx-tx+omega*(v.y-.5)/aspect)*aspect,v.vy-ty-omega*(v.x-.5)*aspect);
 if(vectors.filter(v=>residual(v)<=.06).length/vectors.length<.6)return compensateFlow(vectors,strength);
 return vectors.map(v=>({...v,vx:v.vx-strength*(tx-omega*(v.y-.5)/aspect),vy:v.vy-strength*(ty+omega*(v.x-.5)*aspect),acc:null}));
}
// Robust similarity flow: translation, roll and radial expansion. Image-derived only.
function compensateSimilarity(vectors,strength,aspect){
 if(!Number.isFinite(strength)||strength<=0||vectors.length<8||!Number.isFinite(aspect)||aspect<=0||vectors.some(v=>![v.x,v.y,v.vx,v.vy].every(Number.isFinite)))return vectors;
 strength=Math.min(1,strength);
 const median=a=>{a.sort((x,y)=>x-y);let m=a.length>>1;return a.length%2?a[m]:(a[m-1]+a[m])/2;};
 let scales=[],rolls=[];
 for(let i=0;i<vectors.length;i++)for(let j=i+1;j<vectors.length;j++){
  let a=vectors[i],b=vectors[j],x=(b.x-a.x)*aspect,y=b.y-a.y,u=(b.vx-a.vx)*aspect,v=b.vy-a.vy,r=x*x+y*y;
  if(r>.04){scales.push((x*u+y*v)/r);rolls.push((x*v-y*u)/r);}
 }
 if(scales.length<8)return compensateRotation(vectors,strength,aspect);
 let k=median(scales),o=median(rolls);
 if(Math.abs(k)>8||Math.abs(o)>8)return compensateRotation(vectors,strength,aspect);
 let model=v=>[k*(v.x-.5)-o*(v.y-.5)/aspect,k*(v.y-.5)+o*(v.x-.5)*aspect];
 let tx=median(vectors.map(v=>v.vx-model(v)[0])),ty=median(vectors.map(v=>v.vy-model(v)[1]));
 let support=vectors.filter(v=>{let [x,y]=model(v);return Math.hypot((v.vx-x-tx)*aspect,v.vy-y-ty)<=.06;});
 if(support.length/vectors.length<.7||Math.max(...support.map(v=>v.x))-Math.min(...support.map(v=>v.x))<.35||Math.max(...support.map(v=>v.y))-Math.min(...support.map(v=>v.y))<.35)return compensateRotation(vectors,strength,aspect);
 return vectors.map(v=>{let [x,y]=model(v);return {...v,vx:v.vx-strength*(x+tx),vy:v.vy-strength*(y+ty),acc:null};});
}
// Compare residual velocities along the raw displacement, not the compensated displacement.
// Exact presented-frame pose evidence; do not infer camera motion from live sensor timing.
function flowPoseDelta(previous,current,eye,dt){
 if(!previous||!current||previous.generation!==current.generation||current.sequence<=previous.sequence||!Number.isFinite(dt)||dt<.015||dt>.5)return null;
 if(!validFrameMatch(previous,previous.rtpTimestamp)||!validFrameMatch(current,current.rtpTimestamp))return null;
 let v=qlog(qmul(qinv(qnorm(previous.poses[eye])),qnorm(current.poses[eye])));
 return Math.hypot(...v)<=.12?v:null;
}
function poseRollFlow(vectors,delta,dt,aspect,strength){
//)HTML",R"HTML(
 if(!delta||!Number.isFinite(dt)||dt<.015||dt>.5||!Number.isFinite(aspect)||aspect<=0||!Number.isFinite(strength)||strength<=0||Math.hypot(delta[0],delta[2])>.025)return vectors;
 let omega=-delta[1]/dt; if(Math.abs(omega)>8||Math.abs(omega)<.01||vectors.length<6)return vectors;
 // Require image evidence before subtracting the predicted roll; axis sign is not yet calibrated on hardware.
 let model=v=>[-omega*(v.y-.5)/aspect,omega*(v.x-.5)*aspect];
 let support=vectors.filter(v=>{let [x,y]=model(v);return Math.hypot(x*aspect,y)>.015&&Math.hypot((v.vx-x)*aspect,v.vy-y)<.06;});
 if(support.length/vectors.length<.7)return vectors;
 return vectors.map(v=>{let [x,y]=model(v);return {...v,vx:v.vx-Math.min(1,strength)*x,vy:v.vy-Math.min(1,strength)*y,acc:null};});
}
// Experimental pinhole rotational flow; assumed 90-degree vertical FOV, not calibrated.
function perspectiveFlow(vectors,delta,dt,aspect,strength){
 if(!Array.isArray(delta)||delta.length!==3||!delta.every(Number.isFinite)||Math.hypot(...delta)>.12||Math.hypot(delta[0],delta[2])<.025||!Number.isFinite(dt)||dt<.015||dt>.5||!Number.isFinite(aspect)||aspect<.25||aspect>4||!Number.isFinite(strength)||strength<=0||vectors.length<8)return vectors;
 if(vectors.some(v=>![v.x,v.y,v.vx,v.vy].every(Number.isFinite)))return vectors;
 const model=v=>{let x=(v.x-.5)*2*aspect,y=(v.y-.5)*2;let [pitch,roll,yaw]=delta;return [(yaw*(1+x*x)+pitch*x*y+roll*y)/(2*aspect*dt),(pitch*(1+y*y)+yaw*x*y-roll*x)/(2*dt)];};
 let support=vectors.filter(v=>{let [x,y]=model(v);return Math.hypot(x*aspect,y)>.015&&Math.hypot((v.vx-x)*aspect,v.vy-y)<.06;});
 if(support.length/vectors.length<.7||Math.max(...support.map(v=>v.x))-Math.min(...support.map(v=>v.x))<.35||Math.max(...support.map(v=>v.y))-Math.min(...support.map(v=>v.y))<.35)return vectors;
 return vectors.map(v=>{let [x,y]=model(v);return {...v,vx:v.vx-Math.min(1,strength)*x,vy:v.vy-Math.min(1,strength)*y,acc:null};});
}
function residualAcceleration(raw,residual,previous,dt,w,h){
 if(!previous||!Number.isFinite(dt)||dt<.015||dt>.5)return residual.map(v=>({...v,acc:null}));
 return residual.map((v,i)=>{const r=raw[i];let x=r.x-r.vx*dt,y=r.y-r.vy*dt,best=null,dist=1;for(const q of previous){let d=Math.hypot((q.x-x)*w/4,(q.y-y)*h/4);if(d<dist){dist=d;best=q;}}return {...v,acc:best?Math.hypot(v.vx-best.vx,v.vy-best.vy)/dt:null};});
}
function environmentalLight(lum,w,h,threshold){
 if(!lum||lum.length!==w*h||w<2||h<2||!Number.isFinite(threshold))return [];
 const out=[];for(let by=0;by<4;by++)for(let bx=0;bx<4;bx++){let sum=0,sx=0,sy=0,n=0;for(let y=Math.floor(by*h/4);y<Math.floor((by+1)*h/4);y++)for(let x=Math.floor(bx*w/4);x<Math.floor((bx+1)*w/4);x++){let v=lum[y*w+x];if(!Number.isFinite(v))continue;n++;let q=Math.max(0,Math.min(1,v)-threshold);sum+=q;sx+=q*(x+.5)/w;sy+=q*(y+.5)/h;}if(sum>0&&n)out.push({x:sx/sum,y:sy/sum,weight:Math.min(1,sum/n/Math.max(.01,1-threshold))});}return out;
}
const flowState=[{},{}];
function drawFlow(c,img,a){let mode=el('flowMode').value;if(mode==='off'){flowState[0]={};flowState[1]={};return;}let now=performance.now(),strength=Math.max(0,Math.min(1,Number(el('flowStrength').value)||0)),stamp=img instanceof HTMLVideoElement?img.currentTime:null;
 for(let e=0;e<2;e++){let s=flowState[e],w=64,h=Math.max(24,Math.min(64,Math.round(64*a[1]/a[0])));if(!s.canvas||s.canvas.height!==h||s.sourceW!==a[0]||s.sourceH!==a[1]){s=flowState[e]={canvas:document.createElement('canvas'),sourceW:a[0],sourceH:a[1]};s.canvas.width=w;s.canvas.height=h;}
 if((!s.time||now-s.time>=80)&&(stamp===null||stamp!==s.stamp)){let lum=null,fast=mode==='light'?null:gpuFlow(img,a,e,(now-s.time)/1000);if(fast)s.vectors=fast;else{let ctx=s.canvas.getContext('2d',{willReadFrequently:true});ctx.drawImage(img,e*a[0],0,a[0],a[1],0,0,w,h);let d=ctx.getImageData(0,0,w,h).data;lum=new Float32Array(w*h);for(let i=0;i<lum.length;i++)lum[i]=(.2126*d[i*4]+.7152*d[i*4+1]+.0722*d[i*4+2])/255;s.vectors=estimateFlow(s.prev,lum,w,h,(now-s.time)/1000,s.vectors);}let amount=Math.max(0,Math.min(1,Number(el('flowCompensation').value)||0)),rotation=el('flowRotation').checked,expansion=el('flowExpansion').checked,key=JSON.stringify([amount,rotation,expansion]);let match=stamp!==null&&window.phonevrFrameMatch?.mediaTime===stamp&&now-window.phonevrFrameMatch.observedAt<150?window.phonevrFrameMatch:null,dt=(now-s.time)/1000,delta=flowPoseDelta(s.poseMatch,match,e,dt);let guided=rotation?cameraFlow(s.vectors,s.poseMatch?.cameras?.[e],match?.cameras?.[e],flowDepth(e),dt,amount,el('liveDepthReverse').checked):s.vectors;if(guided===s.vectors&&rotation&&expansion)guided=perspectiveFlow(s.vectors,delta,dt,a[0]/a[1],amount);if(guided===s.vectors&&rotation)guided=poseRollFlow(s.vectors,delta,dt,a[0]/a[1],amount);let residual=guided!==s.vectors?guided:(expansion?compensateSimilarity:rotation?compensateRotation:compensateFlow)(s.vectors,amount,a[0]/a[1]);s.poseMatch=match;s.accVectors=residualAcceleration(s.vectors,residual,s.compKey===key&&s.guided===(guided!==s.vectors)?s.residual:null,(now-s.time)/1000,w,h);s.guided=guided!==s.vectors;s.residual=residual;s.compKey=key;s.prev=lum;s.time=now;s.stamp=stamp;}
 if(now-s.time>300)continue;let rw=Math.min(a[0],Math.max(1,Number(el(regionIds[e*2]).value)||a[0])),rh=Math.min(a[1],Math.max(1,Number(el(regionIds[e*2+1]).value)||a[1])),ox=a[2+e*2],oy=a[3+e*2];c.save();c.beginPath();c.rect(ox,oy,rw,rh);c.clip();c.globalAlpha=strength;c.lineWidth=2;if(mode==='light'){for(let v of environmentalLight(s.prev,w,h,Math.max(0,Math.min(.99,Number(el('lightThreshold').value)||0)))){let p=lensPoint((v.x-.5)*a[0]*overscanScale()+rw/2,(v.y-.5)*a[1]*overscanScale()+rh/2,rw,rh,lensK(e));if(!p||!visiblePrimitive(p[0],p[1],rw,rh,24))continue;c.globalAlpha=strength*v.weight;c.strokeStyle='#ffdc88';c.beginPath();c.arc(ox+p[0],oy+p[1],5+18*v.weight,0,Math.PI*2);c.stroke();}c.restore();continue;}for(let v of (mode==='acceleration'?s.accVectors||[]:s.residual||[])){if(mode==='acceleration'&&v.acc===null)continue;let speed=Math.hypot(v.vx,v.vy),weight=mode==='acceleration'?v.acc*.12:speed*2;if(weight<.02)continue;let x=ox+(v.x-.5)*a[0]*overscanScale()+rw/2,y=oy+(v.y-.5)*a[1]*overscanScale()+rh/2,angle=Math.atan2(v.vy*a[1],v.vx*a[0]),len=mode==='direction'?14:Math.min(40,5+weight*30);let mapped=lensPoint(x-ox,y-oy,rw,rh,lensK(e)),end=lensPoint(x-ox+Math.cos(angle)*len,y-oy+Math.sin(angle)*len,rw,rh,lensK(e));if(!mapped||!end)continue;if(!visiblePrimitive(mapped[0],mapped[1],rw,rh,48)&&!visiblePrimitive(end[0],end[1],rw,rh,48))continue;x=ox+mapped[0];y=oy+mapped[1];c.strokeStyle=`hsl(${mode==='direction'?(angle*180/Math.PI+360)%360:120-120*Math.min(1,weight)} 95% 65%)`;c.beginPath();c.moveTo(x,y);let tx=ox+end[0],ty=oy+end[1];angle=Math.atan2(ty-y,tx-x);c.lineTo(tx,ty);for(let k of [-.6,.6]){c.moveTo(tx,ty);c.lineTo(tx-5*Math.cos(angle+k),ty-5*Math.sin(angle+k));}c.stroke();}c.restore();}
}

const flowControls=document.createElement('fieldset');flowControls.innerHTML='<legend>Image motion (experimental)</legend><label>Signal <select id="flowMode"><option value="off">Off</option><option value="direction">Direction</option><option value="velocity">Velocity</option><option value="acceleration">Acceleration</option><option value="light">Bright regions</option></select></label><label> Brightness threshold <input id="lightThreshold" type="number" min="0" max="0.99" step="0.05" value="0.75"></label><label> Strength <input id="flowStrength" type="number" min="0" max="1" step="0.05" value="0.8"></label><label> Common motion suppression <input id="flowCompensation" type="number" min="0" max="1" step="0.1" value="0"></label><label><input id="flowRotation" type="checkbox"> Include roll-like motion</label><label><input id="flowExpansion" type="checkbox"> Include radial expansion / pose perspective (experimental)</label><p>Screen-space motion; lens-corrected vectors. Optional translation and roll-like suppression; acceleration is uncompensated.</p>';el('perception').append(flowControls);
const settingsIds=['depthReproject','frameInterpolation','lensGrid','neckModel','overscan','trackDrift','optLGain','optLRed','optLGreen','optLBlue','optLCA','optLMargin','optRGain','optRRed','optRGreen','optRBlue','optRCA','optRMargin',"liveDepthStrength","liveDepthCutoff","liveDepth","liveDepthReverse","mixLocomotion","mixVertical","mixRetreat","mixCasting","mixAttack","mixEncounter","mixHealth","mixStamina","mixMagicka","mixHostile","mixThermal","mixMotion","mixApproach","mixAccel","mixCombat","flowMode","flowStrength","flowCompensation","flowRotation","lightThreshold","flowExpansion",...perceptionIds,"perceptionPreset",...names,...regionIds,...cameraIds,'preset','bitrate','fps','distortion','independentOptics','leftDistortion','rightDistortion','optics','quality','black','rtcMode','reconnect','ao','ssr','dof','flare','independent','gpu','adaptive','worldMode','worldRange','worldStrength','worldPlacement','worldDepth','worldTrails','predictionMs','signalMix','trackHz','trackSmooth','trackPredict','trackYaw','trackPitch','trackRoll','trackLimit','trackDead','rollReproject','shiftReproject','shiftYaw','shiftPitch','perspectiveReproject'];function snapshot(){return Object.fromEntries(settingsIds.map(id=>[id,el(id).type==='checkbox'?el(id).checked:el(id).value]));}function restore(obj){if(!obj||typeof obj!=='object'||Array.isArray(obj))throw Error('Invalid settings');for(let id of settingsIds){if(!Object.hasOwn(obj,id))continue;let x=el(id),v=obj[id];if(x.type==='checkbox'){if(typeof v==='boolean')x.checked=v;}else if(x.type==='number'){let n=Number(v);if(Number.isFinite(n)&&(x.min===''||n>=Number(x.min))&&(x.max===''||n<=Number(x.max)))x.value=n;}else if(typeof v==='string'&&Array.from(x.options).some(o=>o.value===v))x.value=v;}}
//)HTML",R"HTML(
try{restore(JSON.parse(localStorage.getItem('phonevr-v6')));}catch{};updateControls();document.addEventListener('change',()=>localStorage.setItem('phonevr-v6',JSON.stringify(snapshot())));el('exportProfile').onclick=()=>{let u=URL.createObjectURL(new Blob([JSON.stringify({schema:7,settings:snapshot()},null,2)],{type:'application/json'}));let a=document.createElement('a');a.href=u;a.download='phonevr-profile.json';a.click();setTimeout(()=>URL.revokeObjectURL(u),1000);};el('importProfile').onchange=async()=>{try{let f=el('importProfile').files[0];if(!f||f.size>65536)throw Error('Invalid file');let j=JSON.parse(await f.text());loadSettings(migrateProfile(j));updateControls();statusText('Imported');}catch(e){statusText(e.message);}};
function peerNeedsRecovery(state,since,now){return state==='failed'||state==='closed'||(state==='disconnected'&&since>0&&now-since>=3000);}
function pairRate(previous,current,dt){return previous&&previous.generation===current.generation&&Number.isFinite(dt)&&dt>0&&Number.isSafeInteger(current.sequence)&&current.sequence>=previous.sequence?(current.sequence-previous.sequence)*1000/dt:0;}
let recoveryAttempts=0;function recoveryDelay(attempt){return Math.min(30000,3000*2**Math.min(4,Math.max(0,attempt)));}
function metric(v,suffix){return Number.isFinite(v)?v.toFixed(1)+suffix:'n/a';}
function networkInterval(prev,owner,r){if(!prev||prev.owner!==owner||prev.report.id!==r.id)return null;let p=prev.report,dt=(r.timestamp-p.timestamp)/1000;if(!Number.isFinite(dt)||dt<=0||dt>10)return null;const delta=k=>Number.isFinite(r[k])&&Number.isFinite(p[k])&&r[k]>=p[k]?r[k]-p[k]:null;const ratio=(a,b,scale)=>a!==null&&b!==null&&b>0?a/b*scale:null;let bytes=delta('bytesReceived'),frames=delta('framesDecoded'),lost=delta('packetsLost'),received=delta('packetsReceived');return {kbps:ratio(bytes,dt,0.008),fps:ratio(frames,dt,1),drops:delta('framesDropped'),loss:lost!==null&&received!==null?ratio(lost,lost+received,100):null,decode:ratio(delta('totalDecodeTime'),frames,1000),buffer:ratio(delta('jitterBufferDelay'),delta('jitterBufferEmittedCount'),1000)};}
let diagnosticsBusy=false;let wanted=false,busy=false,lastSeq=null,lastTime=0,netPrev=null;const originalGo=go.onclick;go.onclick=async()=>{if(busy||active)return;wanted=true;busy=true;try{await originalGo();}catch(e){active=false;statusText(e.message);}finally{busy=false;}};setInterval(async()=>{if(diagnosticsBusy)return;diagnosticsBusy=true;try{let pingStart=performance.now(),r=await api('/status');if(!r.ok)throw Error('Offline');let j=await r.json(),now=performance.now(),rate=pairRate(lastSeq,j,now-lastTime);lastSeq={sequence:j.sequence,generation:j.generation};lastTime=now;el('diag').textContent=`GPU ${j.actualWidth} × ${j.actualHeight} | Bound depth ${j.depthWidth?`${j.depthWidth}×${j.depthHeight} DXGI ${j.depthFormat} / ${j.depthSamples}x`:"not observed"} | Raw depth ${j.depthValid?`${j.depthMin.toFixed(3)}–${j.depthMax.toFixed(3)} (${j.depthValid} samples)`:"unavailable"} | ${rate.toFixed(1)} stereo pairs/s | latest native pair age ${j.pairAgeMs>=0?j.pairAgeMs+" ms":"n/a"} | eye capture skew ${j.pairSkewMs>=0?j.pairSkewMs.toFixed(1)+" ms":"n/a"} | rejected pairs ${j.rejectedPairs??0} | stereo pose difference ${j.poseDeltaDeg>=0?j.poseDeltaDeg.toFixed(2)+"°":"n/a"} | HTTP RTT ${(now-pingStart).toFixed(0)} ms | ${j.independent?"Independent timing":"Desktop timing"} | target ${el('bitrate').value} kbps`;if(j.active){try{let m=await api('/frame-meta');if(m.ok){let f=await m.json();if(f.generation===j.generation&&Number.isFinite(f.processingMs))el('diag').textContent+=` | latest encode/send ${f.processingMs.toFixed(1)} ms | RTP ${f.rtpTimestamp}`;}}catch{}}if(pc){let timing=timingLabel(timingSample,performance.now());if(timing)el('diag').textContent+=' | '+timing;if(latencySamples.length&&clockSync)el('diag').textContent+=` | capture-to-display p50 ${percentile(latencySamples,.5).toFixed(0)} / p95 ${percentile(latencySamples,.95).toFixed(0)} ms (±${(clockSync.rtt/2).toFixed(1)})`;if(depthSyncStatus)el('diag').textContent+=' | depth '+depthSyncStatus;{const more=healthLabel();if(more)el('diag').textContent+=' | '+more;}if(presentationStats&&performance.now()-presentationStats.at<3000)el('diag').textContent+=` | browser ${presentationStats.fps.toFixed(1)} pairs/s | callback gaps ${presentationStats.gaps}`;el('diag').textContent+=` | ${window.phonevrMatchStatus||"No frame match"}`;try{const owner=pc;let stats=await owner.getStats();if(pc!==owner)return;for(const r of stats.values()){if(r.type!=='inbound-rtp'||(r.kind||r.mediaType)!=='video')continue;let prev=netPrev;netPrev={owner:pc,report:r};let d=networkInterval(prev,pc,r);if(d)el('diag').textContent+=` | received ${metric(d.kbps,' kbps')} | decoded ${metric(d.fps,' FPS')} | decoder drops ${metric(d.drops,'')} | packet loss ${metric(d.loss,'%')} | mean interval decode ${metric(d.decode,' ms')} | mean interval buffer ${metric(d.buffer,' ms')}`;}}catch{}}else netPrev=null;if(role==='headset'&&remoteMode===1&&wanted&&el('reconnect').checked&&!busy&&active&&!j.active&&j.actualWidth===Number(el('width').value)&&j.actualHeight===Number(el('height').value)){active=false;clearInterval(heartbeat);if(pc)pc.close();pc=null;go.onclick();}}catch{el('diag').textContent='Game offline';if(active&&el('reconnect').checked){active=false;clearInterval(heartbeat);if(pc)pc.close();pc=null;view.style.display='none';}}finally{diagnosticsBusy=false;}},2000);
function adaptiveDecision(old,r,rate,cap,good){
 cap=Math.max(500,Math.min(20000,Number(cap)||4000));rate=Math.max(500,Math.min(20000,rate));
 if(!old||old.id!==r.id||![old.received,old.lost,r.packetsReceived,r.packetsLost].every(Number.isFinite)||r.packetsReceived<old.received||r.packetsLost<old.lost)return {next:Math.min(rate,cap),good:0,reason:'Sampling'};
 const received=r.packetsReceived-old.received,lost=r.packetsLost-old.lost,loss=lost/Math.max(1,received+lost),jitter=Number.isFinite(r.jitter)?r.jitter:0;
 let factor=1,reason='Stable';
 if(received===0||loss>.08||jitter>.08){factor=.65;good=0;reason='Congestion or stall';}
 else if(loss>.03||jitter>.04){factor=.8;good=0;reason='Congestion';}
 else if(loss<.005&&jitter<.02){good++;if(good>=3){factor=1.08;good=0;reason='Recovery';}}
 else good=0;
 return {next:Math.max(500,Math.min(cap,Math.round(rate*factor))),good,reason};
}
el('streamPreset').onchange=()=>{const p={low:[1500,20],balanced:[4000,30],high:[9000,45]}[el('streamPreset').value];if(!p)return;el('bitrate').value=p[0];el('fps').value=p[1];el('adaptive').checked=true;el('adaptStatus').textContent='Preset selected; FPS applies on next stream start';el('bitrate').dispatchEvent(new Event('change',{bubbles:true}));};
function adaptiveFPS(rate,cap,reason){cap=Math.max(10,Math.min(60,Math.round(Number(cap)||30)));rate=Math.max(10,Math.min(cap,rate));return reason==='Manual'?cap:reason==='Congestion or stall'?Math.max(10,Math.floor(rate*.7)):reason==='Congestion'?Math.max(10,Math.floor(rate*.85)):reason==='Recovery'?Math.min(cap,rate+2):rate;}
// Optional receiver hint: browser may ignore it. Never queue frames ourselves.
function bufferTarget(previous,jitter,loss){if(!Number.isFinite(jitter)||jitter<0||!Number.isFinite(loss)||loss<0)return previous;const desired=Math.max(0,Math.min(80,Math.round(jitter*2000+(loss>.03?20:0))));return Math.max(0,Math.min(80,previous+Math.max(-5,Math.min(20,desired-previous))));}
function applyBufferHint(receiver,target){try{if(!receiver||!('jitterBufferTarget' in receiver))return false;receiver.jitterBufferTarget=target;return true;}catch{return false;}}
let bufferHint=0;
let adaptFPS=0;
let adaptPC=null,adaptLast=null,adaptRate=0,adaptGood=0,adaptBusy=false;
setInterval(async()=>{if(adaptBusy)return;if(!active||!pc){adaptPC=null;return;}const peer=pc;adaptBusy=true;try{
 if(adaptPC!==peer){adaptPC=peer;bufferHint=0;adaptFPS=Number(el('fps').value)||30;adaptLast=null;adaptGood=0;adaptRate=Number(el('bitrate').value)||4000;}
 const cap=Math.max(500,Math.min(20000,Number(el('bitrate').value)||4000));let decision={next:cap,good:0,reason:'Manual'};
 if(el('adaptive').checked){const stats=await peer.getStats();if(pc!==peer||!active)return;const r=Array.from(stats.values()).find(r=>r.type==='inbound-rtp'&&(r.kind||r.mediaType)==='video');if(!r)return;decision=adaptiveDecision(adaptLast,r,adaptRate,cap,adaptGood);adaptLast={id:r.id,lost:r.packetsLost,received:r.packetsReceived};adaptGood=decision.good;const receiver=peer.getReceivers().find(x=>x.track?.kind==='video');const old=bufferHint;bufferHint=bufferTarget(old,r.jitter,(decision.reason==='Congestion'||decision.reason==='Congestion or stall') ? .04 : 0);applyBufferHint(receiver,bufferHint);}else{adaptLast=null;adaptGood=0;const receiver=peer.getReceivers().find(x=>x.track?.kind==='video');try{if(receiver&&'jitterBufferTarget' in receiver)receiver.jitterBufferTarget=null;}catch{}bufferHint=0;}
 if(decision.next!==adaptRate&&pc===peer&&active){const res=await fetch('/bitrate?kbps='+decision.next+'&token='+encodeURIComponent(t),{method:'POST',signal:AbortSignal.timeout(3000)});if(pc!==peer||!active)return;if(res.ok)adaptRate=decision.next;else throw Error('Encoder rejected bitrate');}
//)HTML",R"HTML(
 const nextFPS=adaptiveFPS(adaptFPS,el('fps').value,decision.reason);if(nextFPS!==adaptFPS&&pc===peer&&active){await remotePost('/fps','&fps='+nextFPS);if(pc!==peer||!active)return;adaptFPS=nextFPS;}
 el('adaptStatus').textContent=decision.reason+' | '+adaptRate+' kbps | '+adaptFPS+' FPS cap';
 }catch{if(pc===peer)el('adaptStatus').textContent='Quality update unavailable';}finally{adaptBusy=false;}},4000);
let lastSensor=0,trackingOn=false,basePose=null,lastPose=null,poseBusy=false,lastPoseSend=0;
function orientationQuat(a,b,g,screen){const r=Math.PI/360;const q=(axis,v)=>[Math.cos(v*r),...axis.map(x=>x*Math.sin(v*r))];return qmul(qmul(qmul(q([0,0,1],a),q([1,0,0],b)),q([0,1,0],g)),q([0,0,1],-screen));}
function qmul(a,b){return [a[0]*b[0]-a[1]*b[1]-a[2]*b[2]-a[3]*b[3],a[0]*b[1]+a[1]*b[0]+a[2]*b[3]-a[3]*b[2],a[0]*b[2]-a[1]*b[3]+a[2]*b[0]+a[3]*b[1],a[0]*b[3]+a[1]*b[2]-a[2]*b[1]+a[3]*b[0]];}
function qnorm(q){let n=Math.hypot(...q);return n>1e-9?q.map(x=>x/n):[1,0,0,0];}
function qinv(q){return [q[0],-q[1],-q[2],-q[3]];}
function qlog(q){q=qnorm(q);if(q[0]<0)q=q.map(x=>-x);let n=Math.hypot(...q.slice(1));return n<1e-9?[0,0,0]:q.slice(1).map(x=>x*2*Math.atan2(n,q[0])/n);}
function qexp(v){let n=Math.hypot(...v);return n<1e-9?[1,0,0,0]:[Math.cos(n/2),...v.map(x=>x*Math.sin(n/2)/n)];}
function angularVelocity(previous,next,dt,old){if(!previous||!next||!Number.isFinite(dt)||dt<4||dt>150)return null;let v=qlog(qmul(qinv(previous),next)).map(x=>x/dt);if(!v.every(Number.isFinite)||Math.hypot(...v)>.015)return null;if(!old)return v;let a=1-Math.exp(-dt/35);if(v.reduce((sum,x,i)=>sum+x*old[i],0)<=0)return v;return v.map((x,i)=>old[i]+a*(x-old[i]));}
function predictPose(q,velocity,horizon){if(!velocity||!velocity.every(Number.isFinite)||!Number.isFinite(horizon)||horizon<=0)return q;let v=velocity.map(x=>x*Math.min(100,horizon)),n=Math.hypot(...v),cap=Math.PI/12;if(n>cap)v=v.map(x=>x*cap/n);return qnorm(qmul(q,qexp(v)));}
function tunePose(raw,previous,dt,age,c){let q=qnorm(raw);let velocity=c.velocity===undefined?angularVelocity(previous,q,dt,null):c.velocity;q=predictPose(q,velocity,Math.min(50,Math.max(0,age))+c.predict);let v=qlog(q).map((x,i)=>x*c.gain[i]);let n=Math.hypot(...v),rad=Math.PI/180;if(n<=c.dead*rad)return [1,0,0,0];if(n>c.limit*rad)v=v.map(x=>x*c.limit*rad/n);return qexp(v);}
function smoothPose(prev,next,dt,ms){if(!prev||ms<=0||dt>250)return next;return qnorm(qmul(prev,qexp(qlog(qmul(qinv(prev),next)).map(x=>x*(1-Math.exp(-dt/ms))))));}
let priorSensor=null,priorTime=0,filteredPose=null,filteredAt=0,angularRate=null,lastScreenAngle=null;
function resetTracking(){angularRate=null;lastScreenAngle=null;priorSensor=null;priorTime=0;filteredPose=null;filteredAt=0;lastPoseSend=0;}
function sensorDiscontinuity(previous,next,dt){return !!previous&&(!Number.isFinite(dt)||dt>250||dt<0||(dt>=4&&Math.hypot(...qlog(qmul(qinv(previous),next)))>Math.max(.35,dt*.015)));}
function sensor(e){if(![e.alpha,e.beta,e.gamma].every(Number.isFinite))return;let angle=screen.orientation?.angle??window.orientation??0,now=performance.now(),next=orientationQuat(e.alpha,e.beta,e.gamma,angle);if(lastScreenAngle!==null&&angle!==lastScreenAngle){resetTracking();basePose=next;lastPose=null;}if(sensorDiscontinuity(lastPose,next,now-lastSensor)){if(basePose&&lastPose)basePose=qnorm(qmul(next,qinv(qmul(qinv(basePose),lastPose))));resetTracking();lastPose=null;}lastScreenAngle=angle;priorSensor=lastPose;priorTime=lastSensor;lastSensor=now;lastPose=next;angularRate=angularVelocity(priorSensor,lastPose,lastSensor-priorTime,angularRate);if(!basePose)basePose=lastPose;el('trackingStatus').textContent='Sensor active';}
el('tracking').onclick=async()=>{if(trackingOn){trackingOn=false;basePose=null;resetTracking();window.removeEventListener('deviceorientation',sensor);el('trackingStatus').textContent='Disabled';return;}try{if(!isSecureContext)throw Error('HTTPS required for motion sensors');if(!window.DeviceOrientationEvent)throw Error('No orientation sensor');if(typeof DeviceOrientationEvent.requestPermission==='function'&&await DeviceOrientationEvent.requestPermission()!=='granted')throw Error('Permission denied');trackingOn=true;basePose=null;lastPose=null;resetTracking();window.addEventListener('deviceorientation',sensor);el('trackingStatus').textContent='Waiting for sensor';}catch(e){el('trackingStatus').textContent=e.message;}};
el('recenter').onclick=()=>{basePose=lastPose;resetTracking();lastPose=null;};
function trackValue(id,fallback,min,max){let n=Number(el(id).value);return Number.isFinite(n)?Math.max(min,Math.min(max,n)):fallback;}
setInterval(async()=>{let now=performance.now(),age=now-lastSensor;if(!trackingOn||!active||!basePose||!lastPose||poseBusy||document.hidden||age>250){if(age>250||document.hidden){filteredPose=null;priorSensor=null;angularRate=null;}return;}if(now-lastPoseSend<1000/trackValue('trackHz',50,20,60))return;if(!axesBusy&&!xrSession)basePose=driftStep(basePose,lastPose,trackValue('trackDrift',0,0,60),angularRate,now-lastPoseSend);let inv=qinv(basePose),axes=xrSession?identityAxes:trackAxes,raw=remapPose(qmul(inv,lastPose),axes),prev=priorSensor?remapPose(qmul(inv,priorSensor),axes):null;let q=tunePose(raw,prev,lastSensor-priorTime,Math.min(age,50),{velocity:angularRate&&remapVector(angularRate,axes),predict:trackValue('trackPredict',20,0,80),gain:['trackPitch','trackYaw','trackRoll'].map(id=>trackValue(id,100,0,200)/100),dead:trackValue('trackDead',0,0,10),limit:trackValue('trackLimit',180,10,180)});q=smoothPose(filteredPose,q,now-filteredAt,trackValue('trackSmooth',25,0,200));filteredPose=q;filteredAt=now;lastPoseSend=now;const position=headPosition(q);if(socketPose(q,position)){el('trackingStatus').textContent=`Sensor age ${age.toFixed(0)} ms | control socket`+(clockSync?` RTT ${clockSync.rtt.toFixed(0)} ms`:'');return;}poseBusy=true;try{let r=await fetch('/pose?'+[...q,...(position||[])].map((v,i)=>(i<4?'q'+i:'p'+(i-4))+'='+Math.round((Math.max(-1,Math.min(1,v))+1)*100000)).join('&')+'&token='+encodeURIComponent(t),{method:'POST',signal:AbortSignal.timeout(700)});if(r.ok)el('trackingStatus').textContent=`Sensor age ${age.toFixed(0)} ms | pose HTTP RTT ${(performance.now()-now).toFixed(0)} ms`;}catch{}finally{poseBusy=false;}},8);
el('restartPlan').onclick=()=>{let a=values(),u=URL.createObjectURL(new Blob([JSON.stringify({schema:2,renderWidth:a[0],renderHeight:a[1]},null,2)],{type:'application/json'}));let l=document.createElement('a');l.href=u;l.download='phonevr-resolution.json';l.click();setTimeout(()=>URL.revokeObjectURL(u),1000);};
let worldActors=[],worldLights=[],worldProjectiles=[],worldAt=0,worldBusy=false,worldMatrices=[],worldConditions=null;
const heatHistory=new Map();
function updateHeat(history,actors,now){
 const next=new Map();
 for(const a of actors.slice(0,64)){
  if(!a||!Number.isInteger(a.id)||a.id<=0)continue;
  const speed=a.tracked===true&&Number.isFinite(a.speed)?Math.max(0,Math.min(1,a.speed/350)):0;
  const effort=Number.isFinite(a.stamina)&&a.stamina>=0&&a.stamina<=1?1-a.stamina:0;
  const target=.25+.75*Math.max(speed,effort,a.attack===1?.8:0);
  const old=history.get(a.id),dt=old?(now-old.at)/1000:0;
  const heat=old&&dt>0&&dt<=.75?old.heat+(target-old.heat)*(1-Math.exp(-dt/(target>old.heat?.6:4))):target;
  next.set(a.id,{heat,at:now});a.simulatedHeat=heat;
 }
 history.clear();for(const [id,value] of next)history.set(id,value);
}
function thermalPersistenceSignal(a){const h=a?.simulatedHeat;if(!Number.isFinite(h)||h<0||h>1)return [0,'#fff'];return [h,`hsl(${Math.round(45*(1-h))},100%,${Math.round(45+30*h)}%)`];}
function lightSourceSignal(a){return a?.light===true&&Number.isFinite(a.distance)&&a.distance>=0&&a.distance<=4096?[Math.max(.15,1/(1+(a.distance/1024)**2)),'#ffe59a']:[0,'#fff'];}
function lightMode(mode){return ['lightSources','lightBearing','lightProximity','lightAim'].includes(mode);}
function directionalLightSignal(a,mode){let [weight,color]=lightSourceSignal(a);if(!weight)return [0,color];if(mode==='lightAim')return lightAimSignal(a);if(mode==='lightProximity'&&a.radius>0)return [lightBrightness(a)??0,Array.isArray(a.rgb)&&a.rgb.length===3&&a.rgb.every(v=>Number.isInteger(v)&&v>=0&&v<=255)?'#'+a.rgb.map(v=>v.toString(16).padStart(2,'0')).join(''):'#ffcc66'];if(mode==='lightProximity')return [1/(1+(a.distance/512)**2),'#ffcc66'];if(![a.right,a.forward].every(Number.isFinite)||Math.hypot(a.right,a.forward)<1)return [0,color];let angle=Math.atan2(a.right,a.forward);let hue=Math.round((angle*180/Math.PI+360)%360);return [weight,`hsl(${hue},90%,65%)`];}
// Spotlights only: bright when its cone reaches the player, dim blue when it points elsewhere.
function lightAimSignal(a){if(!Number.isFinite(a?.aim)||Math.abs(a.aim)>1||!(a.fov>0&&a.fov<=360))return [0,'#fff'];const inside=Math.acos(a.aim)*180/Math.PI<=a.fov/2;return inside?[.6+.4*a.aim*a.aim,'#fff2a0']:[.25,'#6688cc'];}
function projectileMode(mode){return mode==='projectiles'||mode==='projectileDanger';}
function projectileSignal(a,mode){if(a?.projectile!==true||a.tracked!==true||!Number.isFinite(a.speed)||a.speed<=1)return [0,'#fff'];if(mode==='projectileDanger')return [Number.isFinite(a.risk)?Math.max(0,Math.min(1,a.risk)):0,'#ff5533'];return [Math.min(1,a.speed/1200),a.approach>0?'#ff9955':'#55ddff'];}
//)HTML",R"HTML(
function environmentMode(mode){return mode==='environment'||mode==='context'||mode==='auto';}
function worldObjects(mode){if(['traps','soundEvents','scentTrail','heatTrail'].includes(mode))return extraObjects(mode);if(environmentMode(mode))return [...worldActors,...worldLights,...worldProjectiles];return projectileMode(mode)?worldProjectiles:lightMode(mode)?worldLights:worldActors;}
function conditionLabel(mode,conditions){
 if(mode==='weather'){
  switch(conditions?.weather){
   case 'rain': return 'Weather: Rain';
   case 'snow': return 'Weather: Snow';
   case 'rain-snow': return 'Weather: Rain and snow';
   case 'cloudy': return 'Weather: Cloudy';
   case 'clear': return 'Weather: Clear';
   default: return '';
  }
 }
 if(mode==='sunDirection')return sunLabel(conditions?.sun);
 if(mode==='material')return materialLabel(conditions?.material);
 if(mode!=='gameTime')return '';
 const hour=conditions?.gameHour;
 if(!Number.isFinite(hour)||hour<0||hour>=24)return '';
 const minutes=Math.floor(hour*60),phase=hour<5||hour>=20?'Night':hour<7?'Dawn':hour<18?'Day':'Dusk';
 return `${String(Math.floor(minutes/60)).padStart(2,'0')}:${String(minutes%60).padStart(2,'0')} · ${phase} (game time)`;
}
function conditionMode(mode){return mode==='weather'||mode==='gameTime'||mode==='material'||mode==='sunDirection';}
setInterval(async()=>{if(!active||el('worldMode').value==='off'&&!objectMaskMode(el('liveDepth').value)){heatHistory.clear();worldActors=[];worldLights=[];worldProjectiles=[];worldConditions=null;worldAt=0;return;}if(worldBusy)return;worldBusy=true;try{let r=await fetch('/world?token='+encodeURIComponent(t)+'&lights='+((lightMode(el('worldMode').value)||environmentMode(el('worldMode').value))?1:0)+'&detail='+Number(detailModes.includes(el('worldMode').value)||objectMaskMode(el('liveDepth').value)||occlusionEnabled())+'&projectiles='+((projectileMode(el('worldMode').value)||environmentMode(el('worldMode').value))?1:0),{cache:'no-store',signal:AbortSignal.timeout(600)});if(!r.ok)throw Error('world unavailable');let j=await r.json();worldActors=Array.isArray(j.actors)?j.actors.slice(0,64):[];worldLights=Array.isArray(j.lights)?j.lights.slice(0,64):[];worldProjectiles=Array.isArray(j.projectiles)?j.projectiles.slice(0,64):[];worldMatrices=Array.isArray(j.matrices)?j.matrices:[];worldConditions={weather:j.weather,gameHour:j.gameHour,material:j.material,sun:j.sun,interior:j.interior,combat:j.playerCombat};worldTraps=Array.isArray(j.traps)?j.traps.slice(0,64):[];worldSounds=Array.isArray(j.sounds)?j.sounds.slice(0,32):[];worldPlayer=Array.isArray(j.player)?j.player:null;worldAt=performance.now();if(el('worldMode').value==='auto')updateAutoMode(worldConditions,worldActors,worldAt);if(['scentTrail','heatTrail'].includes(el('worldMode').value))updateTrails(actorTrails,worldActors,worldAt);else actorTrails.clear();if(el('worldMode').value==='thermalPersistence')updateHeat(heatHistory,worldActors,worldAt);else heatHistory.clear();const mode=el('worldMode').value;el('worldStatus').textContent=conditionMode(mode)?conditionLabel(mode,worldConditions)||'Game signal unavailable':environmentMode(mode)?(mode==='auto'?autoMode+': ':'')+`${worldActors.length} actors / ${worldLights.length} lights / ${worldProjectiles.length} projectiles`:projectileMode(el('worldMode').value)?worldProjectiles.length+' nearby projectile references':lightMode(el('worldMode').value)?worldLights.length+' nearby light references':worldObjects(mode).length+(extraObjects(mode)?' nearby signals':' nearby actors');}catch{heatHistory.clear();worldActors=[];worldLights=[];worldProjectiles=[];worldConditions=null;worldAt=0;if(conditionMode(el('worldMode').value))el('worldStatus').textContent='Game signal unavailable';}finally{worldBusy=false;}},150);
function blendSignals(weights){let total=0,rgb=[0,0,0],remaining=1;for(let [weight,color] of weights){let w=Number.isFinite(weight)?Math.max(0,Math.min(1,weight)):0;if(!w||!/^#[0-9a-f]{6}$/i.test(color))continue;total+=w;remaining*=1-w;for(let i=0;i<3;i++)rgb[i]+=w*parseInt(color.slice(1+i*2,3+i*2),16);}return total?[1-remaining,'#'+rgb.map(v=>Math.round(v/total).toString(16).padStart(2,'0')).join('')]:[0,'#ffffff'];}
function resourceSignal(value,depletion){return Number.isFinite(value)&&value>=0&&value<=1?(depletion?1-value:value):0;}
function movementSignal(a,mode){if(a.tracked!==true)return 0;let clamp=v=>Number.isFinite(v)?Math.max(0,Math.min(1,v)):0;if(mode==='locomotion')return clamp(Math.hypot(a.vx,a.vy)/300);if(mode==='vertical')return clamp(Math.abs(a.vz)/200);if(mode==='retreat')return clamp(-a.approach/300);return 0;}
function creatureSignal(a,mode){
 if(mode==='raceSignature'){if(!Number.isInteger(a.raceId)||a.raceId<=0||a.raceId>4294967295)return [0,'#ffffff'];let h=Math.imul(a.raceId,2654435761)>>>0;return [.85,'#'+[0,8,16].map(k=>(80+((h>>>k)&127)).toString(16).padStart(2,'0')).join('')];}
 if(mode==='gait'&&typeof a.state==='string'){const gait=nativeGait(a);if(gait)return gait;}
 if(a.tracked!==true||![a.vx,a.vy,a.vz].every(Number.isFinite))return [0,'#ffffff'];
 let speed=Math.hypot(a.vx,a.vy),vertical=Math.abs(a.vz);
 if(mode==='turning')return [speed>20&&Number.isFinite(a.turn)&&a.turn>=0?Math.min(1,a.turn/Math.PI):0,'#ffcc55'];
 if(vertical>100&&vertical>speed*.6)return [Math.min(1,vertical/300),'#aa88ff'];
 if(speed<20)return [.2,'#777777'];
 if(speed<150)return [Math.min(1,speed/150),'#55ddaa'];
 return [Math.min(1,speed/400),'#ff9955'];
}
function behaviorSignal(a,mode){const clamp=x=>Number.isFinite(x)?Math.max(0,Math.min(1,x)):0;const speed=a.tracked===true?clamp(Math.hypot(a.vx,a.vy)/300):0,burst=a.tracked===true?clamp(a.acceleration/600):0,effort=Number.isFinite(a.stamina)&&a.stamina>=0&&a.stamina<=1?1-a.stamina:0;if(mode==='exertion')return [Math.max(speed*.6,burst*.8,effort),'#b5ef55'];if(mode==='readiness')return [a.attack===1||a.casting===1?1:a.combat===true?.65:a.hostile===true?.25:0,'#ff6655'];if(a.attack===1)return [1,'#ff2277'];if(a.casting===1)return [1,'#aa77ff'];if(a.combat===true)return [Math.max(.5,speed),'#ff6655'];if(burst>.5)return [burst,'#ffdd88'];return [speed,'#66ffbb'];}
function intentSignal(a,mode){
 let facing=Number.isFinite(a.facing)?Math.max(0,Math.min(1,a.facing)):0;
 if(mode==='attention')return (Number.isFinite(a.detection)?detectionSignal(a.detection):null)||[facing,'#88ddff'];
 if(a.hostile!==true)return [0,'#ffffff'];
 if(a.attack===1)return [1,'#ff3355'];
 if(a.casting===1)return [.95,'#bb77ff'];
 if(a.targetsPlayer===true)return [.9,'#ff6644'];
 let approach=a.tracked&&Number.isFinite(a.approach)?Math.max(0,Math.min(1,a.approach/300)):0;
 return [Math.max(a.combat===true?.35:0,approach*facing*.8),'#ff9955'];
}
function sensorySignal(a,mode){if(!a||!Number.isFinite(a.distance)||a.distance<0||a.distance>4096)return [0,'#fff'];if(mode==='scentProximity')return [1/(1+(a.distance/700)**2),'#77dd99'];if(a.tracked!==true||!Number.isFinite(a.speed)||a.speed<0)return [0,'#fff'];return [Math.min(1,a.speed/350)/(1+(a.distance/1000)**2),'#66ccff'];}
function environmentSignal(a,mode){
 if(!a||!Number.isFinite(a.distance)||a.distance<0||a.distance>4096)return [0,'#ffffff'];
 if(a.projectile===true)return projectileSignal(a,'projectileDanger');
 if(a.light===true){let [w,c]=directionalLightSignal(a,'lightProximity');return [w*(mode==='context'?.25:.7),c];}
 let [threat,color]=intentSignal(a,'intent');
 if(threat>0)return [threat,color];
 let [motion,mc]=sensorySignal(a,'movementSound');
 let [scent,sc]=sensorySignal(a,'scentProximity');
 return blendSignals([[motion*(mode==='context'?.35:1),mc],[scent*(mode==='context'?.12:.45),sc]]);
}
function worldSignal(actor,mode){if(environmentMode(mode))return environmentSignal(actor,mode);if(mode==='thermalPersistence')return thermalPersistenceSignal(actor);if(mode==='movementSound'||mode==='scentProximity')return sensorySignal(actor,mode);if(mode==='attention'||mode==='intent')return intentSignal(actor,mode);if(["raceSignature","gait","turning"].includes(mode))return creatureSignal(actor,mode);if(["behavior","exertion","readiness"].includes(mode))return behaviorSignal(actor,mode);if(projectileMode(mode))return projectileSignal(actor,mode);if(mode==='lightSources')return lightSourceSignal(actor);if(lightMode(mode))return directionalLightSignal(actor,mode);let speed=Math.min(1,Math.max(0,actor.speed/300)),approach=Math.min(1,Math.max(0,actor.approach/300)),accel=Math.min(1,Math.abs(actor.acceleration)/600);switch(mode){case 'locomotion':return [movementSignal(actor,mode),'#66ffbb'];case 'vertical':return [movementSignal(actor,mode),'#ffdd88'];case 'retreat':return [movementSignal(actor,mode),'#7799ff'];case 'thermal':return [1,'#ffb347'];case 'motion':return [actor.tracked?speed:0,'#55dfff'];case 'approach':return [actor.tracked?approach:0,'#ff8855'];case 'combat':return [actor.combat?1:0,'#ff5555'];case 'acceleration':return [actor.tracked?accel:0,'#d699ff'];case 'hostility':return [actor.hostile===true?1:0,'#ff3344'];case 'threat':return [actor.hostile===true&&actor.tracked?approach:0,'#ff3344'];case 'health':return [resourceSignal(actor.health,true),'#ff6688'];case 'stamina':return [resourceSignal(actor.stamina,true),'#b5ef55'];case 'magicka':return [resourceSignal(actor.magicka,false),'#6688ff'];case 'casting':return [actor.casting===1?1:0,'#aa77ff'];case 'attack':return [actor.attack===1?1:0,'#ff2277'];case 'encounter':return [actor.hostile===true?resourceSignal(actor.encounter,false):0,'#ffcc22'];case 'combined':{let weights=[[mixWeight('mixThermal'),'#ffb347'],[(actor.tracked?speed:0)*signalMix()*mixWeight('mixMotion'),'#55dfff'],[(actor.tracked?approach:0)*signalMix()*mixWeight('mixApproach'),'#ff8855'],[(actor.tracked?accel:0)*mixWeight('mixAccel'),'#d699ff'],[actor.combat?mixWeight('mixCombat'):0,'#ff5555']];weights.push([actor.hostile===true?mixWeight('mixHostile'):0,'#ff3344']);weights.push([resourceSignal(actor.health,true)*mixWeight('mixHealth'),'#ff6688'],[resourceSignal(actor.stamina,true)*mixWeight('mixStamina'),'#b5ef55'],[resourceSignal(actor.magicka,false)*mixWeight('mixMagicka'),'#6688ff']);weights.push([actor.attack===1?mixWeight('mixAttack'):0,'#ff2277'],[actor.hostile===true?resourceSignal(actor.encounter,false)*mixWeight('mixEncounter'):0,'#ffcc22']);weights.push([actor.casting===1?mixWeight('mixCasting'):0,'#aa77ff']);weights.push([movementSignal(actor,'locomotion')*mixWeight('mixLocomotion'),'#66ffbb'],[movementSignal(actor,'vertical')*mixWeight('mixVertical'),'#ffdd88'],[movementSignal(actor,'retreat')*mixWeight('mixRetreat'),'#7799ff']);return blendSignals(weights);}default:return [0,'#fff'];}}
//)HTML",R"HTML(
function projectActor(actor,m){if(!Array.isArray(m)||m.length!==16||!m.every(Number.isFinite)||![actor.x,actor.y,actor.z].every(Number.isFinite))return null;let v=[actor.x,actor.y,actor.z,1],p=[0,0,0,0];for(let j=0;j<4;j++)for(let i=0;i<4;i++)p[j]+=v[i]*m[i*4+j];if(p[3]<=1e-5)return null;let [x,y,z]=p.slice(0,3).map(n=>n/p[3]);if(Math.abs(x)>1||Math.abs(y)>1||z<0||z>1)return null;return [(x+1)/2,(1-y)/2,z];}
function spatialStyle(distance,range,mode){if(!Number.isFinite(distance)||distance<0||!Number.isFinite(range)||range<=0||distance>range)return null;let d=distance/range;return {radius:mode==='size'?4+16*(1-d):8,alpha:mode==='fade'?1-.85*d:1,rings:mode==='rings'?Math.max(1,Math.ceil(4*(1-d))):1,label:mode==='label'?Math.round(distance)+' u':'',color:mode==='color'?`hsl(${240*d},90%,65%)`:null};}
function spatialActors(actors,range){return actors.filter(a=>a&&Number.isFinite(a.distance)&&a.distance>=0&&a.distance<=range).sort((a,b)=>b.distance-a.distance);}
function depthOccluded(p,entry,now,reverse){if(!entry||!Number.isFinite(entry.at)||!Number.isFinite(entry.age)||now-entry.at+entry.age>250||now<entry.at||!p||!p.every(Number.isFinite)||p.some(v=>v<0||v>1))return false;let n=entry.side;if(![32,64,128].includes(n)||entry.samples.length!==n*n)return false;let x=Math.min(n-1,Math.floor(p[0]*n)),y=Math.min(n-1,Math.floor(p[1]*n));let z=reverse?1-p[2]:p[2];for(let j=Math.max(0,y-1);j<=Math.min(n-1,y+1);j++)for(let i=Math.max(0,x-1);i<=Math.min(n-1,x+1);i++){let raw=entry.samples[j*n+i];if(!Number.isFinite(raw)||raw<0||raw>=65535)return false;let d=reverse?1-raw/65534:raw/65534;if(z<=d+.002)return false;}return true;}
function occlusionEnabled(){const mode=el('worldMode').value;return el('worldPlacement').value==='occluded'&&mode!=='off'&&!conditionMode(mode);}
// Cull overlay primitives only; retain full-eye perception history.
function visiblePrimitive(x,y,w,h,pad=0){return [x,y,w,h,pad].every(Number.isFinite)&&w>0&&h>0&&pad>=0&&x>=-pad&&y>=-pad&&x<=w+pad&&y<=h+pad;}
function drawProjected(c,a,mode,range,strength){for(let e=0;e<2;e++){let w=Math.min(a[0],Math.max(1,Number(el(regionIds[e*2]).value)||a[0])),h=Math.min(a[1],Math.max(1,Number(el(regionIds[e*2+1]).value)||a[1])),x=a[2+e*2],y=a[3+e*2];c.save();c.beginPath();c.rect(x,y,w,h);c.clip();for(let actor of spatialActors(worldObjects(mode),range)){let p=projectActor(actor,worldMatrices[e]);if(!p)continue;if(occlusionEnabled()&&depthOccluded(p,liveDepthCache[e],performance.now(),el("liveDepthReverse").checked)&&!actorVisible(liveDepthCache[e],sourceActor(actor),el("liveDepthReverse").checked))continue;let [weight,color]=signalFor(actor,mode);if(!(weight>0))continue;let px=x+(p[0]-.5)*a[0]*overscanScale()+w/2,py=y+(p[1]-.5)*a[1]*overscanScale()+h/2,d=Math.max(0,Math.min(1,actor.distance/range)),depth=el('worldDepth').value;let mapped=lensPoint(px-x,py-y,w,h,lensK(e));if(!mapped)continue;px=x+mapped[0];py=y+mapped[1];let style=spatialStyle(actor.distance,range,depth);if(!style)continue;let r=style.radius;if(!el('worldTrails').checked&&!visiblePrimitive(px-x,py-y,w,h,Math.max(80,r+style.rings*4+16)))continue;if(style.color)color=style.color;c.globalAlpha=strength*weight*style.alpha;c.strokeStyle=color;c.lineWidth=2;for(let ring=0;ring<style.rings;ring++){c.beginPath();c.arc(px,py,r+ring*4,0,Math.PI*2);c.stroke();}if(style.label){c.fillStyle=color;c.font='12px sans-serif';c.textAlign='center';c.fillText(style.label,px,py+r+14);}if(el('worldTrails').checked&&actor.tracked&&[actor.vx,actor.vy,actor.vz].every(Number.isFinite)){const steps=occlusionEnabled()?8:1;let from=[px,py];for(let k=1;k<=steps;k++){const s=predictionSeconds()*k/steps,future=projectActor({x:actor.x+s*actor.vx,y:actor.y+s*actor.vy,z:actor.z+s*actor.vz},worldMatrices[e]);const end=future&&lensPoint((future[0]-.5)*a[0]*overscanScale()+w/2,(future[1]-.5)*a[1]*overscanScale()+h/2,w,h,lensK(e));if(!end){from=null;continue;}const to=[x+end[0],y+end[1]];if(from&&!(occlusionEnabled()&&depthOccluded(future,liveDepthCache[e],performance.now(),el("liveDepthReverse").checked))){c.beginPath();c.moveTo(...from);c.lineTo(...to);c.stroke();}from=to;}}}c.restore();}}
function drawConditions(c,a,label,strength){
 if(!label)return;
 for(let eye=0;eye<2;eye++){
  const w=Math.min(a[0],Math.max(1,Number(el(regionIds[eye*2]).value)||a[0])),h=Math.min(a[1],Math.max(1,Number(el(regionIds[eye*2+1]).value)||a[1]));
  const x=a[2+eye*2],y=a[3+eye*2],size=Math.max(12,Math.min(w,h)*.04);
  c.save();c.beginPath();c.rect(x,y,w,h);c.clip();c.globalAlpha=strength;
  c.font=size+'px sans-serif';c.textAlign='center';c.textBaseline='middle';
  c.lineWidth=3;c.strokeStyle='#000';c.fillStyle='#fff';
  const center=x+w*.5,top=y+h*.18;
  c.strokeText(label,center,top,w*.9);c.fillText(label,center,top,w*.9);c.restore();
 }
}
function drawWorld(c,a){let mode=worldModeNow();if(mode==='off'||performance.now()-worldAt>750)return;let range=Math.max(256,Math.min(4096,Number(el('worldRange').value)||2048)),strength=Math.max(0,Math.min(1,Number(el('worldStrength').value)||0));if(!strength)return;if(conditionMode(mode)){drawConditions(c,a,conditionLabel(mode,worldConditions),strength);return;}if(el("worldPlacement").value!=="radar"){drawProjected(c,a,mode,range,strength);return;}for(let e=0;e<2;e++){let w=Math.min(a[0],Math.max(1,Number(el(regionIds[e*2]).value)||a[0])),h=Math.min(a[1],Math.max(1,Number(el(regionIds[e*2+1]).value)||a[1])),x=a[2+e*2],y=a[3+e*2],radius=Math.min(w,h)*.15,cx=x+w*.5,cy=y+h*.78;c.save();c.beginPath();c.rect(x,y,w,h);c.clip();c.globalAlpha=strength;c.fillStyle='#0009';c.beginPath();c.arc(cx,cy,radius,0,Math.PI*2);c.fill();c.strokeStyle='#ffffff88';c.stroke();c.fillStyle='#fff';c.font=Math.max(10,radius*.12)+'px sans-serif';c.textAlign='center';c.fillText('PLAYER RELATIVE',cx,cy+radius+12);c.fillRect(cx-2,cy-2,4,4);for(let actor of worldObjects(mode)){if(![actor.right,actor.forward,actor.distance,actor.speed,actor.approach,actor.acceleration].every(Number.isFinite)||actor.distance>range)continue;let [weight,color]=signalFor(actor,mode);if(!(weight>0))continue;c.globalAlpha=strength*weight;c.fillStyle=color;c.beginPath();c.arc(cx+actor.right/range*radius,cy-actor.forward/range*radius,Math.max(2,radius*.055),0,Math.PI*2);c.fill();}c.restore();}}

function predictionSeconds(){return Math.max(0,Math.min(1000,Number(el('predictionMs').value)||0))/1000;}
function mixWeight(id){return Math.max(0,Math.min(1,Number(el(id).value)||0));}
function signalMix(){return Math.max(0,Math.min(1,Number(el('signalMix').value)||0));}
const profileKey='phonevr-device-profiles-v1';
function readDevices(){try{const x=JSON.parse(localStorage.getItem(profileKey));return Array.isArray(x)?x.filter(p=>p&&typeof p.name==='string'&&p.settings&&typeof p.settings==='object').slice(0,32):[];}catch{return [];}}
function refreshDevices(){el('deviceList').replaceChildren(...readDevices().map(p=>new Option(p.name,p.name)));}
function backupSettings(){localStorage.setItem('phonevr-recovery',JSON.stringify(snapshot()));}
function validateSettings(settings){if(!settings||typeof settings!=='object'||Array.isArray(settings))throw Error('Invalid profile');let count=0;for(let id of settingsIds){if(!Object.hasOwn(settings,id))continue;count++;let x=el(id),v=settings[id];if(x.type==='checkbox'){if(typeof v!=='boolean')throw Error('Invalid '+id);}else if(x.type==='number'){let n=Number(v);if((typeof v!=='number'&&typeof v!=='string')||String(v).trim()===''||!Number.isFinite(n)||(x.min!==''&&n<Number(x.min))||(x.max!==''&&n>Number(x.max)))throw Error('Invalid '+id);}else if(typeof v!=='string'||!Array.from(x.options).some(o=>o.value===v))throw Error('Invalid '+id);}if(!count)throw Error('Empty profile');}
function migrateProfile(j){if(!j||typeof j!=='object'||![6,7].includes(j.schema))throw Error('Unknown schema');validateSettings(j.settings);return j.settings;}
function loadSettings(settings){validateSettings(settings);backupSettings();restore(settings);resetPerception();updateControls();document.dispatchEvent(new Event('change'));}
el('deviceSave').onclick=()=>{try{let name=el('deviceName').value.trim();if(!name||name.length>64)throw Error('Enter a profile name');let profiles=readDevices().filter(p=>p.name!==name);if(profiles.length>=32)throw Error('Maximum 32 profiles');profiles.push({name,settings:snapshot()});localStorage.setItem(profileKey,JSON.stringify(profiles));refreshDevices();el('deviceList').value=name;statusText('Profile saved');}catch(e){statusText(e.message);}};
el('deviceLoad').onclick=()=>{try{let p=readDevices().find(p=>p.name===el('deviceList').value);if(p)loadSettings(p.settings);}catch(e){statusText(e.message);}};
el('deviceDelete').onclick=()=>{if(confirm('Delete selected device profile?')){localStorage.setItem(profileKey,JSON.stringify(readDevices().filter(p=>p.name!==el('deviceList').value)));refreshDevices();}};
el('recoverProfile').onclick=()=>{try{let p=JSON.parse(localStorage.getItem('phonevr-recovery'));if(p)loadSettings(p);}catch(e){statusText(e.message);}};
//)HTML",R"HTML(
el('centerRegions').onclick=()=>{let W=Math.round(innerWidth*devicePixelRatio),H=Math.round(innerHeight*devicePixelRatio);for(let e=0;e<2;e++){let w=Number(el(regionIds[e*2]).value),h=Number(el(regionIds[e*2+1]).value);if(w>Math.floor(W/2)||h>H||w<64||h<64){statusText('Lens regions must fit the landscape viewport');return;}}backupSettings();for(let e=0;e<2;e++){el(names[2+2*e]).value=Math.floor(e*W/2+(W/2-Number(el(regionIds[e*2]).value))/2);el(names[3+2*e]).value=Math.floor((H-Number(el(regionIds[e*2+1]).value))/2);}document.dispatchEvent(new Event('change'));cal.onclick();};
for(const [name,overrides] of Object.entries({bat:{gain:2.4,color:'mono',motion:.8,static:.3},fox:{gain:1.5,color:'dichromatic',motion:.7,peripheral:.6},insect:{motion:1,static:.15,peripheral:1,peripheralAcuity:.6},twilight:{gain:1.7,local:.6,glare:.4},cat:{gain:1.8,color:'dichromatic',motion:.65,local:.5},moth:{gain:2.1,color:'mono',lightTrail:.65,glare:.5},gecko:{gain:1.6,color:'falsecolor',motion:.5},frog:{motion:1,static:.15,color:'normal'},deer:{color:'dichromatic',motion:.85,peripheral:.7,gain:1.3},wolf:{color:'dichromatic',motion:.8,local:.4,gain:1.5},eagle:{contrast:1.5,peripheralAcuity:.65},rabbit:{motion:.9,peripheral:.8,static:.35},shark:{color:'mono',contrast:1.4,local:.6},dragonfly:{motion:1,static:.2,peripheral:.9,hz:60}})){perceptionPresets[name]=perceptionKeys.map((k,i)=>overrides[k]??perceptionDefaults[i]);el('perceptionPreset').add(new Option(name,name));}
refreshDevices();setInterval(()=>{let v=el('remote'),q=v.getVideoPlaybackQuality?.();el('extraDiag').textContent=`Viewport ${Math.round(innerWidth*devicePixelRatio)} × ${Math.round(innerHeight*devicePixelRatio)}; secure context ${isSecureContext?'yes':'no'}; decoded video ${v.videoWidth} × ${v.videoHeight}; dropped ${q?.droppedVideoFrames??'unavailable'} / ${q?.totalVideoFrames??'unavailable'}`;},1000);

const role=new URLSearchParams(location.search).get('role')==='headset'?'headset':'controller';
const roleBar=document.createElement('div');roleBar.style.cssText='padding:12px;background:#222';document.body.prepend(roleBar);
const roleStatus=document.createElement('p');roleBar.append(roleStatus);

function diagnosticFields(obj,fields){let out={};for(let k of fields){let v=obj?.[k];if(typeof v==='boolean'||(typeof v==='number'&&Number.isFinite(v)))out[k]=v;}return out;}
function encodeShared(obj){return Array.from(new TextEncoder().encode(JSON.stringify(obj)),b=>b.toString(16).padStart(2,'0')).join('');}
function decodeShared(hex){if(!/^(?:[0-9a-f]{2})+$/.test(hex)||hex.length>24000)throw Error('Invalid shared profile');return JSON.parse(new TextDecoder().decode(Uint8Array.from(hex.match(/../g),x=>parseInt(x,16))));}
const opticalCalibrationIds=['optLGain', 'optLRed', 'optLGreen', 'optLBlue', 'optLCA', 'optLMargin', 'optRGain', 'optRRed', 'optRGreen', 'optRBlue', 'optRCA', 'optRMargin', 'overscan'];const calibrationIds=[...opticalCalibrationIds,...names,...regionIds,...cameraIds,'distortion','independentOptics','leftDistortion','rightDistortion','optics'];
function calibrationDocument(data){return {schema:1,kind:'phonevr-calibration',settings:Object.fromEntries(calibrationIds.map(id=>[id,data[id]]))};}
function readCalibration(doc){if(!doc||doc.schema!==1||doc.kind!=='phonevr-calibration'||!doc.settings||Object.keys(doc.settings).some(id=>!calibrationIds.includes(id))||!calibrationIds.filter(id=>typeof opticalCalibrationIds==='undefined'||!opticalCalibrationIds.includes(id)).every(id=>Object.hasOwn(doc.settings,id)))throw Error('Invalid calibration file');validateSettings(doc.settings);return doc.settings;}
function settingsRevision(hex){if(!hex)return 0;let h=2166136261;for(let i=0;i<hex.length;i++)h=Math.imul(h^hex.charCodeAt(i),16777619);return (h>>>0)||1;}
function connectionAdvice(j,revision,pending){if(!j.online)return 'Headset offline: open its private pairing link and keep the browser foregrounded.';if(!j.armed)return 'Enable headset locally on the headset phone.';if(pending)return 'Local settings awaiting server save.';if(!revision)return 'No saved settings revision; publish settings.';if(j.ack!==revision)return 'Server saved; waiting for headset settings receipt.';if(j.mode===1&&!j.playing)return 'Headset settings received; stream not active. Check native resolution and streaming status.';return 'Headset settings received (native application not verified).';}
function explainFailure(e){let m=String(e?.message||e);if(e?.name==='TimeoutError'||e?.name==='AbortError')return 'Request timed out. Check Wi-Fi, game server and headset foreground state.';if(e instanceof TypeError)return 'Connection failed. Check server address, Wi-Fi and HTTPS certificate trust.';return m;}
let sharedBusy=false,sharedReady=false,lastShared='',pending=false;
async function syncShared(){if(sharedBusy)return;sharedBusy=true;try{
 if(role==='controller'&&pending){if(!sharedReady){backupSettings();pending=false;throw Error('Local edits backed up; synchronizing server settings');}const data=snapshot();validateSettings(data);const hex=encodeShared(data);let r=await fetch('/shared?token='+encodeURIComponent(t)+'&base='+lastShared+'&data='+hex,{method:'POST',signal:AbortSignal.timeout(4000)});if(r.status===409){pending=false;sharedReady=false;backupSettings();throw Error('Settings conflict: local edits backed up; reload server settings');}if(!r.ok)throw Error(await r.text());lastShared=hex;pending=encodeShared(snapshot())!==hex;}
 let r=await api('/shared');if(!r.ok)throw Error(await r.text());let hex=await r.text();if(hex&&hex!==lastShared&&!pending){let data=decodeShared(hex);validateSettings(data);restore(data);updateControls();lastShared=hex;}
 sharedReady=true;roleStatus.textContent=role+' | settings synchronized';
 }catch(e){roleStatus.textContent=role+' | '+e.message;}finally{sharedBusy=false;}}
// Remote commands are desired state, not a queue of replayable clicks.
// Head tracking starts with the headset view, unless it was switched off by hand.
let trackingWanted=true;
let remoteMode=0, remoteBusy=false, headsetArmed=false, lastRemoteStart=0;
const localStop=()=>{let wasActive=active;wanted=false;active=false;clearInterval(heartbeat);if(pc)pc.close();pc=null;view.style.display='none';if(wasActive)api('/stop').catch(()=>{});};
let remoteHead=null,lastRecenter=null;
function centeredRegions(W,H,sizes){if(![W,H,...sizes].every(Number.isInteger)||W<2||H<1||sizes.length!==4)return null;let out=[];for(let e=0;e<2;e++){let w=sizes[e*2],h=sizes[e*2+1];if(w<64||h<64||w>Math.floor(W/2)||h>H)return null;out.push(Math.floor(e*W/2+(W/2-w)/2),Math.floor((H-h)/2));}return out;}
function autoLayout(W,H,scale){if(![W,H].every(Number.isInteger)||W<=H||W>16384||H>16384||!Number.isFinite(scale)||scale<0.5||scale>1)throw Error('Use a live landscape headset and scale 50–100%');let w=Math.min(2048,Math.floor(W*scale/4)*2),h=Math.min(2048,Math.floor(H*scale/2)*2);let sizes=[w,h,w,h],dims=deriveResolution(sizes),positions=centeredRegions(W,H,sizes);if(!positions)throw Error('Viewport too small');return {sizes,dims,positions};}
function resolutionReceipt(j,w,h){if(!Number.isInteger(j.actualWidth)||!Number.isInteger(j.actualHeight)||j.actualWidth<=0||j.actualHeight<=0)return 'Render dimensions not observed';return (j.actualWidth===w&&j.actualHeight===h?'Observed dimensions match: ':'Observed dimensions differ: ')+j.actualWidth+' × '+j.actualHeight+' (desired '+w+' × '+h+')';}
function remoteCenter(){if(!remoteHead?.online)throw Error('Headset offline');let a=centeredRegions(remoteHead.w,remoteHead.h,regionIds.map(id=>Number(el(id).value)));if(!a)throw Error('Regions do not fit headset');backupSettings();a.forEach((v,i)=>el(names[i+2]).value=v);pending=true;return setRemoteMode(2);}

function remoteURL(path,args=''){return path+'?token='+encodeURIComponent(t)+args;}
function validRemoteMode(n){return Number.isInteger(n)&&n>=0&&n<=2;}
async function remotePost(path,args){let r=await fetch(remoteURL(path,args),{method:'POST',cache:'no-store',signal:AbortSignal.timeout(4000)});if(!r.ok)throw Error(await r.text());return r;}
function liveDepthFresh(entry,now,mode,reverse,key=undefined){return !!entry&&entry.mode===mode&&entry.reverse===reverse&&entry.key===key&&now-entry.at>=0&&now-entry.at<=1500;}
function liveDepthOptions(){let strength=Math.max(0,Math.min(100,Number(el("liveDepthStrength").value)||0))/100,cutoff=Math.max(1,Math.min(100,Number(el("liveDepthCutoff").value)||25))/100;return {strength,cutoff,key:strength+":"+cutoff};}
const liveDepthCache=[null,null];let liveDepthBusy=false,liveDepthEye=0;
function fullDepthMode(mode){return ['fullFog','fullColor','fullAcuity','fullContour','fullForeground','fullSurface','fullBands','fullSilhouette','fullDistance','fullNormals','fullEcho','fullObjects','fullThermal'].includes(mode);}
function fullDepthCell(raw,reverse,strength,mode){if(!Number.isFinite(raw)||raw<0||raw>=65535)return [0,0,0,0];let z=raw/65534;if(reverse)z=1-z;let k=Math.max(0,Math.min(1,strength||0));return mode==='fullFog'?[175,195,220,k*z]:mode==='fullColor'?[255*(1-z),255*(1-Math.abs(2*z-1)),255*z,k*.65]:[0,0,0,k*z];}
//)HTML",R"HTML(
function distanceBand(raw,reverse,planes,strength){
 if(!Number.isFinite(raw)||raw<0||raw>=65535||!validDepthPlanes(planes)||!Number.isFinite(strength))return [0,0,0,0];
 let d=depthDistance(raw/65534,planes[0],planes[1],reverse);if(!Number.isFinite(d)||d<=0)return [0,0,0,0];
 let band=Math.max(0,Math.floor(Math.log2(d/planes[0]))),colors=[[240,110,65],[230,195,70],[80,210,150],[75,150,240]];
 return [...colors[band%4],Math.max(0,Math.min(1,strength))*.65];
}
// Draw on the near side of a depth discontinuity, not on both sides like a gradient filter.
function depthSilhouette(samples,n,i,reverse,planes,strength){
 const clear=[0,0,0,0];
 if(!validDepthPlanes(planes)||!Number.isFinite(strength)||strength<=0)return clear;
 const distance=j=>{const v=samples[j];return Number.isFinite(v)&&v>=0&&v<=65534?depthDistance(v/65534,planes[0],planes[1],reverse):NaN;};
 const near=distance(i);if(!Number.isFinite(near))return clear;
 const x=i%n,neighbors=[];
 if(x>0)neighbors.push(i-1);if(x<n-1)neighbors.push(i+1);
 if(i>=n)neighbors.push(i-n);if(i+n<samples.length)neighbors.push(i+n);
 let gap=0;
 for(const j of neighbors){const far=distance(j);if(Number.isFinite(far))gap=Math.max(gap,1-near/far);}
 const alpha=Math.min(1,strength)*Math.max(0,Math.min(1,(gap-.18)/.32));
 return alpha>0?[100,240,255,alpha]:clear;
}
function fullDepthOverlay(samples,n,i,reverse,opts,mode){
 if(mode==='fullDistance')return [0,0,0,0];
 if(mode==='fullBands')return distanceBand(samples[i],reverse,opts.planes,opts.strength);
 if(mode==='fullSilhouette')return depthSilhouette(samples,n,i,reverse,opts.planes,opts.strength);
 if(!['fullContour','fullForeground','fullSurface'].includes(mode))return fullDepthCell(samples[i],reverse,opts.strength,mode);
 const clear=[0,0,0,0],z=j=>{let v=samples[j];return Number.isFinite(v)&&v>=0&&v<65535?(reverse?1-v/65534:v/65534):NaN;};
 let center=z(i),k=Math.max(0,Math.min(1,opts.strength||0));if(!Number.isFinite(center)||!k)return clear;
 if(mode==='fullForeground')return [0,0,0,k*Math.max(0,Math.min(1,(center-opts.cutoff)/Math.max(.01,1-opts.cutoff)))];
 let x=i%n,y=Math.floor(i/n),l=z(y*n+Math.max(0,x-1)),r=z(y*n+Math.min(n-1,x+1)),u=z(Math.max(0,y-1)*n+x),d=z(Math.min(n-1,y+1)*n+x);
 if(![l,r,u,d].every(Number.isFinite))return clear;
 let dx=r-l,dy=d-u,m=Math.min(1,Math.hypot(dx,dy)*12);
 return mode==='fullContour'?[100,240,255,k*m]:[128+127*Math.max(-1,Math.min(1,dx*12)),128+127*Math.max(-1,Math.min(1,dy*12)),220,k*m];
}
function drawFullDepth(c,a,e,entry,w,h,mode,reverse){if(lensK(e)!==0||Number(el('opt'+(e?'R':'L')+'Margin').value)!==0||el('rollReproject').checked)return;let x=a[2+e*2],y=a[3+e*2],n=entry.side,k=liveDepthOptions().strength;if(!k)return;c.save();c.beginPath();c.rect(x,y,w,h);c.clip();if(mode==='fullDistance'){const label=centerDepthLabel(entry.samples,n,entry.planes,reverse);if(label){c.globalAlpha=k;c.font='bold 14px system-ui';c.textAlign='center';c.textBaseline='top';c.lineWidth=4;c.strokeStyle='#000';c.fillStyle='#fff';c.strokeText(label,x+w/2,y+h/2+12);c.fillText(label,x+w/2,y+h/2+12);}c.restore();return;}if(mode==='fullAcuity'){let tmp=entry.work;if(!tmp){tmp=entry.work=document.createElement('canvas');}if(tmp.width!==w||tmp.height!==h){tmp.width=w;tmp.height=h;}let tc=tmp.getContext('2d');tc.drawImage(c.canvas,x,y,w,h,0,0,w,h);for(let j=0;j<16;j++)for(let i=0;i<16;i++){let dx=Math.min(n-1,Math.floor((.5+((i+.5)/16-.5)*w/a[0]/overscanScale())*n)),dy=Math.min(n-1,Math.floor((.5+((j+.5)/16-.5)*h/a[1]/overscanScale())*n));let q=fullDepthCell(entry.samples[dy*n+dx],reverse,k,mode)[3];if(q<.15)continue;let step=1+Math.floor(q*7),sx=i*w/16,sy=j*h/16,sw=w/16,sh=h/16;let small=entry.small||(entry.small=document.createElement("canvas"));small.width=Math.max(1,Math.ceil(sw/step));small.height=Math.max(1,Math.ceil(sh/step));small.getContext("2d").drawImage(tmp,sx,sy,sw,sh,0,0,small.width,small.height);c.imageSmoothingEnabled=false;c.drawImage(small,x+sx,y+sy,sw,sh);}}else{c.imageSmoothingEnabled=true;{const cw=w/overscanScale(),ch=h/overscanScale();c.drawImage(entry.canvas,(a[0]-cw)/2/a[0]*n,(a[1]-ch)/2/a[1]*n,cw/a[0]*n,ch/a[1]*n,x,y,w,h);};}c.restore();}
function drawLiveDepth(c,a){let mode=el('liveDepth').value,reverse=el('liveDepthReverse').checked;if(mode==='off')return;for(let e=0;e<2;e++){let w=Math.min(a[0],Number(el(regionIds[e*2]).value)||a[0]),h=Math.min(a[1],Number(el(regionIds[e*2+1]).value)||a[1]),size=Math.floor(Math.min(w,h)*.22),x=a[2+e*2]+(w-size)/2,y=a[3+e*2]+h-size-8,entry=fullDepthMode(mode)?presentedDepth(e,performance.now()):liveDepthCache[e];if(mode==='spatialMap'){if(size>=16)drawSpatialMap(c,x,y,size,window.phonevrFrameMatch?.cameras?.[e]||entry?.camera,performance.now());continue;}if(size<16||!liveDepthFresh(entry,performance.now(),mode,reverse,liveDepthOptions().key))continue;if(fullDepthMode(mode)){if(performance.now()-entry.at+entry.age<=500)drawFullDepth(c,a,e,entry,w,h,mode,reverse);continue;}c.save();c.imageSmoothingEnabled=false;c.fillStyle='#000';c.fillRect(x-2,y-2,size+4,size+4);c.drawImage(entry.canvas,x,y,size,size);c.restore();}}
setInterval(async()=>{let mode=el('liveDepth').value,reverse=el('liveDepthReverse').checked;if(role!=='headset'||!active||(mode==='off'&&!occlusionEnabled()&&!cameraFlowWanted()&&!depthWarpWanted())){liveDepthCache.fill(null);return;}if(liveDepthBusy||socketReady()&&performance.now()-socketDepthAt<1500)return;liveDepthBusy=true;let e=liveDepthEye++%2,opts=liveDepthOptions();try{let r=await fetch('/depth-packet?token='+encodeURIComponent(t)+'&eye='+e,{cache:'no-store',signal:AbortSignal.timeout(800)});if(!r.ok)throw Error('Depth unavailable');let ageHeader=r.headers.get("X-Depth-Age-Ms"),age=ageHeader===null?Infinity:Number(ageHeader);let packet=parseDepthPacket(await r.arrayBuffer());if(!active||mode!==el('liveDepth').value||reverse!==el('liveDepthReverse').checked||opts.key!==liveDepthOptions().key)return;let camera=null;try{camera=JSON.parse(r.headers.get('X-Depth-Camera'));}catch{}storeDepth(e,packet,age,{serial:Number(r.headers.get('X-Depth-Serial'))||0,camera});}catch(e2){liveDepthCache[e]=null;}finally{liveDepthBusy=false;}},250);
function parseDepthPacket(buffer){let side=Math.sqrt((buffer.byteLength-8)/2);if(![32,64,128].includes(side))throw Error('Invalid depth packet');let d=new DataView(buffer);return {side,planes:[d.getFloat32(0,true),d.getFloat32(4,true)],samples:Array.from({length:side*side},(_,i)=>d.getUint16(8+i*2,true))};}
function validDepthPlanes(p){return Array.isArray(p)&&p.length===2&&p.every(Number.isFinite)&&p[0]>0&&p[1]>p[0];}
function depthDistance(z,n,f,reversed){if(!Number.isFinite(z)||z<0||z>1||!(n>0)||!(f>n)||!Number.isFinite(f))return NaN;let d=reversed?1-z:z;return n/(1-d*(1-n/f));}
// Sample the four texels around the optical center; report axial depth, not range.
function centerDepthLabel(samples,side,planes,reverse){
 if(!validDepthPlanes(planes)||side<2||side%2!==0)return '';
 const mid=side/2, first=(mid-1)*side+mid-1;
 const depths=[first,first+1,first+side,first+side+1].map(i=>samples[i])
   .filter(raw=>Number.isFinite(raw)&&raw>=0&&raw<=65534)
   .map(raw=>depthDistance(raw/65534,planes[0],planes[1],reverse))
   .filter(Number.isFinite).sort((a,b)=>a-b);
 if(depths.length<3)return '';
 // Use a measured depth rather than averaging across foreground/background edges.
 return `${depths[Math.floor((depths.length-1)/2)].toPrecision(3)} game units`;
}
function depthShade(v,n,f,reversed,linear){if(v===65535)return null;let z=v/65534;if(!linear)return Math.round(255*(reversed?z:1-z));let d=depthDistance(z,n,f,reversed);return Number.isFinite(d)?Math.round(255*(1-Math.max(0,Math.min(1,(d-n)/(f-n))))):null;}
// Local depth gradients, not calibrated world-space surface normals.
function depthGeometry(d,side,i,k){
 const x=i%side,y=Math.floor(i/side);if(x===0||y===0||x===side-1||y===side-1)return null;
 const c=d[i],l=d[i-1],r=d[i+1],u=d[i-side],b=d[i+side];if(![c,l,r,u,b].every(Number.isFinite))return null;
 const jump=Math.max(...[l,r,u,b].map(v=>Math.abs(v-c)));
 const scale=side*(1+9*k),dx=(r-l)*scale/2,dy=(b-u)*scale/2,len=Math.hypot(dx,dy,1);
 return {normal:[-dx/len,-dy/len,1/len],jump,foreground:Math.max(0,l-c,r-c,u-c,b-c),background:Math.max(0,c-l,c-r,c-u,c-b)};
}
// Diagnostic-only transforms: depth is not synchronized to video.
function foregroundSignal(x,cutoff,k){let edge=Math.max(.01,Math.min(1,cutoff));return 255*(1-Math.max(0,Math.min(1,x/edge)))*k+255*(1-x)*(1-k);}
// Relative depth layers and local occlusion candidates, not visibility tests.
function depthLayer(x,cutoff){if(!Number.isFinite(x)||x<0||x>1)return -1;let c=Math.max(.01,Math.min(.99,cutoff));return x<c?0:x<(1+c)/2?1:2;}
function occlusionCue(d,side,i,k){let a=depthGeometry(d,side,i,k);if(!a)return null;let threshold=.005+.095*(1-k);return [a.foreground,a.background].map(v=>Math.max(0,Math.min(1,(v-threshold)/.1)));}
function depthVisualize(samples,n,f,reversed,linear,mode,strength,cutoff=.25){
 const side=Math.sqrt(samples.length);if(![32,64,128].includes(side))throw Error('Invalid map');
//)HTML",R"HTML(
 const d=Array.from(samples,v=>{if(v===65535)return NaN;let z=v/65534;return linear?(depthDistance(z,n,f,reversed)-n)/(f-n):(reversed?1-z:z);});
 const out=new Uint8ClampedArray(samples.length*4), k=Math.max(0,Math.min(1,Number(strength)||0));
 for(let i=0;i<samples.length;i++){let x=d[i],rgb;if(!Number.isFinite(x)){rgb=[255,0,255];}else{x=Math.max(0,Math.min(1,x));let g=255*(1-x);switch(mode){
 case 'color':rgb=[255*(1-x),255*(1-Math.abs(2*x-1)),255*x];break;
 case 'foreground':{let v=foregroundSignal(x,cutoff,k);rgb=[v,v,v];break;}
 case 'fog':{let a=1-Math.exp(-5*k*x);rgb=[g*(1-a)+175*a,g*(1-a)+195*a,g*(1-a)+220*a];break;}
 case 'contour':{let e=0;for(let j of [i%side?i-1:i,i%side<side-1?i+1:i,i>=side?i-side:i,i<samples.length-side?i+side:i])if(Number.isFinite(d[j]))e=Math.max(e,Math.abs(x-d[j]));let v=Math.min(255,e*255*(1+40*k));rgb=[v,v,v];break;}
 case 'echoBands':{let band=Math.pow(Math.max(0,Math.cos(x*12*Math.PI)),8),v=255*band*k*(1-.65*x);rgb=[v*.2,v*.8,v];break;}
 case 'layers':{let layer=depthLayer(x,cutoff),palette=[[255,190,70],[80,200,170],[55,80,170]];rgb=palette[layer].map(v=>v*k+g*(1-k));break;}
 case 'occlusion':{let a=occlusionCue(d,side,i,k);rgb=a?[255*a[0],100*Math.min(a[0],a[1]),255*a[1]]:[90,90,90];break;}
 case 'relief':{let a=depthGeometry(d,side,i,k);let v=a?255*Math.min(1,Math.hypot(a.normal[0],a.normal[1])):90;rgb=[v,v,v];break;}
 case 'surface':{let a=depthGeometry(d,side,i,k);rgb=a?a.normal.map(v=>127.5*(v+1)):[90,90,90];break;}
 case 'boundary':{let a=depthGeometry(d,side,i,k),gain=255*(1+40*k);rgb=a?[Math.min(255,a.foreground*gain),0,Math.min(255,a.background*gain)]:[90,90,90];break;}
 case 'acuity':{let block=1+Math.floor(x*k*7), xx=i%side,yy=Math.floor(i/side),j=Math.floor(yy/block)*block*side+Math.floor(xx/block)*block;let v=Number.isFinite(d[j])?255*(1-Math.max(0,Math.min(1,d[j]))):g;rgb=[v,v,v];break;}
 default:rgb=[g,g,g];}}
 out.set([...rgb,255],i*4);}
 return out;
}
const remotePanel=document.createElement('section');roleBar.append(remotePanel);
const waitingNote=document.createElement('p');waitingNote.id='waitingNote';waitingNote.style.cssText='display:none;position:fixed;inset:0;margin:0;align-items:center;justify-content:center;text-align:center;padding:24px;background:#000;color:#aaa;font-size:20px';document.body.append(waitingNote);
function waitingText(mode,streaming,reason){if(streaming||mode===2)return '';if(mode!==1)return 'Ready. Press "Start stream" on the computer.';return 'Starting… '+(reason||'');}
function showWaiting(){const text=headsetArmed?waitingText(remoteMode,active,el('status').textContent):'';waitingNote.textContent=text;waitingNote.style.display=text?'flex':'none';}
const remoteStatus=document.createElement('p'),connectionStatus=document.createElement('p'),actionStatus=document.createElement('p');remotePanel.append(remoteStatus,connectionStatus,actionStatus);
function remoteButton(label,fn){let b=document.createElement('button');b.textContent=label;b.onclick=async()=>{try{await fn();}catch(e){actionStatus.textContent=explainFailure(e);}};remotePanel.append(b);return b;}
async function setRemoteMode(mode){if(!validRemoteMode(mode))throw Error('Invalid mode');pending=true;await syncShared();if(pending||!sharedReady)throw Error('Settings not synchronized; retry');await remotePost('/remote-mode','&mode='+mode);}
async function pollRemote(){if(remoteBusy)return;remoteBusy=true;try{
 let ps=currentPresentation();if(role==='headset')await remotePost('/headset-status','&w='+Math.min(16384,Math.round(innerWidth*devicePixelRatio))+'&h='+Math.min(16384,Math.round(innerHeight*devicePixelRatio))+'&armed='+Number(headsetArmed)+'&playing='+Number(active)+'&tracking='+Number(trackingOn)+'&pfps='+(ps?Math.min(2400,Math.round(ps.fps*10)):0)+'&transport='+ (active?(pc?1:2):0)+'&battery='+batteryCode(battery)+'&ack='+settingsRevision(sharedReady?lastShared:'')+'&latency='+Math.round(percentile(latencySamples,.5)||0)+'&pressure='+pressureCode+'&pgaps='+(ps?Math.min(1000000000,ps.gaps):0));
 let r=await api('/remote-mode');if(!r.ok)throw Error('Remote unavailable');let j=await r.json();if(!validRemoteMode(j.mode))throw Error('Invalid remote state');
 if(role==='controller'){remoteHead=j;connectionStatus.textContent=connectionAdvice(j,settingsRevision(lastShared),pending);remoteStatus.textContent=(j.online?'Headset online '+j.w+' × '+j.h:'Headset offline')+' | '+(j.armed?'ready':'needs local activation')+' | '+(j.playing?'streaming':'idle')+' | tracking '+(j.tracking?'on':'off')+(j.online&&j.transport?' | '+(j.transport===2?'JPEG':'WebRTC')+' '+(j.pfps/10).toFixed(1)+' pairs/s | '+(j.transport===2?'repeat responses':'callback gaps')+' '+j.pgaps:'')+(j.online?' | battery '+batteryLabel(j.battery)+' | thermal pressure '+pressureLabel(j.pressure)+(j.latencyMs?' | capture-to-display '+j.latencyMs+' ms':''):'');return;}
 if(!headsetArmed||!sharedReady)return;
 if(lastRecenter===null)lastRecenter=j.recenter;else if(j.recenter!==lastRecenter){lastRecenter=j.recenter;if(trackingOn&&lastPose)el('recenter').click();}
 if(j.mode!==remoteMode){remoteMode=j.mode;recoveryAttempts=0;if(remoteMode!==1){localStop();}else wanted=false;}
 
 if(remoteMode!==1&&active){localStop();}
 if(remoteMode===2){if(!guideScene)cal.onclick();}else if(remoteMode===1&&!active&&!busy&&(!wanted||el('reconnect').checked)&&performance.now()-lastRemoteStart>=recoveryDelay(recoveryAttempts)){lastRemoteStart=performance.now();recoveryAttempts++;go.onclick();}else if(remoteMode===0&&!active){view.style.display='none';}
 }catch(e){connectionStatus.textContent=explainFailure(e);}finally{remoteBusy=false;if(role==='headset')showWaiting();}}
if(role==='controller'){
 document.body.classList.add('controller');
 const preview=document.createElement('fieldset');preview.innerHTML='<legend>Raw stereo preview (optional, 1 Hz)</legend><label><input type="checkbox" id="controllerPreview"> Enable preview</label><p id="previewStatus">Disabled</p><img id="previewImage" style="max-width:100%;display:none">';roleBar.append(preview);let previewBusy=false,previewURL=null;setInterval(async()=>{const image=el('previewImage');if(!el('controllerPreview').checked||document.hidden){image.style.display='none';image.removeAttribute('src');if(previewURL)URL.revokeObjectURL(previewURL);previewURL=null;return;}if(previewBusy)return;previewBusy=true;try{let r=await api('/preview');if(!r.ok)throw Error('No active stereo pair');let blob=await r.blob();if(!el('controllerPreview').checked||document.hidden)return;let url=URL.createObjectURL(blob);if(previewURL)URL.revokeObjectURL(previewURL);previewURL=url;image.src=url;image.style.display='block';el('previewStatus').textContent='Raw stereo pair; no headset optical processing';}catch(e){image.style.display='none';el('previewStatus').textContent=e.message;}finally{previewBusy=false;}},1000);

 const dp=document.createElement('fieldset');dp.innerHTML='<legend>Experimental depth diagnostic (not eye synchronized)</legend><label><input type="checkbox" id="depthPreview"> Preview depth</label> <label>Grid <select id="depthSide"><option>32</option><option>64</option><option>128</option></select></label> <label>Hz per eye <select id="depthHz"><option>1</option><option>2</option><option>4</option><option>10</option><option>20</option></select></label> <button id="depthApply">Apply capture settings</button><label>Capture eye <select id="depthEye"><option value="0">Left</option><option value="1">Right</option></select></label> <label><input type="checkbox" id="depthReverse"> Reversed Z</label> <label><input type="checkbox" id="depthLinear"> Perspective linearization</label> <label><input type="checkbox" id="depthAuto"> Use capture-time projection (experimental)</label> <label>Near <input type="number" id="depthNear" value="5" min="0.01"></label> <label>Far <input type="number" id="depthFar" value="4096" min="1"></label><label>Visualization <select id="depthVisual"><option value="gray">Grayscale</option><option value="color">Distance color</option><option value="fog">Depth fog</option><option value="contour">Depth contours</option><option value="acuity">Distance acuity</option><option value="surface">Relative depth slope (diagnostic)</option><option value="boundary">Foreground/background boundaries</option></select></label> <label>Strength <input id="depthStrength" type="range" min="0" max="100" value="50"></label><p id="depthMessage">Disabled</p><canvas id="depthCanvas" width="32" height="32" style="width:192px;height:192px;image-rendering:pixelated"></canvas>';roleBar.append(dp);
 el('depthApply').onclick=async()=>{try{await remotePost('/depth-config','&side='+el('depthSide').value+'&hz='+el('depthHz').value);el('depthMessage').textContent='Capture settings applied';}catch(e){el('depthMessage').textContent=e.message;}}; let depthBusy=false;setInterval(async()=>{let canvas=el('depthCanvas'),c=canvas.getContext('2d');if(!el('depthPreview').checked){c.clearRect(0,0,canvas.width,canvas.height);el('depthMessage').textContent='Disabled';return;}if(depthBusy)return;depthBusy=true;let eyeSelected=el('depthEye').value;try{let r=await fetch('/depth-packet?token='+encodeURIComponent(t)+'&eye='+eyeSelected,{cache:'no-store',signal:AbortSignal.timeout(800)});if(!r.ok)throw Error('Depth unavailable');let packet=parseDepthPacket(await r.arrayBuffer());if(eyeSelected!==el('depthEye').value||!el('depthPreview').checked)return;canvas.width=canvas.height=packet.side;let im=c.createImageData(packet.side,packet.side),n=Number(el('depthNear').value),f=Number(el('depthFar').value);let auto=el('depthAuto').checked;if(auto){if(!validDepthPlanes(packet.planes))throw Error('Capture projection unavailable or stale');[n,f]=packet.planes;}let samples=packet.samples;im.data.set(depthVisualize(samples,n,f,el('depthReverse').checked,el('depthLinear').checked,el('depthVisual').value,Number(el('depthStrength').value)/100));c.putImageData(im,0,0);el('depthMessage').textContent=packet.side+' × '+packet.side+' / 16-bit diagnostic; eye label unverified; projection '+(auto?'capture-time (not frame matched)':'manual');}catch(e){c.clearRect(0,0,canvas.width,canvas.height);el('depthMessage').textContent=e.message;}finally{depthBusy=false;}},250);
//)HTML",R"HTML(

 for(const id of ['go','tracking','recenter','cal','fit','centerRegions'])el(id)?.setAttribute('disabled','');
 document.addEventListener('change',e=>{if(settingsIds.includes(e.target.id))pending=true;});
 for(const id of ['loadPreset','applyPerception','deviceLoad','recoverProfile','importProfile','resetPerception'])el(id)?.addEventListener('click',()=>{pending=true;});
 
 async function readServerProfiles(){let r=await api('/profiles');if(!r.ok)throw Error('Profile read failed');let hex=await r.text();let obj=hex?decodeShared(hex):{};if(!obj||Array.isArray(obj)||typeof obj!=='object'||Object.keys(obj).length>32)throw Error('Invalid collection');for(let [name,data] of Object.entries(obj)){if(!/^[a-zA-Z0-9 _-]{1,40}$/.test(name))throw Error('Invalid name');validateSettings(data);}return {obj:Object.assign(Object.create(null),obj),base:hex};}
 async function writeServerProfiles(obj,base){let hex=encodeShared(obj);if(hex.length>24000)throw Error('Server profile storage limit');await remotePost('/profiles','&base='+base+'&data='+hex);}
 remoteButton('Save server preset',async()=>{let name=prompt('Preset name');if(!name)return;if(!/^[a-zA-Z0-9 _-]{1,40}$/.test(name))throw Error('Invalid name');let {obj,base}=await readServerProfiles();let data=snapshot();validateSettings(data);obj[name]=data;if(Object.keys(obj).length>32)throw Error('Too many presets');await writeServerProfiles(obj,base);});
 remoteButton('Load server preset',async()=>{let {obj,base}=await readServerProfiles();let name=prompt('Choose preset: '+Object.keys(obj).join(', '));if(!name||!Object.hasOwn(obj,name))return;restore(obj[name]);updateControls();pending=true;await syncShared();});
 remoteButton('Delete server preset',async()=>{let {obj,base}=await readServerProfiles();let name=prompt('Delete preset: '+Object.keys(obj).join(', '));if(!name||!Object.hasOwn(obj,name)||!confirm('Delete '+name+'?'))return;delete obj[name];await writeServerProfiles(obj,base);});
 remoteButton('Show headset pairing link',async()=>{let r=await api('/pair-link');if(!r.ok)throw Error('Pairing unavailable');let token=await r.text();if(!/^[0-9a-f]{32}$/.test(token))throw Error('Invalid pairing credential');let u=new URL(location.origin+'/');u.searchParams.set('token',token);prompt('Open this private link on the headset phone',u.href);});
 remoteButton('Restore previous server settings',async()=>{if(!confirm('Replace active server settings with the previous backup?'))return;if(sharedBusy)throw Error('Settings sync busy; retry');sharedBusy=true;try{let r=await api('/shared-backup');if(!r.ok)throw Error('Backup unavailable');let hex=await r.text();let data=decodeShared(hex);validateSettings(data);let current=await api('/shared');if(!current.ok)throw Error('Cannot read current settings');let base=await current.text();backupSettings();await remotePost('/shared','&base='+base+'&data='+hex);restore(data);updateControls();lastShared=hex;pending=false;sharedReady=true;remoteStatus.textContent='Previous settings restored';}finally{sharedBusy=false;}});
 remoteButton('Inspect native rendering resources',async()=>{let report;for(let i=0;i<3;i++){let r=await api('/render-inventory');if(!r.ok)throw Error('Resource probe unavailable');report=await r.json();if(report.left&&report.right)break;await new Promise(resolve=>setTimeout(resolve,700));}let blob=new Blob([JSON.stringify(report,null,2)],{type:'application/json'});let url=URL.createObjectURL(blob),a=document.createElement('a');a.href=url;a.download='phonevr-render-inventory.json';a.click();setTimeout(()=>URL.revokeObjectURL(url),1000);actionStatus.textContent='Pre-present resource metadata; null means no recent eye sample. Material identity is not verified.';});
 remoteButton('Inspect scene materials and lights',async()=>{let report=null;for(let i=0;i<8&&!report;i++){let r=await api('/scene-report');if(!r.ok)throw Error(r.status===409?'Start the headset stream first':'Scene report unavailable');report=await r.json();if(!report)await new Promise(resolve=>setTimeout(resolve,250));}if(!report)throw Error('The game did not answer; load a save and unpause');let url=URL.createObjectURL(new Blob([JSON.stringify(report,null,2)],{type:'application/json'})),a=document.createElement('a');a.href=url;a.download='phonevr-scene-report.json';a.click();setTimeout(()=>URL.revokeObjectURL(url),1000);actionStatus.textContent=sceneSummary(report);});
 for(const e of [0,1])remoteButton('Measure '+(e?'right':'left')+' lens from photo',()=>choosePhoto(e,text=>{actionStatus.textContent=text;}));
 remoteButton('Runtime health',async()=>{let r=await api('/runtime-health');if(!r.ok)throw Error('Health unavailable');let j=await r.json();actionStatus.textContent=Object.entries(j).map(([k,v])=>k+': '+v).join(' | ');});
 remoteButton('Check hardware encoder',async()=>{let r=await api('/encoder-capabilities');if(!r.ok)throw Error('Encoder probe unavailable');let j=await r.json();actionStatus.textContent='Active: '+j.active+'; hardware candidates: '+j.hardwareCandidates+'; '+j.probe+'. Candidates are not verified encoders.';});
 remoteButton('Export diagnostics',async()=>{let report={schema:1,version:128,created:new Date().toISOString(),secureContext:isSecureContext,webgl2:typeof WebGL2RenderingContext!=='undefined',rtc:typeof RTCPeerConnection!=='undefined',server:{},headset:{}};for(let [path,key,fields] of [['/status','server',['actualWidth','actualHeight','requestedWidth','requestedHeight','sequence','pairAgeMs','pairSkewMs','rejectedPairs','generation','poseDeltaDeg','active','depthWidth','depthHeight','depthValid','independent']],['/remote-mode','headset',['online','w','h','armed','playing','tracking','mode']]]){try{let r=await api(path);if(!r.ok)throw Error();report[key]=diagnosticFields(await r.json(),fields);}catch{report[key]={unavailable:true};}}try{let r=await api('/runtime-health');if(!r.ok)throw Error();report.runtimeHealth=await r.json();}catch{report.runtimeHealth={unavailable:true};}let url=URL.createObjectURL(new Blob([JSON.stringify(report,null,2)],{type:'application/json'}));let a=document.createElement('a');a.href=url;a.download='phonevr-diagnostics.json';a.click();setTimeout(()=>URL.revokeObjectURL(url),1000);});
 remoteButton('Export calibration',async()=>{let doc=calibrationDocument(snapshot());readCalibration(doc);let url=URL.createObjectURL(new Blob([JSON.stringify(doc,null,2)],{type:'application/json'}));let a=document.createElement('a');a.href=url;a.download='phonevr-calibration.json';a.click();setTimeout(()=>URL.revokeObjectURL(url),1000);});
 const calibrationFile=document.createElement('input');calibrationFile.type='file';calibrationFile.accept='.json,application/json';calibrationFile.hidden=true;remotePanel.append(calibrationFile);calibrationFile.onchange=async()=>{try{let f=calibrationFile.files[0];if(!f)return;if(f.size>16384)throw Error('Calibration file too large');let data=readCalibration(JSON.parse(await f.text()));backupSettings();restore(data);updateControls();pending=true;await syncShared();actionStatus.textContent=pending||!sharedReady?'Calibration imported locally; server save pending':'Calibration imported; check headset receipt';}catch(e){actionStatus.textContent=explainFailure(e);}finally{calibrationFile.value='';}};
 remoteButton('Import calibration',()=>calibrationFile.click());
 remoteButton('Estimate lens layout from headset',async()=>{let r=await api('/remote-mode');if(!r.ok)throw Error('Headset status unavailable');let j=await r.json();if(!j.online)throw Error('Headset offline');let raw=prompt('Initial lens region scale (50–100%). Verify through lenses afterwards.','100');if(raw===null)return;let a=autoLayout(j.w,j.h,Number(raw)/100);if(!confirm('Replace lens geometry with '+a.dims.join(' × ')+' estimate?'))return;backupSettings();regionIds.forEach((id,i)=>el(id).value=a.sizes[i]);a.positions.forEach((v,i)=>el(names[i+2]).value=v);el('width').value=a.dims[0];el('height').value=a.dims[1];await setRemoteMode(2);actionStatus.textContent='Estimated geometry published; verify calibration through lenses';});
 remoteButton('Verify native resolution',async()=>{let r=await api('/status');if(!r.ok)throw Error('Native status unavailable');let [w,h]=values();actionStatus.textContent=resolutionReceipt(await r.json(),w,h);});
 remoteButton('Publish and restart at lens resolution',async()=>{let [w,h]=deriveResolution(regionIds.map(id=>Number(el(id).value)));if(!confirm('Save your game first. Publish '+w+' × '+h+' and request normal restart via armed Mac supervisor?'))return;backupSettings();el('width').value=w;el('height').value=h;await setRemoteMode(0);if(encodeShared(snapshot())!==lastShared)throw Error('Settings changed during synchronization; retry');await remotePost('/restart','&w='+w+'&h='+h);actionStatus.textContent='Restart requested, not confirmed; verify native resolution after reconnect';});
 remoteButton('Publish settings',async()=>{pending=true;await syncShared();});
 remoteButton('Start headset',()=>setRemoteMode(1));remoteButton('Stop headset',()=>setRemoteMode(0));remoteButton('Show calibration',()=>setRemoteMode(2));remoteButton('Center headset lenses',remoteCenter);remoteButton('Recenter headset tracking',()=>remotePost('/remote-recenter',''));
//)HTML",R"HTML(
 for(const id of [...names.slice(2),...regionIds]){let f=el(id);f.step='1';for(const delta of [-10,-1,1,10]){let b=document.createElement('button');b.textContent=(delta>0?'+':'')+delta;b.type='button';b.onclick=()=>{let n=Number(f.value)+delta;if(n>= (regionIds.includes(id)?64:0)&&n<=16384){f.value=n;pending=true;}};f.parentElement.append(b);}}
 organizeController();
}else{
 const keep=new Set([roleBar,el('view'),el('remote')]);for(const node of Array.from(document.body.children)){if(!keep.has(node)&&node.tagName!=='SCRIPT')node.style.display='none';}
 remoteButton('Enable headset',async()=>{headsetArmed=true;maintainWake();if(trackingWanted&&!trackingOn&&isSecureContext)el('tracking').click();try{await document.documentElement.requestFullscreen();}catch{};roleBar.style.display='none';await pollRemote();});
 remoteButton('Enable tracking',()=>{trackingWanted=!trackingOn;el('tracking').click();});remoteButton('Recenter',()=>el('recenter').click());
 view.onclick=()=>{};document.addEventListener('fullscreenchange',()=>{if(!document.fullscreenElement){roleBar.style.display='block';}});
}
let wakeHandle=null,wakeBusy=false,wakeVideo=null;
// Browsers only offer the wake lock over https. A playing video keeps the screen on over http too.
// Chrome ignores a full-size video with opacity 0, so it is nearly transparent instead.
function wakeByVideo(){
 if(!wakeVideo){const c=document.createElement('canvas'),g=c.getContext('2d');c.width=c.height=16;let n=0;const paint=()=>{g.fillStyle=n++%2?'#000':'#010101';g.fillRect(0,0,16,16);};paint();setInterval(paint,1000);
  wakeVideo=document.createElement('video');wakeVideo.muted=true;wakeVideo.playsInline=true;wakeVideo.style.cssText='position:fixed;inset:0;width:100%;height:100%;opacity:.01;z-index:-1;pointer-events:none';wakeVideo.srcObject=c.captureStream();document.body.append(wakeVideo);}
 return wakeVideo.paused?wakeVideo.play():undefined;
}
async function maintainWake(){
 if(role!=='headset')return;if(!headsetArmed){wakeVideo?.pause();return;}
 if(document.hidden||wakeBusy||wakeHandle&&!wakeHandle.released)return;wakeBusy=true;
 try{if(navigator.wakeLock)try{wakeHandle=await navigator.wakeLock.request('screen');wakeVideo?.pause();return;}catch{}
  await wakeByVideo();
 }catch{actionStatus.textContent='This browser cannot keep the screen on. Set a longer screen timeout on the phone.';}finally{wakeBusy=false;}
}
document.addEventListener('visibilitychange',maintainWake);
setInterval(maintainWake,2000);
setInterval(pollRemote,500);
// ---- v126: control socket, clock sync and latency ----
let controlSocket=null,controlRetryAt=0,clockSync=null,latencySamples=[],socketDepthAt=-Infinity,nativeOverscan=0;
function clockSample(best,sent,received,server){
 if(![sent,received,server].every(Number.isFinite)||received<sent||received-sent>2000)return best;
 const next={offset:server-(sent+received)/2,rtt:received-sent,at:received};
 return !best||next.rtt<=best.rtt||received-best.at>30000?next:best;
}
// Capture-to-display in milliseconds; error is bounded by half the best round trip.
function streamLatency(sync,frame,displayAt){
 if(!sync||!frame||![frame.captureMs,displayAt].every(Number.isFinite))return null;
 const value=displayAt+sync.offset-frame.captureMs;return value>=0&&value<=10000?value:null;
}
function percentile(values,p){if(!values.length)return null;const a=[...values].sort((x,y)=>x-y);return a[Math.min(a.length-1,Math.max(0,Math.ceil(p*a.length)-1))];}
function recordLatency(value){if(value===null)return;latencySamples.push(value);if(latencySamples.length>240)latencySamples.shift();}
function socketReady(){return !!controlSocket&&controlSocket.readyState===1;}
function socketPose(q,p){
 if(!socketReady()||controlSocket.bufferedAmount>512)return false;
 controlSocket.send('P '+[...q,...(p||[])].map(v=>Math.round((Math.max(-1,Math.min(1,v))+1)*100000)).join(' '));return true;
}
function parseSocketDepth(buffer){
 if(buffer.byteLength<96)throw Error('Invalid depth message');
 const d=new DataView(buffer),eye=d.getUint32(0,true),valid=d.getUint32(4,true),values=Array.from({length:18},(_,i)=>d.getFloat32(24+i*4,true));
 const side=Math.sqrt((buffer.byteLength-96)/2);if(eye>1||![32,64,128].includes(side))throw Error('Invalid depth message');
 return {eye,serial:d.getFloat64(8,true),age:d.getFloat64(16,true),camera:valid===1?values.slice(0,16):null,packet:{side,planes:values.slice(16),samples:Array.from({length:side*side},(_,i)=>d.getUint16(96+i*2,true))}};
}
function connectControl(){
 if(role!=='headset'||document.hidden||controlSocket&&controlSocket.readyState<2||performance.now()<controlRetryAt)return;
 controlRetryAt=performance.now()+3000;
 try{
  const socket=new WebSocket((location.protocol==='https:'?'wss://':'ws://')+location.host+'/ws?token='+encodeURIComponent(t));
  socket.binaryType='arraybuffer';controlSocket=socket;let depthOn=null,timer=null;
  const tick=()=>{if(socket.readyState!==1)return;socket.send('T '+performance.now().toFixed(3));const want=active&&(el('liveDepth').value!=='off'||occlusionEnabled()||cameraFlowWanted()||depthWarpWanted());if(want!==depthOn){depthOn=want;socket.send('D '+Number(want));}};
  socket.onopen=()=>{clockSync=null;tick();timer=setInterval(tick,1000);};
  socket.onclose=()=>{clearInterval(timer);if(controlSocket===socket)controlSocket=null;};
  socket.onmessage=m=>{try{
   if(typeof m.data!=='string'){const d=parseSocketDepth(m.data);socketDepthAt=performance.now();storeDepth(d.eye,d.packet,d.age,{serial:d.serial,camera:d.camera});return;}
   const [kind,a,b]=m.data.split(' ');
   if(kind==='T')clockSync=clockSample(clockSync,Number(a),performance.now(),Number(b));
   if(kind==='M')pollRemote();
  }catch{}};
 }catch{controlSocket=null;}
}
function cameraFlowWanted(){return el('flowMode').value!=='off'&&el('flowRotation').checked;}
// ---- Captured cameras: [rotation 9, origin 3, frustum tangents l r b t] ----
function validCamera(c){return Array.isArray(c)&&c.length===16&&c.every(Number.isFinite)&&c[13]>c[12]&&c[15]>c[14];}
function cameraRay(c,u,v){return [c[12]+(c[13]-c[12])*u,c[15]-(c[15]-c[14])*v,1];}
function viewToWorld(c,p){return [0,1,2].map(i=>c[9+i]+p[0]*c[i*3]+p[1]*c[i*3+1]+p[2]*c[i*3+2]);}
function projectWorld(c,p){
 const d=[p[0]-c[9],p[1]-c[10],p[2]-c[11]],x=d[0]*c[0]+d[1]*c[3]+d[2]*c[6],y=d[0]*c[1]+d[1]*c[4]+d[2]*c[7],z=d[0]*c[2]+d[1]*c[5]+d[2]*c[8];
 return z>1e-3?[(x/z-c[12])/(c[13]-c[12]),(c[15]-y/z)/(c[15]-c[14]),z]:null;
}
function rawDistance(raw,planes,reverse){return Number.isFinite(raw)&&raw>=0&&raw<=65534&&validDepthPlanes(planes)?depthDistance(raw/65534,planes[0],planes[1],reverse):NaN;}
// Move a depth grid from its capture camera to another frame's camera. Static geometry only.
function alignDepth(samples,n,planes,reverse,from,to){
 if(!validCamera(from)||!validCamera(to)||!validDepthPlanes(planes))return null;
 const out=new Array(n*n).fill(65535),best=new Float64Array(n*n).fill(Infinity),[near,far]=planes;
 for(let y=0;y<n;y++)for(let x=0;x<n;x++){
  const d=rawDistance(samples[y*n+x],planes,reverse);if(!Number.isFinite(d))continue;
  const ray=cameraRay(from,(x+.5)/n,(y+.5)/n),p=projectWorld(to,viewToWorld(from,[ray[0]*d,ray[1]*d,d]));
  if(!p||p[0]<0||p[1]<0||p[0]>=1||p[1]>=1||p[2]<near||p[2]>far)continue;
  const j=Math.floor(p[1]*n)*n+Math.floor(p[0]*n);if(p[2]>=best[j])continue;best[j]=p[2];
  const z=(1-near/p[2])/(1-near/far);out[j]=Math.round(65534*(reverse?1-z:z));
 }
 return out;
}
function cameraMoved(a,b){return !validCamera(a)||!validCamera(b)||Math.hypot(a[9]-b[9],a[10]-b[10],a[11]-b[11])>1||a.slice(0,9).some((v,i)=>Math.abs(v-b[i])>.003);}
// Predict image motion from both captured cameras and depth; keep the result only if it explains the image.
function cameraFlow(vectors,previous,current,depth,dt,strength,reverse){
 if(!validCamera(previous)||!validCamera(current)||vectors.length<6||!Number.isFinite(dt)||dt<.015||dt>.5||!(strength>0)||!cameraMoved(previous,current))return vectors;
 const n=depth?.side,out=[];
 for(const v of vectors){
  const raw=n?depth.samples[Math.min(n-1,Math.floor(v.y*n))*n+Math.min(n-1,Math.floor(v.x*n))]:NaN;
  let d=n?rawDistance(raw,depth.planes,reverse):NaN;if(!Number.isFinite(d))d=1e6; // unknown depth: rotation only
  const ray=cameraRay(current,v.x,v.y),p=projectWorld(previous,viewToWorld(current,[ray[0]*d,ray[1]*d,d]));
  if(!p)return vectors;
  const k=Math.min(1,strength);out.push({...v,vx:v.vx-k*(v.x-p[0])/dt,vy:v.vy-k*(v.y-p[1])/dt,acc:null});
 }
 const median=a=>percentile(a.map(v=>Math.hypot(v.vx,v.vy)),.5);
 return median(out)<median(vectors)?out:vectors;
}
function flowDepth(e){const h=depthHistory[e],last=h[h.length-1];return last&&performance.now()-last.at+last.age<400?last:null;}
// ---- Depth history and frame synchronization ----
const depthHistory=[[],[]];let depthSyncStatus='';
function pickDepth(history,serial,now){
 for(let i=history.length-1;i>=0;i--)if(serial>0&&history[i].serial===serial&&now-history[i].at<=1000)return {entry:history[i],exact:true};
 const last=history[history.length-1];return last&&now-last.at+last.age<=500?{entry:last,exact:false}:null;
}
function storeDepth(e,packet,age,extra){
 const mode=el('liveDepth').value,reverse=el('liveDepthReverse').checked,opts=liveDepthOptions();
 if(!active)return;
 const canvas=document.createElement('canvas');canvas.width=canvas.height=packet.side;
 const c=canvas.getContext('2d'),im=c.createImageData(packet.side,packet.side);
 if(fullDepthMode(mode)){opts.planes=packet.planes;opts.camera=extra?.camera;paintDepthPixels(im.data,packet,reverse,opts,mode);}
 else im.data.set(depthVisualize(packet.samples,1,4096,reverse,false,mode,opts.strength,opts.cutoff));
 c.putImageData(im,0,0);
 const entry={canvas,side:packet.side,samples:packet.samples,planes:packet.planes,mode,reverse,key:opts.key,age:Number.isFinite(age)&&age>=0?age:Infinity,at:performance.now(),serial:extra?.serial||0,camera:validCamera(extra?.camera)?extra.camera:null};
 liveDepthCache[e]=entry;depthHistory[e].push(entry);if(depthHistory[e].length>12)depthHistory[e].shift();
 if(mode==='spatialMap')mapDepth(spatialMap,entry,entry.at,reverse);
//)HTML",R"HTML(
}
function paintDepthPixels(data,packet,reverse,opts,mode){if(objectMaskMode(mode)){paintActors(data,packet,reverse,opts,mode,performance.now()-worldAt<750?worldActors:[]);return;}for(let i=0;i<packet.samples.length;i++){const q=mode==='fullNormals'?normalOverlay(packet.samples,packet.side,i,reverse,opts):mode==='fullEcho'?echoOverlay(packet.samples[i],reverse,opts):fullDepthOverlay(packet.samples,packet.side,i,reverse,opts,mode);data[i*4]=q[0];data[i*4+1]=q[1];data[i*4+2]=q[2];data[i*4+3]=255*q[3];}}
// Entry for the frame on screen: exact capture, or the newest depth moved to that frame's camera.
function presentedDepth(e,now){
 const frame=window.phonevrFrameMatch,hit=pickDepth(depthHistory[e],frame?.serials?.[e]||0,now),cached=liveDepthCache[e];
 const mode=el('liveDepth').value,reverse=el('liveDepthReverse').checked;
 if(!hit||hit.entry.mode!==mode||hit.entry.reverse!==reverse||hit.entry.key!==liveDepthOptions().key){depthSyncStatus='unmatched';return cached;}
 const entry=hit.entry,camera=frame?.cameras?.[e];
 const move=!hit.exact&&entry.camera&&validCamera(camera)&&cameraMoved(entry.camera,camera);
 depthSyncStatus=hit.exact?'exact frame':move?'camera aligned':entry.camera&&validCamera(camera)?'static camera':'approximate';
 if(!move&&mode!=='fullEcho')return entry;
 const samples=move?alignDepth(entry.samples,entry.side,entry.planes,reverse,entry.camera,camera):entry.samples;if(!samples)return entry;
 const canvas=entry.aligned||(entry.aligned=document.createElement('canvas'));canvas.width=canvas.height=entry.side;
 const c=canvas.getContext('2d'),im=c.createImageData(entry.side,entry.side),opts=liveDepthOptions();opts.planes=entry.planes;opts.camera=move?camera:entry.camera;opts.now=now;
 paintDepthPixels(im.data,{samples,side:entry.side},reverse,opts,mode);c.putImageData(im,0,0);
 return {...entry,canvas,samples};
}
// World-space surface normals from calibrated depth differences, on the nearer side of edges.
function surfaceNormal(samples,n,i,reverse,planes,camera){
 if(!validCamera(camera))return null;
 const x=i%n,y=Math.floor(i/n);if(x===0||y===0||x===n-1||y===n-1)return null;
 const point=j=>{const d=rawDistance(samples[j],planes,reverse);if(!Number.isFinite(d))return null;const r=cameraRay(camera,(j%n+.5)/n,(Math.floor(j/n)+.5)/n);return [r[0]*d,r[1]*d,d];};
 const c=point(i),l=point(i-1),r=point(i+1),u=point(i-n),d=point(i+n);if(!c||!l||!r||!u||!d)return null;
 const sub=(a,b)=>a.map((v,k)=>v-b[k]);
 const h=Math.abs(l[2]-c[2])<Math.abs(r[2]-c[2])?sub(c,l):sub(r,c),v=Math.abs(u[2]-c[2])<Math.abs(d[2]-c[2])?sub(u,c):sub(c,d);
 if(Math.max(Math.abs(h[2]),Math.abs(v[2]))>c[2]*.5)return null; // both sides are discontinuous
 let m=[h[1]*v[2]-h[2]*v[1],h[2]*v[0]-h[0]*v[2],h[0]*v[1]-h[1]*v[0]];const len=Math.hypot(...m);if(!(len>0))return null;
 const s=m[0]*c[0]+m[1]*c[1]+m[2]*c[2]>0?-1/len:1/len;m=m.map(k=>k*s); // face the camera
 return [0,1,2].map(k=>m[0]*camera[k*3]+m[1]*camera[k*3+1]+m[2]*camera[k*3+2]);
}
function normalOverlay(samples,n,i,reverse,opts){const m=surfaceNormal(samples,n,i,reverse,opts.planes,opts.camera);return m?[127.5*(m[0]+1),127.5*(m[1]+1),127.5*(m[2]+1),Math.max(0,Math.min(1,opts.strength||0))*.8]:[0,0,0,0];}
// A pulse travels outward over visible geometry; fainter with distance. Visual effect, not acoustics.
function echoOverlay(raw,reverse,opts){
 const d=rawDistance(raw,opts.planes,reverse);if(!Number.isFinite(d)||d>4096)return [0,0,0,0];
 const front=((Number.isFinite(opts.now)?opts.now:0)/1000*1600)%4096,behind=front-d;
 const pulse=behind>=0?Math.exp(-behind/220):Math.exp(-((behind/40)**2));
 return [90,215,255,Math.max(0,Math.min(1,opts.strength||0))*pulse*(1-.75*d/4096)];
}
// Persistent voxel map built from calibrated depth, bounded in size and age.
const spatialMap=new Map(),mapCell=64,mapLimit=20000,mapAge=60000;
function mapDepth(map,entry,now,reverse){
 if(!entry.camera||!validDepthPlanes(entry.planes))return 0;
 const n=entry.side,step=Math.max(1,n/32);let added=0;
 for(let y=0;y<n;y+=step)for(let x=0;x<n;x+=step){
  const d=rawDistance(entry.samples[y*n+x],entry.planes,reverse);if(!Number.isFinite(d)||d>4096)continue;
  const r=cameraRay(entry.camera,(x+.5)/n,(y+.5)/n),p=viewToWorld(entry.camera,[r[0]*d,r[1]*d,d]),cell=p.map(v=>Math.floor(v/mapCell)),key=cell.join(',');
  map.delete(key);map.set(key,{cell,at:now});added++; // reinsertion keeps oldest first
 }
 for(const [key,v] of map){if(map.size<=mapLimit&&now-v.at<=mapAge)break;map.delete(key);}
 return added;
}
function mapPoint(camera,cell,range){
 const p=cell.map(v=>(v+.5)*mapCell),dx=p[0]-camera[9],dy=p[1]-camera[10],len=Math.hypot(camera[2],camera[5]);if(len<.05)return null;
 const fx=camera[2]/len,fy=camera[5]/len,forward=(dx*fx+dy*fy)/range,right=(dx*fy-dy*fx)/range;
 return Math.hypot(forward,right)<=1?[right,forward,p[2]-camera[11]]:null;
}
function drawSpatialMap(c,x,y,size,camera,now){
 c.save();c.fillStyle='#000c';c.fillRect(x,y,size,size);
 if(validCamera(camera))for(const v of spatialMap.values()){
  const p=mapPoint(camera,v.cell,2048);if(!p||now-v.at>mapAge)continue;
  c.globalAlpha=Math.max(.15,1-(now-v.at)/mapAge);c.fillStyle=p[2]>64?'#ffb066':p[2]<-192?'#5588ff':'#66e0b0';
  c.fillRect(x+size*(.5+p[0]*.5),y+size*(.5-p[1]*.5),Math.max(1.5,size*mapCell/4096),Math.max(1.5,size*mapCell/4096));
 }
 c.globalAlpha=1;c.fillStyle='#fff';c.fillRect(x+size/2-2,y+size/2-2,4,4);c.restore();
}
// ---- Overscan and reprojection with captured projection ----
function overscanScale(){return 1+Math.max(0,Math.min(.3,Number(nativeOverscan)||0));}
function croppedFrustum(camera,scale){
 if(!validCamera(camera)||!(scale>=1))return null;
 const cx=(camera[12]+camera[13])/2,cy=(camera[14]+camera[15])/2,w=(camera[13]-camera[12])/2/scale,h=(camera[15]-camera[14])/2/scale;return [cx-w,cx+w,cy-h,cy+h];
}
// Device axes are X right, Y up, Z toward the viewer; image camera is X right, Y down, Z forward.
function headWarp(render,current){
 if(![render,current].every(q=>Array.isArray(q)&&q.length===4&&q.every(Number.isFinite)&&Math.abs(Math.hypot(...q)-1)<.1))return null;
 const v=qlog(qmul(qinv(qnorm(render)),qnorm(current)));return Math.hypot(...v)>.35?null:qexp([v[0],-v[1],-v[2]]);
}
// ---- Trails left by moving actors ----
const actorTrails=new Map(),trailAge=30000;
function updateTrails(history,actors,now){
 for(const a of actors.slice(0,64)){
  if(!a||!Number.isInteger(a.id)||a.id<=0||![a.x,a.y,a.z].every(Number.isFinite))continue;
  const trail=history.get(a.id)||[],last=trail[trail.length-1];
  if(last&&Math.hypot(a.x-last.x,a.y-last.y,a.z-last.z)<64){history.set(a.id,trail);continue;}
  const effort=a.tracked===true&&Number.isFinite(a.speed)?Math.max(0,Math.min(1,a.speed/350)):0;
  trail.push({x:a.x,y:a.y,z:a.z,at:now,heat:.4+.6*effort});if(trail.length>40)trail.shift();history.set(a.id,trail);
 }
 for(const [id,trail] of history){while(trail.length&&now-trail[0].at>trailAge)trail.shift();if(!trail.length)history.delete(id);}
 while(history.size>64)history.delete(history.keys().next().value);
}
function trailObjects(history,player,now,kind){
 if(!Array.isArray(player)||player.length!==4||!player.every(Number.isFinite))return [];
 const out=[],[px,py,pz,yaw]=player,s=Math.sin(yaw),k=Math.cos(yaw);
 for(const trail of history.values())for(const p of trail){const x=p.x-px,y=p.y-py,z=p.z-pz;out.push({x:p.x,y:p.y,z:p.z,right:x*k-y*s,forward:x*s+y*k,distance:Math.hypot(x,y,z),speed:0,approach:0,acceleration:0,trail:kind,age:now-p.at,heat:p.heat});}
 return out;
}
function trailSignal(a){
 if(!Number.isFinite(a.age)||a.age<0||a.age>trailAge)return [0,'#ffffff'];
 return a.trail==='heat'?[a.heat*Math.exp(-a.age/8000),'#ff7744']:[(1-a.age/trailAge)/(1+(a.distance/900)**2),'#88dd77'];
}
// ---- Additional game signals ----
let worldTraps=[],worldSounds=[],worldPlayer=null,autoMode='environment',autoSince=-Infinity;
const detailModes=['auto','traps','soundEvents','creatureKind','scentTrail','heatTrail','material','sunDirection','attention','intent','gait','environment','context'];
function contextMode(conditions,actors){
 if(conditions?.combat===true||actors.some(a=>a.hostile===true&&(a.targetsPlayer===true||a.attack===1)))return 'context';
 if(conditions?.interior===true)return 'traps';
 if(['rain','snow','rain-snow'].includes(conditions?.weather))return 'movementSound';
 const hour=conditions?.gameHour;if(Number.isFinite(hour)&&(hour<6||hour>=20))return 'attention';
 return 'environment';
}
// Escalate to combat immediately; hold other choices for three seconds to avoid flicker.
function updateAutoMode(conditions,actors,now){const next=contextMode(conditions,actors);if(next!==autoMode&&(next==='context'||now-autoSince>=3000)){autoMode=next;autoSince=now;}return autoMode;}
function worldModeNow(){const mode=el('worldMode').value;return mode==='auto'?autoMode:mode;}
function extraObjects(mode){return mode==='traps'?worldTraps:mode==='soundEvents'?worldSounds:mode==='scentTrail'?trailObjects(actorTrails,worldPlayer,performance.now(),'scent'):mode==='heatTrail'?trailObjects(actorTrails,worldPlayer,performance.now(),'heat'):null;}
//)HTML",R"HTML(
function signalFor(a,mode){return extraSignal(a,mode)||worldSignal(a,mode);}
function extraSignal(a,mode){
 if(mode==='scentTrail'||mode==='heatTrail')return trailSignal(a);
 if(mode==='traps')return a.trap?[Number.isFinite(a.distance)?Math.max(.2,1-a.distance/2048):0,a.trap==='hazard'?'#ff5522':'#ffcc22']:[0,'#ffffff'];
 if(mode==='soundEvents'){const age=a.ageMs;if(!a.sound||!Number.isFinite(age)||age<0||age>2500)return [0,'#ffffff'];return [(1-age/2500)/(1+(a.distance/1800)**2),{voice:'#ff66cc',spell:'#aa77ff',swing:'#ffaa55',bow:'#ffee77'}[a.sound]||'#88ccff'];}
 if(mode==='creatureKind'){const color={dragon:'#ff3344',undead:'#99aaff',construct:'#ddaa55',daedra:'#dd44cc',animal:'#88dd66',creature:'#55ccaa',person:'#ffddaa'}[a.kind];return color?[.85,color]:[.25,'#888888'];}
 return null;
}
function nativeGait(a){
 const known={sleep:[.15,'#6677aa'],sit:[.2,'#888888'],still:[.2,'#777777'],sneak:[.7,'#cc88ff'],walk:[.45,'#55ddaa'],run:[.75,'#ff9955'],sprint:[1,'#ff5544'],swim:[.6,'#55aaff'],fly:[.9,'#aa88ff']};
 return Object.hasOwn(known,a?.state)?known[a.state]:null;
}
// Skyrim detection level: positive means detected; about -30..0 is a developing suspicion.
function detectionSignal(level){if(!Number.isFinite(level))return null;return level>0?[Math.min(1,.6+level/100),'#ff5544']:[Math.max(0,.55*(1+level/30)),'#ffdd66'];}
function lightBrightness(a){return a?.light===true&&a.radius>0&&Number.isFinite(a.fade)&&Number.isFinite(a.distance)?Math.max(0,Math.min(1,a.fade*Math.max(0,1-(a.distance/a.radius)**2))):null;}
function sunLabel(sun){
 if(!Array.isArray(sun)||sun.length!==3||!sun.every(Number.isFinite)||Math.abs(Math.hypot(...sun)-1)>.05)return '';
 const height=Math.round(Math.asin(Math.max(-1,Math.min(1,sun[2])))*180/Math.PI),angle=Math.atan2(sun[0],sun[1])*180/Math.PI;
 return height<=0?'Sun: below the horizon':'Sun: '+['ahead','ahead right','right','behind right','behind','behind left','left','ahead left'][(Math.round(angle/45)+8)%8]+', '+height+'° high';
}
function sceneSummary(report){const m=Array.isArray(report?.materials)?report.materials:[],l=Array.isArray(report?.lights)?report.lights:[];return m.length+' materials ('+m.filter(x=>x.aimed===true).length+' on the object you are looking at) and '+l.length+' lights saved. Values come from the game and are not checked against it.';}
function materialLabel(material){return typeof material==='string'&&/^[a-z]{1,12}$/.test(material)?'Ground: '+material[0].toUpperCase()+material.slice(1):'';}
// ---- Tracking axis calibration and drift ----
// Canonical device frame expected by the game: look up +X, look right -Y, tilt right -Z.
const identityAxes=[[0,1],[1,1],[2,1]];
function validAxes(a){return Array.isArray(a)&&a.length===3&&a.every(v=>Array.isArray(v)&&[0,1,2].includes(v[0])&&Math.abs(v[1])===1)&&new Set(a.map(v=>v[0])).size===3;}
function axesFromGestures(up,right,tilt){
 const expected=[1,-1,-1],axes=[];
 for(const [i,v] of [up,right,tilt].entries()){
  if(!Array.isArray(v)||v.length!==3||!v.every(Number.isFinite))return null;
  const size=Math.hypot(...v),k=v.reduce((m,x,j)=>Math.abs(x)>Math.abs(v[m])?j:m,0);
  if(size<.14||Math.abs(v[k])/size<.8)return null;axes.push([k,Math.sign(v[k])*expected[i]]);
 }
 return validAxes(axes)?axes:null;
}
function remapVector(v,axes){return v&&axes.map(([i,s])=>s*v[i]);}
function remapPose(q,axes){return axes.every(([i,s],k)=>i===k&&s===1)?q:qexp(remapVector(qlog(q),axes));}
let trackAxes=identityAxes;try{const a=JSON.parse(localStorage.getItem('phonevr-track-axes'));if(validAxes(a))trackAxes=a;}catch{}
// Ease the forward direction toward a nearly still, nearly centered head. Rate in degrees per minute.
function driftStep(base,pose,rate,velocity,dt){
 if(!(rate>0)||!base||!pose||!Number.isFinite(dt)||dt<=0||dt>250||!velocity||Math.hypot(...velocity)>.00004)return base;
 const yaw=qlog(qmul(qinv(base),pose))[1];if(Math.abs(yaw)>.35)return base;
 const step=Math.min(Math.abs(yaw),rate*Math.PI/180/60000*dt);return step?qnorm(qmul(base,qexp([0,Math.sign(yaw)*step,0]))):base;
}
let axesBusy=false;
async function calibrateAxes(say){
 if(axesBusy)return;if(!trackingOn||!lastPose)throw Error('Enable tracking first');axesBusy=true;
 try{
  const wait=ms=>new Promise(r=>setTimeout(r,ms)),speak=text=>{say(text);try{speechSynthesis.cancel();speechSynthesis.speak(new SpeechSynthesisUtterance(text));}catch{}},moves=[];
  for(const text of ['look up','turn right','tilt your head right']){
   speak('Face forward');await wait(2500);const start=lastPose;speak('Now '+text+' and hold');await wait(3000);
   if(!start||!lastPose||performance.now()-lastSensor>250)throw Error('Sensor stopped during calibration');
   moves.push(qlog(qmul(qinv(start),lastPose)));
  }
  const axes=axesFromGestures(...moves);if(!axes)throw Error('Movements were unclear; axes unchanged');
  trackAxes=axes;localStorage.setItem('phonevr-track-axes',JSON.stringify(axes));speak('Axes calibrated. Face forward');await wait(2000);el('recenter').click();
 }finally{axesBusy=false;}
}
// ---- Native settings receipt and benchmark ----
function appliedDifferences(applied,settings){
 const out=[],near=(a,b)=>Number.isFinite(a)&&Math.abs(a-Number(b))<.001,check=(name,ok,actual,wanted)=>{if(!ok)out.push(name+': '+actual+' (requested '+wanted+')');};
 for(const k of ['width','height'])check(k,near(applied[k],settings[k]),applied[k],settings[k]);
 for(const k of ['separation','convergence','overscan'])if(settings[k]!==undefined)check(k,near(applied[k],settings[k]),applied[k],settings[k]);
 for(const side of ['left','right'])['yaw','pitch','roll','fov','x','y','z'].forEach((k,i)=>check(side+k,near(applied[side]?.[i],settings[side+k]),applied[side]?.[i],settings[side+k]));
 if(applied.active){check('quality',near(applied.quality,settings.quality),applied.quality,settings.quality);check('black',applied.black===settings.black,applied.black,settings.black);
  if(settings.rtcMode)for(const k of ['fps','bitrate'])check(k,settings.adaptive?applied[k]<=Number(settings[k]):near(applied[k],settings[k]),applied[k],settings[k]);}
 check('independent',applied.independent===settings.independent,applied.independent,settings.independent);
 return out;
}
function benchmarkSummary(first,last,seconds,latencies){
 const rate=(a,b,k)=>Number.isFinite(a?.[k])&&Number.isFinite(b?.[k])&&b[k]>=a[k]?(b[k]-a[k])/seconds:null,round=v=>v===null?null:Math.round(v*100)/100,cpu=rate(first.health,last.health,'processCpuTimeMs');
 return {seconds:round(seconds),pairsPerSecond:round(rate(first.applied,last.applied,'pairs')),encodedPerSecond:round(rate(first.applied,last.applied,'encodedPairs')),unsentPerSecond:round(rate(first.applied,last.applied,'unsentPairs')),rejectedPerSecond:round(rate(first.applied,last.applied,'rejectedPairs')),processCpuCores:cpu===null?null:round(cpu/1000),privateBytes:last.health?.processPrivateBytes??null,encoder:last.applied?.encoder??null,latencyP50Ms:percentile(latencies,.5),latencyP95Ms:percentile(latencies,.95),latencySamples:latencies.length};
}
// ---- Phone thermal pressure (Compute Pressure API where available) ----
let pressureCode=0;const pressureNames=['unavailable','nominal','fair','serious','critical'];
if(role==='headset'&&typeof PressureObserver==='function')try{Promise.resolve(new PressureObserver(r=>{pressureCode=Math.max(0,pressureNames.indexOf(r[r.length-1]?.state));}).observe('cpu',{sampleInterval:2000})).catch(()=>{});}catch{}
function pressureLabel(code){return pressureNames[code]||pressureNames[0];}
// ---- Controller lease ----
let controllerId='',leaseHeld=false;
if(role==='controller'){
 try{controllerId=sessionStorage.getItem('phonevr-controller')||'';}catch{}
 if(!/^[0-9a-f]{16}$/.test(controllerId)){controllerId=Array.from(crypto.getRandomValues(new Uint8Array(8)),b=>b.toString(16).padStart(2,'0')).join('');try{sessionStorage.setItem('phonevr-controller',controllerId);}catch{}}
 // Every controller write carries this page's lease identity.
 const nativeFetch=window.fetch.bind(window);window.fetch=(url,options)=>nativeFetch(options?.method==='POST'&&typeof url==='string'?withController(url,controllerId):url,options);
 const leaseStatus=document.createElement('p');remotePanel.prepend(leaseStatus);
 const claimLease=async take=>{try{const r=await fetch(remoteURL('/controller-lease','&take='+Number(take)),{method:'POST',cache:'no-store',signal:AbortSignal.timeout(2000)});leaseHeld=r.ok;leaseStatus.textContent=r.ok?'This page has control':r.status===423?'Another controller has control; this page is read-only':'Control status unavailable';}catch{leaseHeld=false;leaseStatus.textContent='Control status unavailable';}};
 remoteButton('Take control',()=>claimLease(true));claimLease(false);setInterval(()=>{if(!document.hidden||leaseHeld)claimLease(false);},2000);
 window.addEventListener('pagehide',()=>{try{navigator.sendBeacon(withController(remoteURL('/controller-lease','&release=1'),controllerId));}catch{}});
 remoteButton('Verify native settings',async()=>{const r=await api('/applied');if(!r.ok)throw Error('Native settings unavailable');const a=await r.json(),d=appliedDifferences(a,snapshot());actionStatus.textContent=(d.length?'Not applied: '+d.join('; '):'Native settings match')+' | encoder '+a.encoder+' | GPU NV12 '+(a.gpuNv12?'on':'off')+' | GPU depth '+(a.gpuDepth?'on':'off');});
//)HTML",R"HTML(
 remoteButton('Run 30 s benchmark',async()=>{
  const sample=async()=>{const [a,h]=await Promise.all([api('/applied'),api('/runtime-health')]);if(!a.ok||!h.ok)throw Error('Benchmark data unavailable');return {applied:await a.json(),health:await h.json()};};
  const first=await sample(),start=performance.now(),latencies=[];if(!first.applied.active)throw Error('Start the headset stream first');
  while(performance.now()-start<30000){await new Promise(r=>setTimeout(r,1000));if(remoteHead?.online&&remoteHead.latencyMs>0)latencies.push(remoteHead.latencyMs);actionStatus.textContent='Benchmark: '+Math.round((performance.now()-start)/1000)+' s';}
  const report=benchmarkSummary(first,await sample(),(performance.now()-start)/1000,latencies),url=URL.createObjectURL(new Blob([JSON.stringify(report,null,2)],{type:'application/json'})),a=document.createElement('a');a.href=url;a.download='phonevr-benchmark.json';a.click();setTimeout(()=>URL.revokeObjectURL(url),1000);
  actionStatus.textContent=Object.entries(report).map(([k,v])=>k+': '+(v??'n/a')).join(' | ');
 });
}else{
 remoteButton('Calibrate tracking axes',()=>calibrateAxes(text=>{actionStatus.textContent=text;}));
 remoteButton('Reset tracking axes',()=>{trackAxes=identityAxes;localStorage.removeItem('phonevr-track-axes');actionStatus.textContent='Default axes restored';});
 setInterval(connectControl,500);
}
function withController(url,id){const q=url.indexOf('?');return q<0?url+'?ctl='+id:url.slice(0,q+1)+'ctl='+id+'&'+url.slice(q+1);}
// Crop by the overscan the game is rendering, not the value merely requested.
let appliedBusy=false;setInterval(async()=>{if(role!=='headset'||!active||appliedBusy)return;appliedBusy=true;try{const r=await api('/applied');if(r.ok){const j=await r.json();nativeOverscan=j.overscan||0;noteApplied(j);}}catch{}finally{appliedBusy=false;}},1500);
// ---- v127: GPU motion estimation and frame interpolation ----
// Block matching on a 128-pixel-wide luminance image per eye. All intermediate textures keep the top row first.
const motionRadius=7;
function createMotionGPU(){
 const canvas=document.createElement('canvas'),gl=canvas.getContext('webgl2',{alpha:false,antialias:false,preserveDrawingBuffer:true});if(!gl)throw Error('WebGL2 unavailable');
 const vertex=`#version 300 es
 out vec2 uv;void main(){vec2 p=vec2(float((gl_VertexID<<1)&2),float(gl_VertexID&2));uv=p;gl_Position=vec4(p*2.-1.,0.,1.);}`;
 const link=fragment=>{const program=gl.createProgram();for(const [type,source] of [[gl.VERTEX_SHADER,vertex],[gl.FRAGMENT_SHADER,fragment]]){const sh=gl.createShader(type);gl.shaderSource(sh,source);gl.compileShader(sh);if(!gl.getShaderParameter(sh,gl.COMPILE_STATUS))throw Error(gl.getShaderInfoLog(sh));gl.attachShader(program,sh);gl.deleteShader(sh);}gl.linkProgram(program);if(!gl.getProgramParameter(program,gl.LINK_STATUS))throw Error(gl.getProgramInfoLog(program));return program;};
 const reduce=link(`#version 300 es
 precision highp float;in vec2 uv;out vec4 color;uniform sampler2D image;uniform vec2 size;
 void main(){float l=0.;for(int y=0;y<4;y++)for(int x=0;x<4;x++)l+=dot(texture(image,uv+(vec2(float(x),float(y))-1.5)/4./size).rgb,vec3(.2126,.7152,.0722));color=vec4(l/16.,0.,0.,1.);}`);
 const match=link(`#version 300 es
 precision highp float;out vec4 color;uniform sampler2D prev,cur;uniform ivec2 size;
 const int R=${motionRadius},W=2*R+1;
 float at(sampler2D s,ivec2 p,int x0){return texelFetch(s,ivec2(clamp(p.x,x0,x0+size.x/2-1),clamp(p.y,0,size.y-1)),0).r;}
 void main(){
  ivec2 c=ivec2(gl_FragCoord.xy)*8+4;int x0=c.x<size.x/2?0:size.x/2;
  float patchV[25];float mean=0.,sq=0.;
  for(int i=0;i<25;i++){float v=at(cur,c+ivec2(i%5-2,i/5-2),x0);patchV[i]=v;mean+=v;sq+=v*v;}
  float cost[W*W];float best=1e9;int bi=0;
  for(int k=0;k<W*W;k++){ivec2 d=ivec2(k%W-R,k/W-R);float s=0.;for(int i=0;i<25;i++)s+=abs(patchV[i]-at(prev,c-d+ivec2(i%5-2,i/5-2),x0));s+=.002*float(abs(d.x)+abs(d.y));cost[k]=s;if(s<best){best=s;bi=k;}}
  ivec2 b=ivec2(bi%W,bi/W);float second=1e9;
  for(int k=0;k<W*W;k++)if(abs(k%W-b.x)>1||abs(k/W-b.y)>1)second=min(second,cost[k]);
  bool edge=b.x==0||b.y==0||b.x==W-1||b.y==W-1;
  vec2 d=vec2(b-R);
  if(!edge){float l=cost[bi-1],r=cost[bi+1],u=cost[bi-W],w=cost[bi+W];// A perfect match has no sub-pixel part, whatever the neighbours cost.
   vec2 limit=best/max(vec2(1e-4),best+vec2(min(l,r),min(u,w)));d+=clamp(vec2((l-r)/max(1e-4,2.*(l-2.*best+r)),(u-w)/max(1e-4,2.*(u-2.*best+w))),-limit,limit);}
  bool ok=!edge&&best/25.<.12&&second-best>.08&&sq/25.-mean*mean/625.>.001;
  color=ok?vec4((d+8.)/16.,1.,1.):vec4(.5,.5,0.,1.);
 }`);
 const blend=link(`#version 300 es
 precision highp float;in vec2 uv;out vec4 color;uniform sampler2D prev,cur,flow;uniform vec2 size;uniform float t;
 vec3 eyeAt(sampler2D s,vec2 p,float e){return texture(s,vec2(clamp(p.x,e*.5+.001,e*.5+.499),clamp(p.y,.001,.999))).rgb;}
 void main(){vec2 p=vec2(uv.x,1.-uv.y);float e=p.x<.5?0.:1.;
  // Average trusted neighbouring blocks only.
  vec2 g=p*size/8.-.5,f0=floor(g),fr=g-f0;vec2 f=vec2(0);float n=0.;ivec2 fs=textureSize(flow,0);
  for(int k=0;k<4;k++){ivec2 o=ivec2(k&1,k>>1),q=ivec2(f0)+o;q.x=clamp(q.x,int(e)*fs.x/2,int(e)*fs.x/2+fs.x/2-1);q.y=clamp(q.y,0,fs.y-1);vec4 v=texelFetch(flow,q,0);float w=mix(1.-fr.x,fr.x,float(o.x))*mix(1.-fr.y,fr.y,float(o.y))*v.b;f+=w*(v.rg*16.-8.);n+=w;}
  f=n>.01?f/n/size:vec2(0);
  vec3 a=eyeAt(prev,p-t*f,e),b=eyeAt(cur,p+(1.-t)*f,e);
  // Disagreement means occlusion or a bad match: show the nearer real frame instead of a ghost.
  float bad=smoothstep(.12,.3,length(a-b));vec3 near=t<.5?eyeAt(prev,p,e):eyeAt(cur,p,e);
  color=vec4(mix(mix(a,b,t),near,bad),1.);}`);
 gl.bindVertexArray(gl.createVertexArray());
 const texture=filter=>{const x=gl.createTexture();gl.bindTexture(gl.TEXTURE_2D,x);for(const k of [gl.TEXTURE_MIN_FILTER,gl.TEXTURE_MAG_FILTER])gl.texParameteri(gl.TEXTURE_2D,k,filter);for(const k of [gl.TEXTURE_WRAP_S,gl.TEXTURE_WRAP_T])gl.texParameteri(gl.TEXTURE_2D,k,gl.CLAMP_TO_EDGE);return x;};
 let cur={color:texture(gl.LINEAR),luma:texture(gl.NEAREST)},prev={color:texture(gl.LINEAR),luma:texture(gl.NEAREST)},count=0,w=0,h=0,key='';
 const flow=texture(gl.NEAREST),fb=gl.createFramebuffer();
 const use=(program,target,tw,th,textures,ints={})=>{gl.useProgram(program);gl.bindFramebuffer(gl.FRAMEBUFFER,target?fb:null);if(target)gl.framebufferTexture2D(gl.FRAMEBUFFER,gl.COLOR_ATTACHMENT0,gl.TEXTURE_2D,target,0);gl.viewport(0,0,tw,th);Object.entries(textures).forEach(([name,x],i)=>{gl.activeTexture(gl.TEXTURE0+i);gl.bindTexture(gl.TEXTURE_2D,x);gl.uniform1i(gl.getUniformLocation(program,name),i);});};
 return {
  // Returns false until two frames of the same size exist.
  push(img,iw,ih){
   if(gl.isContextLost())throw Error('GPU context lost');
   if(key!==iw+'x'+ih){key=iw+'x'+ih;count=0;w=256;h=Math.max(48,Math.min(256,Math.round(256*ih/iw/8)*8));canvas.width=iw;canvas.height=ih;gl.activeTexture(gl.TEXTURE0);for(const [x,tw,th] of [[cur.luma,w,h],[prev.luma,w,h],[flow,w/8,h/8]]){gl.bindTexture(gl.TEXTURE_2D,x);gl.texImage2D(gl.TEXTURE_2D,0,gl.RGBA8,tw,th,0,gl.RGBA,gl.UNSIGNED_BYTE,null);}}
   [cur,prev]=[prev,cur];gl.activeTexture(gl.TEXTURE0);gl.bindTexture(gl.TEXTURE_2D,cur.color);gl.texImage2D(gl.TEXTURE_2D,0,gl.RGBA,gl.RGBA,gl.UNSIGNED_BYTE,img);
   use(reduce,cur.luma,w,h,{image:cur.color});gl.uniform2f(gl.getUniformLocation(reduce,'size'),w,h);gl.drawArrays(gl.TRIANGLES,0,3);
   if(++count<2)return false;
   use(match,flow,w/8,h/8,{prev:prev.luma,cur:cur.luma});gl.uniform2i(gl.getUniformLocation(match,'size'),w,h);gl.drawArrays(gl.TRIANGLES,0,3);
   if(gl.getError()!==gl.NO_ERROR)throw Error('Motion estimation failed');return true;
  },
  // Displacements in fractions of one eye image, previous to current.
  vectors(){gl.bindFramebuffer(gl.FRAMEBUFFER,fb);gl.framebufferTexture2D(gl.FRAMEBUFFER,gl.COLOR_ATTACHMENT0,gl.TEXTURE_2D,flow,0);const d=new Uint8Array(w*h/16);gl.readPixels(0,0,w/8,h/8,gl.RGBA,gl.UNSIGNED_BYTE,d);return decodeMotion(d,w/8,h/8);},
  blend(t){use(blend,null,canvas.width,canvas.height,{prev:prev.color,cur:cur.color,flow});gl.uniform2f(gl.getUniformLocation(blend,'size'),w,h);gl.uniform1f(gl.getUniformLocation(blend,'t'),t);gl.drawArrays(gl.TRIANGLES,0,3);if(gl.getError()!==gl.NO_ERROR)throw Error('Interpolation failed');return canvas;},
  reset(){count=0;}
 };
}
function decodeMotion(data,cols,rows){
 const eyes=[[],[]],half=cols/2;
 for(let y=0;y<rows;y++)for(let x=0;x<cols;x++){const i=(y*cols+x)*4;if(data[i+2]<128)continue;eyes[x<half?0:1].push({x:(x%half+.5)/half,y:(y+.5)/rows,dx:(data[i]/255*16-8)/(half*8),dy:(data[i+1]/255*16-8)/(rows*8)});}
 return eyes;
}
let flowGPU=null,flowGPUFailed=false,flowGPUAt=0,flowGPUEyes=null,flowGPUStamp=null;
// Shared by both eyes: one upload and one readback per analysed frame. Null means use the CPU estimator.
function gpuFlow(img,a,e,dt){
 if(flowGPUFailed||!el('gpu').checked)return null;
 try{
  const now=performance.now(),stamp=img instanceof HTMLVideoElement?img.currentTime:null;
//)HTML",R"HTML(
  if(e===0||!flowGPUEyes||stamp!==flowGPUStamp){flowGPU=flowGPU||createMotionGPU();if(now-flowGPUAt>500)flowGPU.reset();const ready=flowGPU.push(img,a[0]*2,a[1]);flowGPUEyes=ready?flowGPU.vectors():[[],[]];flowGPUAt=now;flowGPUStamp=stamp;}
  return dt>=.015&&dt<=.5?flowGPUEyes[e].map(v=>({x:v.x,y:v.y,vx:v.dx/dt,vy:v.dy/dt,acc:null})):[];
 }catch(err){flowGPUFailed=true;flowGPU=null;return null;}
}
// Interpolation shows the previous frame while moving to the newest one: one frame of extra latency.
let interpolator=null,interpolationFailed=false,interpolation={at:0,interval:0,ready:false,done:true,stamp:null};
function interpolationPhase(state,now){return state.ready&&state.interval>=10&&state.interval<=150?Math.max(0,Math.min(1,(now-state.at)/state.interval)):1;}
// Pauses restart the average instead of poisoning it.
function smoothInterval(previous,gap){return gap>150?0:previous?previous*.8+gap*.2:gap;}
function interpolationWanted(){return el('frameInterpolation').checked&&!el('rollReproject').checked&&!interpolationFailed;}
function interpolationPending(){return interpolationWanted()&&interpolation.ready&&!interpolation.done;}
function interpolatedSource(video,a){
 if(!interpolationWanted()){interpolation.ready=false;interpolation.stamp=null;return video;}
 try{
  const now=performance.now();interpolator=interpolator||createMotionGPU();
  if(video.currentTime!==interpolation.stamp){const gap=now-interpolation.at;if(gap>500)interpolator.reset();interpolation={at:now,interval:smoothInterval(interpolation.interval,gap),ready:interpolator.push(video,a[0]*2,a[1]),done:false,stamp:video.currentTime};}
  const t=interpolationPhase(interpolation,now);interpolation.done=t>=1;return interpolation.ready&&t<1?interpolator.blend(t):video;
 }catch(err){interpolationFailed=true;interpolator=null;statusText('Frame interpolation unavailable: '+err.message);return video;}
}
// ---- Depth-aware positional reprojection ----
let depthWarpGPU=null,depthWarpFailed=false;const cameraTrack=[];
function depthWarpWanted(){return el('depthReproject').checked&&el('perspectiveReproject').checked&&el('rollReproject').checked&&!depthWarpFailed;}
function noteCameras(track,frame){
 const last=track[track.length-1];if(!frame?.cameras?.every(validCamera)||!Number.isFinite(frame.captureMs)||last&&last.sequence===frame.sequence&&last.generation===frame.generation)return;
 if(last&&last.generation!==frame.generation)track.length=0;track.push(frame);if(track.length>2)track.shift();
}
// Expected eye movement since capture, in the captured camera's image axes (X right, Y down, Z forward).
function motionOffset(track,e,ageMs){
 if(track.length<2||!Number.isFinite(ageMs)||ageMs<=0)return [0,0,0];
 const [a,b]=track,dt=b.captureMs-a.captureMs;if(dt<5||dt>250)return [0,0,0];
 const p=a.cameras[e],c=b.cameras[e],v=[9,10,11].map(i=>(c[i]-p[i])/dt);if(Math.hypot(...v)>2)return [0,0,0]; // teleport or cut
 const d=v.map(x=>x*Math.min(100,ageMs)),along=i=>d[0]*c[i]+d[1]*c[3+i]+d[2]*c[6+i];return [along(0),-along(1),along(2)];
}
function createDepthWarpGPU(){
 const canvas=document.createElement('canvas'),gl=canvas.getContext('webgl2',{alpha:false,antialias:false,depth:true,preserveDrawingBuffer:true});if(!gl)throw Error('WebGL2 unavailable');
 const cells=64,program=gl.createProgram();
 for(const [type,source] of [[gl.VERTEX_SHADER,`#version 300 es
 precision highp float;uniform highp sampler2D depth;uniform vec4 q,frustum;uniform vec3 move;uniform float crop;out vec2 uv;
 void main(){int c=gl_VertexID/6,k=gl_VertexID%6;ivec2 o=ivec2(k==1||k==2||k==4?1:0,k==2||k==4||k==5?1:0);
  uv=vec2(ivec2(c%${cells},c/${cells})+o)/${cells}.;ivec2 n=textureSize(depth,0);vec2 g=(.5+(uv-.5)/crop)*vec2(n)-.5;float d=1e9;
  for(int i=0;i<4;i++)d=min(d,texelFetch(depth,clamp(ivec2(floor(g))+ivec2(i&1,i>>1),ivec2(0),n-1),0).r); // foreground wins at edges
  vec3 p=vec3(mix(frustum.x,frustum.y,uv.x),-mix(frustum.w,frustum.z,uv.y),1.)*d-move;
  p+=2.*cross(-q.yzw,cross(-q.yzw,p)+q.x*p);
  gl_Position=vec4(2.*(p.x-frustum.x*p.z)/(frustum.y-frustum.x)-p.z,2.*(-p.y-frustum.z*p.z)/(frustum.w-frustum.z)-p.z,p.z-2.,p.z);}`],[gl.FRAGMENT_SHADER,`#version 300 es
 precision highp float;in vec2 uv;out vec4 color;uniform sampler2D image;void main(){color=vec4(texture(image,uv).rgb,1.);}`]]){const sh=gl.createShader(type);gl.shaderSource(sh,source);gl.compileShader(sh);if(!gl.getShaderParameter(sh,gl.COMPILE_STATUS))throw Error(gl.getShaderInfoLog(sh));gl.attachShader(program,sh);gl.deleteShader(sh);}
 gl.linkProgram(program);if(!gl.getProgramParameter(program,gl.LINK_STATUS))throw Error(gl.getProgramInfoLog(program));gl.useProgram(program);gl.bindVertexArray(gl.createVertexArray());gl.enable(gl.DEPTH_TEST);
 const texture=filter=>{const x=gl.createTexture();gl.bindTexture(gl.TEXTURE_2D,x);for(const k of [gl.TEXTURE_MIN_FILTER,gl.TEXTURE_MAG_FILTER])gl.texParameteri(gl.TEXTURE_2D,k,filter);for(const k of [gl.TEXTURE_WRAP_S,gl.TEXTURE_WRAP_T])gl.texParameteri(gl.TEXTURE_2D,k,gl.CLAMP_TO_EDGE);return x;},color=texture(gl.LINEAR),depth=texture(gl.NEAREST),loc=k=>gl.getUniformLocation(program,k);
 gl.uniform1i(loc('image'),0);gl.uniform1i(loc('depth'),1);
 return (img,distances,n,q,frustum,move,crop)=>{
  if(gl.isContextLost())throw Error('GPU context lost');canvas.width=img.width;canvas.height=img.height;gl.viewport(0,0,canvas.width,canvas.height);
  gl.activeTexture(gl.TEXTURE0);gl.bindTexture(gl.TEXTURE_2D,color);gl.texImage2D(gl.TEXTURE_2D,0,gl.RGBA,gl.RGBA,gl.UNSIGNED_BYTE,img);
  gl.activeTexture(gl.TEXTURE1);gl.bindTexture(gl.TEXTURE_2D,depth);gl.texImage2D(gl.TEXTURE_2D,0,gl.R32F,n,n,0,gl.RED,gl.FLOAT,distances);
  gl.uniform4fv(loc('q'),q);gl.uniform4fv(loc('frustum'),frustum);gl.uniform3fv(loc('move'),move);gl.uniform1f(loc('crop'),crop);
  gl.clearColor(0,0,0,1);gl.clear(gl.COLOR_BUFFER_BIT|gl.DEPTH_BUFFER_BIT);gl.drawArrays(gl.TRIANGLES,0,6*cells*cells);if(gl.getError()!==gl.NO_ERROR)throw Error('Depth warp failed');return canvas;
 };
}
// Null falls back to rotation-only reprojection.
function depthWarped(eye,e,q,frustum,camera,move,now){
 const hit=pickDepth(depthHistory[e],window.phonevrFrameMatch?.serials?.[e]||0,now);if(!hit||!validDepthPlanes(hit.entry.planes))return null;
 const entry=hit.entry,reverse=el('liveDepthReverse').checked,samples=hit.exact||!cameraMoved(entry.camera,camera)?entry.samples:alignDepth(entry.samples,entry.side,entry.planes,reverse,entry.camera,camera);if(!samples)return null;
 const distances=Float32Array.from(samples,raw=>{const d=rawDistance(raw,entry.planes,reverse);return Number.isFinite(d)?d:1e5;});
 try{depthWarpGPU=depthWarpGPU||createDepthWarpGPU();return depthWarpGPU(eye,distances,entry.side,q,frustum,move,overscanScale());}catch(err){depthWarpFailed=true;depthWarpGPU=null;return null;}
}
// ---- Head position: neck model or WebXR ----
// Metres in the recentered head frame: X right, Y up, Z back.
const neckToEyes=[0,.1,-.08];let xrSession=null,xrPosition=null,xrBase=null;
function rotateVector(q,v){return qmul(qmul(q,[0,...v]),qinv(q)).slice(1);}
function neckOffset(q){return rotateVector(q,neckToEyes).map((v,i)=>v-neckToEyes[i]);}
function roomOffset(base,origin,position){return base&&origin&&position?rotateVector(qinv(base),position.map((v,i)=>v-origin[i])):null;}
function headPosition(q){
 const p=xrSession?roomOffset(basePose,xrBase,xrPosition):el('neckModel').checked?neckOffset(q):null;
 return p&&p.every(Number.isFinite)?p.map(v=>Math.max(-1,Math.min(1,v))):null;
}
function acceptXR(orientation,position,now){
 priorSensor=lastPose;priorTime=lastSensor;lastSensor=now;lastPose=qnorm([orientation.w,orientation.x,orientation.y,orientation.z]);xrPosition=[position.x,position.y,position.z];
 angularRate=angularVelocity(priorSensor,lastPose,lastSensor-priorTime,angularRate);if(!basePose){basePose=lastPose;xrBase=xrPosition;}if(!xrBase)xrBase=xrPosition;
}
async function toggleXR(say){
 if(xrSession){await xrSession.end();return;}
 if(!isSecureContext||!navigator.xr||!await navigator.xr.isSessionSupported('immersive-ar'))throw Error('WebXR position tracking is unavailable in this browser');
 const session=await navigator.xr.requestSession('immersive-ar',{requiredFeatures:['local','dom-overlay'],domOverlay:{root:document.body}});
 try{
  const gl=document.createElement('canvas').getContext('webgl2',{xrCompatible:true});await gl.makeXRCompatible();session.updateRenderState({baseLayer:new XRWebGLLayer(session,gl)});
  const space=await session.requestReferenceSpace('local');
  if(trackingOn)window.removeEventListener('deviceorientation',sensor);
  resetTracking();trackingOn=true;basePose=null;lastPose=null;xrBase=xrPosition=null;xrSession=session;
  const frame=(at,f)=>{if(xrSession!==session)return;session.requestAnimationFrame(frame);const p=f.getViewerPose(space);if(p&&!p.emulatedPosition)acceptXR(p.transform.orientation,p.transform.position,performance.now());};
  session.addEventListener('end',()=>{xrSession=null;xrBase=xrPosition=null;trackingOn=false;basePose=null;lastPose=null;resetTracking();el('trackingStatus').textContent='Position tracking ended; enable tracking again for rotation';});
//)HTML",R"HTML(
  session.requestAnimationFrame(frame);say('Position tracking active; keep the rear camera uncovered');
 }catch(e){xrSession=null;await session.end().catch(()=>{});throw e;}
}
el('recenter').addEventListener('click',()=>{xrBase=xrPosition;});
if(role==='headset')remoteButton('Start or stop position tracking (WebXR)',()=>toggleXR(text=>{actionStatus.textContent=text;}));
// ---- Actor shapes from depth ----
function objectMaskMode(mode){return mode==='fullObjects'||mode==='fullThermal';}
// Label each depth cell with the actor whose upright volume contains it (index + 1, 0 = none).
function actorCells(samples,n,planes,reverse,camera,actors){
 const out=new Uint8Array(n*n);if(!validCamera(camera)||!validDepthPlanes(planes))return out;
 const volumes=actors.slice(0,64).map((a,i)=>({...a,i})).filter(a=>a.radius>0&&a.height>0&&[a.x,a.y,a.z].every(Number.isFinite));if(!volumes.length)return out;
 for(let j=0;j<n*n;j++){
  const d=rawDistance(samples[j],planes,reverse);if(!Number.isFinite(d)||d>4500)continue;
  const r=cameraRay(camera,(j%n+.5)/n,(Math.floor(j/n)+.5)/n),p=viewToWorld(camera,[r[0]*d,r[1]*d,d]);let best=1;
  for(const a of volumes){const side=Math.hypot(p[0]-a.x,p[1]-a.y)/(a.radius*1.2),up=(p[2]-a.z)/(a.height*1.1);if(up<.02||up>1||side>=best)continue;best=side;out[j]=a.i+1;}
 }
 return out;
}
function actorHeat(a){
 const base={undead:.15,construct:.2,daedra:.75,dragon:1}[a.kind]??.8;
 return Math.max(0,Math.min(1,base+(base>.5?.2*Math.min(1,(a.speed||0)/350)+(a.combat===true?.05:0):0)));
}
function heatColor(h){h=Math.max(0,Math.min(1,h));return [255*Math.min(1,h*2),255*Math.max(0,h*1.6-.6),255*Math.max(0,h<.35?.25+h:.6-h*1.7)+(h>.9?(h-.9)*2000:0)].map(v=>Math.max(0,Math.min(255,Math.round(v))));}
function paintActors(data,packet,reverse,opts,mode,actors){
 const n=packet.side,cells=actorCells(packet.samples,n,opts.planes,reverse,opts.camera,actors),alpha=255*Math.max(0,Math.min(1,opts.strength||0));
 for(let i=0;i<n*n;i++){
  const a=actors[cells[i]-1];let color=null;
  if(mode==='fullThermal'){const d=rawDistance(packet.samples[i],opts.planes,reverse);color=heatColor(a?actorHeat(a):.12*Math.exp(-(Number.isFinite(d)?d:1e5)/3000));}
  else if(a){color=a.hostile===true?[255,70,50]:{undead:[150,170,255],construct:[220,170,85],animal:[136,221,102],dragon:[255,51,68]}[a.kind]||[255,221,170];const edge=[-1,1,-n,n].some(k=>cells[i+k]!==cells[i]);if(!edge)color=color.map(v=>v*.6);}
  data[i*4]=color?color[0]:0;data[i*4+1]=color?color[1]:0;data[i*4+2]=color?color[2]:0;data[i*4+3]=color?alpha*(mode==='fullThermal'?.85:.6):0;
 }
}
// An actor with visible cells is not hidden, even when its anchor point is behind something.
function actorVisible(entry,actor,reverse){
 if(!entry?.camera||!(actor.radius>0)||performance.now()-entry.at+entry.age>250)return false;
 if(entry.cellsAt!==worldAt){entry.cellsAt=worldAt;entry.cells=actorCells(entry.samples,entry.side,entry.planes,reverse,entry.camera,worldActors);}
 const id=worldActors.indexOf(actor)+1;let seen=0;if(id)for(const v of entry.cells)if(v===id&&++seen>=2)return true;return false;
}
function sourceActor(actor){return worldActors.find(a=>a.id===actor.id&&a.id>0)||actor;}
// ---- Stereo consistency, stage timing and drop attribution ----
function stereoConsistency(cameras,separation){
 if(!cameras?.every(validCamera))return null;const [l,r]=cameras,d=[9,10,11].map(i=>r[i]-l[i]),along=i=>d[0]*l[i]+d[1]*l[3+i]+d[2]*l[6+i];
 let trace=0;for(let i=0;i<9;i++)trace+=l[i]*r[i];const degrees=Math.acos(Math.max(-1,Math.min(1,(trace-1)/2)))*180/Math.PI,out={baseline:Math.abs(along(0)),vertical:Math.abs(along(1)),forward:Math.abs(along(2)),degrees};
 out.ok=(!Number.isFinite(separation)||Math.abs(out.baseline-Math.abs(separation))<=1)&&out.vertical<=1&&out.forward<=2&&degrees<=1;return out;
}
const stageSamples={capture:[],network:[],display:[]};
function stageTimes(sync,f,m){
 if(!sync||!f||![f.captureMs,f.sentMs,m?.receiveTime,m?.expectedDisplayTime].every(Number.isFinite))return null;
 const out={capture:f.sentMs-f.captureMs,network:m.receiveTime+sync.offset-f.sentMs,display:m.expectedDisplayTime-m.receiveTime};
 // The offset is uncertain by half the round trip, so a slightly negative network time means zero.
 if(out.network<0&&out.network>=-sync.rtt/2-1)out.network=0;return Object.values(out).every(v=>v>=0&&v<=10000)?out:null;
}
function recordStages(value){if(value)for(const k in stageSamples){stageSamples[k].push(value[k]);if(stageSamples[k].length>240)stageSamples[k].shift();}}
function stageLabel(){return stageSamples.capture.length?'stages p50: '+Object.entries(stageSamples).map(([k,v])=>k+' '+percentile(v,.5).toFixed(0)).join(' / ')+' ms':'';}
// Where stereo pairs were lost between two counter samples.
function dropAttribution(a,b){
 if(!a||!b||!['pairs','encodedPairs','unsentPairs','rejectedPairs','presented'].every(k=>Number.isFinite(a[k])&&Number.isFinite(b[k])&&b[k]>=a[k]))return null;
 const d=k=>b[k]-a[k];return {stereo:d('rejectedPairs'),pacing:Math.max(0,d('pairs')-d('encodedPairs')-d('unsentPairs')),encoder:d('unsentPairs'),network:Math.max(0,d('encodedPairs')-d('presented'))};
}
let presentedTotal=0,dropBase=null,dropNow=null,appliedState=null;
function noteApplied(j){appliedState=j;const next={...j,presented:presentedTotal,at:performance.now()};dropNow=dropBase&&next.at-dropBase.at<10000?dropAttribution(dropBase,next):null;dropBase=next;}
function healthLabel(){
 const parts=[stageLabel()],s=stereoConsistency(window.phonevrFrameMatch?.cameras,appliedState?.separation);
 if(dropNow)parts.push('lost pairs: '+Object.entries(dropNow).map(([k,v])=>k+' '+v).join(', '));
 if(s)parts.push('stereo '+(s.ok?'consistent':'mismatch')+` (baseline ${s.baseline.toFixed(1)}, vertical ${s.vertical.toFixed(1)}, rotation ${s.degrees.toFixed(2)}°)`);
 return parts.filter(Boolean).join(' | ');
}
// ---- Lens measurement from a photo of the lens grid ----
// The grid is found in the photo, then perspective and radial distortion are fitted together.
function gridPhoto(rgba,w,h){
 const light=new Float32Array(w*h),red=new Float32Array(w*h),channels=[0,1,2].map(()=>new Float32Array(w*h));
 for(let i=0;i<w*h;i++){const r=rgba[i*4],g=rgba[i*4+1],b=rgba[i*4+2];channels[0][i]=r;channels[1][i]=g;channels[2][i]=b;light[i]=Math.max(r,g,b);red[i]=r-Math.max(g,b);}
 return {w,h,light,red,channels};
}
function photoSample(map,p,x,y){
 if(!(x>=0&&y>=0&&x<p.w-1&&y<p.h-1))return 0;const i=Math.floor(x),j=Math.floor(y),u=x-i,v=y-j,o=j*p.w+i;
 return (map[o]*(1-u)+map[o+1]*u)*(1-v)+(map[o+p.w]*(1-u)+map[o+p.w+1]*u)*v;
}
// Strongest straight red line within 20 degrees of an axis, as an angle and an offset.
// Red fringes on white lines have a cyan side that cancels them; central lines are preferred.
function redLine(p,upright){
 let peak=0;for(const v of p.red)if(v>peak)peak=v;if(peak<40)return null;
 const points=[];for(let y=0;y<p.h;y++)for(let x=0;x<p.w;x++){const v=p.red[y*p.w+x];if(Math.abs(v)>peak*.3)points.push([x,y,v]);}
 let best=null;const size=Math.ceil(Math.hypot(p.w,p.h)/2)*2;
 for(let degrees=-20;degrees<=20;degrees+=.5){
  const a=degrees*Math.PI/180,bins=new Float32Array(size),nx=upright?Math.cos(a):-Math.sin(a),ny=upright?Math.sin(a):Math.cos(a);
  for(const [x,y,v] of points){const k=Math.round((x*nx+y*ny)/2+size/4);if(k>=0&&k<size)bins[k]+=v;}
  // Smooth window: a sharp one could hold a red fringe without its cyan side.
  const middle=(p.w/2*nx+p.h/2*ny)/2+size/4;let smooth=bins;for(let pass=0;pass<2;pass++){const next=new Float32Array(size);for(let k=3;k<size-3;k++)for(let q=-3;q<=3;q++)next[k]+=smooth[k+q]/7;smooth=next;}
  for(let k=8;k<size-8;k++){
   const score=smooth[k]*Math.max(0,1-Math.abs(k-middle)*4/Math.min(p.w,p.h));if(!(score>0)||best&&score<=best.score)continue;
   const near=q=>bins[q]+.5*(bins[q-1]+bins[q+1]);let top=k;for(let q=k-3;q<=k+3;q++)if(near(q)>near(top))top=q;best={score,nx,ny,d:(top-size/4)*2};
  }
 }
 return best;
}
// Distance from the center to the first white line in a direction, seen on both sides of the red line.
function firstSpacing(p,c,d,limit){
 const profile=[],across=[-d[1],d[0]];
 for(let s=0;s<limit;s++){let sum=0;for(const o of [-10,-8,-6,6,8,10])sum+=photoSample(p.channels[1],p,c[0]+d[0]*s+across[0]*o,c[1]+d[1]*s+across[1]*o);profile.push(sum/6);}
 const peak=Math.max(...profile.slice(8));if(!(peak>25))return null;
 for(let s=8;s<limit-1;s++)if(profile[s]>peak*.5&&profile[s]>=profile[s-1]&&profile[s]>=profile[s+1])return s;
 return null;
}
// Center of the line crossed by a short scan; null when nothing stands out.
function scanLine(p,x,y,d,reach,map=p.light){
 const values=[];let low=Infinity,high=0;for(let s=-reach;s<=reach;s+=.5){const v=photoSample(map,p,x+d[0]*s,y+d[1]*s);values.push(v);low=Math.min(low,v);high=Math.max(high,v);}
 if(high-low<25)return null;let sum=0,at=0;values.forEach((v,i)=>{const e=Math.max(0,v-(low+high)/2);sum+=e;at+=e*(i*.5-reach);});return at/sum;
}
function refineCrossing(p,point,across,down,map=p.light){
 let [x,y]=point;const la=Math.hypot(...across),ld=Math.hypot(...down),a=across.map(v=>v/la),d=down.map(v=>v/ld);
//)HTML",R"HTML(
 for(let pass=0;pass<3;pass++){
  const reach=(pass?.22:.32),v=[-1,1].map(s=>scanLine(p,x+down[0]*.38*s,y+down[1]*.38*s,a,la*reach,map)),h=[-1,1].map(s=>scanLine(p,x+across[0]*.38*s,y+across[1]*.38*s,d,ld*reach,map));
  if([...v,...h].some(q=>q===null))return null;const da=(v[0]+v[1])/2,dd=(h[0]+h[1])/2;x+=a[0]*da+d[0]*dd;y+=a[1]*da+d[1]*dd;
 }
 return [x,y];
}
// Crossings as {i,j,x,y}, counted from the red center lines.
function gridCrossings(p){
 const vertical=redLine(p,true),horizontal=redLine(p,false);if(!vertical||!horizontal)return null;
 const det=vertical.nx*horizontal.ny-vertical.ny*horizontal.nx,center=[(vertical.d*horizontal.ny-vertical.ny*horizontal.d)/det,(vertical.nx*horizontal.d-vertical.d*horizontal.nx)/det];
 const right=[horizontal.ny,-horizontal.nx],down=[-vertical.ny,vertical.nx],limit=Math.min(p.w,p.h)/3;
 const sx=firstSpacing(p,center,right,limit),sy=firstSpacing(p,center,down,limit);if(!sx||!sy)return null;
 const across=right.map(v=>v*sx),below=down.map(v=>v*sy),found=new Map(),key=(i,j)=>i+','+j;
 // Color fringes split the lines of the combined image, so follow green and use the rest only as a fallback.
 const locate=(q,a,b)=>refineCrossing(p,q,a,b,p.channels[1])||refineCrossing(p,q,a,b);
 const start=locate(center,across,below);if(!start)return null;found.set(key(0,0),{i:0,j:0,x:start[0],y:start[1],across,below});
 const queue=[found.get(key(0,0))];
 while(queue.length){
  const n=queue.shift();
  for(const [di,dj] of [[1,0],[-1,0],[0,1],[0,-1]]){
   const i=n.i+di,j=n.j+dj;if(Math.abs(i)>7||Math.abs(j)>7||found.has(key(i,j)))continue;
   const back=found.get(key(n.i-di,n.j-dj)),step=back?[n.x-back.x,n.y-back.y]:[di*n.across[0]+dj*n.below[0],di*n.across[1]+dj*n.below[1]];
   const guess=[n.x+step[0],n.y+step[1]],q=locate(guess,n.across,n.below);
   if(!q||Math.hypot(q[0]-guess[0],q[1]-guess[1])>.35*Math.hypot(...step))continue;
   const moved=[q[0]-n.x,q[1]-n.y],next={i,j,x:q[0],y:q[1],across:di?moved.map(v=>v*di):n.across,below:dj?moved.map(v=>v*dj):n.below};found.set(key(i,j),next);queue.push(next);
  }
 }
 // Red lines are too weak in green to be measured well; leave them out of the fit.
 for(const c of found.values()){const q=c.i&&c.j?refineCrossing(p,[c.x,c.y],c.across,c.below,p.channels[1]):null;c.green=!!q;if(q)[c.x,c.y]=q;}
 return [...found.values()];
}
function solveLinear(m,v){
 const n=v.length,a=m.map((r,i)=>[...r,v[i]]);
 for(let c=0;c<n;c++){let k=c;for(let r=c+1;r<n;r++)if(Math.abs(a[r][c])>Math.abs(a[k][c]))k=r;if(Math.abs(a[k][c])<1e-12)return null;[a[c],a[k]]=[a[k],a[c]];for(let r=0;r<n;r++)if(r!==c){const f=a[r][c]/a[c][c];for(let q=c;q<=n;q++)a[r][q]-=f*a[c][q];}}
 return a.map((r,i)=>r[n]/r[i]);
}
// Least-squares perspective from points [x,y] to [u,v]; returns the RMS distance.
function perspectiveError(from,to){
 const m=Array.from({length:8},()=>Array(8).fill(0)),v=Array(8).fill(0);
 from.forEach(([x,y],k)=>{const [s,t]=to[k];for(const [row,b] of [[[x,y,1,0,0,0,-x*s,-y*s],s],[[0,0,0,x,y,1,-x*t,-y*t],t]])for(let i=0;i<8;i++){v[i]+=row[i]*b;for(let j=0;j<8;j++)m[i][j]+=row[i]*row[j];}});
 const q=solveLinear(m,v);if(!q)return Infinity;let sum=0;
 from.forEach(([x,y],k)=>{const w=q[6]*x+q[7]*y+1;sum+=((q[0]*x+q[1]*y+q[2])/w-to[k][0])**2+((q[3]*x+q[4]*y+q[5])/w-to[k][1])**2;});return Math.sqrt(sum/from.length);
}
// Where the distortion is centered, fitted together with its strength.
function lensCenter(screen,photo,k){
 const error=([m,x,y])=>perspectiveError(screen.map(([u,v])=>{const a=u-x,b=v-y,f=1+m*(a*a+b*b);return [a*f,b*f];}),photo);
 let best=[k,0,0],low=error(best);
 for(let step=.08;step>.0004;step/=2)for(let moved=true,n=0;moved&&n<40;n++){moved=false;for(let i=0;i<3;i++)for(const s of [step,-step]){const next=[...best];next[i]+=s;if(Math.abs(next[i])>.7)continue;const e=error(next);if(e<low){low=e;best=next;moved=true;break;}}}
 return {k:best[0],x:best[1],y:best[2],error:low};
}
// scale: grid step in lens-region halves for both axes; k: distortion setting while the photo was taken.
function fitLens(crossings,scale,k){
 crossings=crossings?.filter(c=>c.green);
 if(!crossings||crossings.length<60)return null;
 const xs=crossings.map(c=>c.i),ys=crossings.map(c=>c.j);if(Math.min(Math.max(...xs),-Math.min(...xs),Math.max(...ys),-Math.min(...ys))<4)return null;
 const screen=[],photo=[],mean=[0,1].map(a=>crossings.reduce((s,c)=>s+(a?c.y:c.x),0)/crossings.length),size=Math.sqrt(crossings.reduce((s,c)=>s+(c.x-mean[0])**2+(c.y-mean[1])**2,0)/crossings.length);
 for(const c of crossings){const p=lensPoint((c.i*scale[0]+1)/2,(c.j*scale[1]+1)/2,1,1,k);if(!p)continue;screen.push([p[0]*2-1,p[1]*2-1]);photo.push([(c.x-mean[0])/size,(c.y-mean[1])/size]);}
 if(screen.length<60)return null;const bend=m=>screen.map(([u,v])=>{const f=1+m*(u*u+v*v);return [u*f,v*f];}),error=m=>perspectiveError(bend(m),photo);
 let best=-.3;for(let m=-.3;m<=.6001;m+=.05)if(error(m)<error(best))best=m;
 let lo=best-.05,hi=best+.05;for(let i=0;i<30;i++){const a=lo+(hi-lo)*.382,b=lo+(hi-lo)*.618;if(error(a)<error(b))hi=b;else lo=a;}
 const m=(lo+hi)/2,center=lensCenter(screen,photo,m),spacing=size/Math.sqrt(crossings.reduce((s,c)=>s+c.i*c.i+c.j*c.j,0)/crossings.length);
 return {k:m,error:error(m)*size/spacing,before:error(k)*size/spacing,points:screen.length,center:{x:center.x,y:center.y,k:center.k,error:center.error*size/spacing}};
}
// How much larger red appears than blue, as the change needed in the fringing setting; null when unclear.
function measureFringing(p,crossings){
 const at=new Map(crossings.map(c=>[c.i+','+c.j,c])),pairs=[];
 for(const c of crossings){
  if(!c.i||!c.j)continue;const [l,r,u,d]=[[-1,0],[1,0],[0,-1],[0,1]].map(([i,j])=>at.get((c.i+i)+','+(c.j+j)));if(!l||!r||!u||!d)continue;
  const red=refineCrossing(p,[c.x,c.y],c.across,c.below,p.channels[0]),blue=refineCrossing(p,[c.x,c.y],c.across,c.below,p.channels[2]);if(!red||!blue)continue;
  const ax=(r.x-l.x)/2,ay=(r.y-l.y)/2,bx=(d.x-u.x)/2,by=(d.y-u.y)/2,det=ax*by-ay*bx,dx=red[0]-blue[0],dy=red[1]-blue[1];if(Math.abs(det)<1)continue;
  pairs.push([c.i,c.j,(dx*by-dy*bx)/det,(ax*dy-ay*dx)/det]);
 }
 if(pairs.length<40)return null;let dot=0,size=0;for(const [i,j,x,y] of pairs){dot+=i*x+j*y;size+=i*i+j*j;}
 const scale=dot/size,noise=Math.sqrt(pairs.reduce((s,[i,j,x,y])=>s+(x-scale*i)**2+(y-scale*j)**2,0)/pairs.length);
 return noise>.06?null:scale/2;
}
// A usable fit follows the lines to within a few percent of the grid spacing.
function lensVerdict(fit){if(!fit)return 'Grid not found. Fill the photo with one lens, keep it upright and sharp, and avoid reflections.';if(fit.error>.06)return 'The grid was found but does not fit a simple lens curve. Hold the camera centered and closer to the lens.';if(fit.k<-.3||fit.k>.5)return 'Measured distortion is outside the supported range.';return '';}
// Hint only: 1 mm of camera offset moves this center by about 2 mm, so one photo cannot tell it from a displaced lens.
function centerHint(fit){
 const c=fit.center;if(!c||c.error>fit.error*.75||Math.hypot(c.x,c.y)<.05)return '';
 const part=(v,a,b)=>Math.abs(v)<.03?'':Math.round(Math.abs(v)*100)+'% '+(v>0?a:b),where=[part(c.x,'right','left'),part(c.y,'down','up')].filter(Boolean).join(' and ');
 return '. Distortion center is '+where+' of the image center: move the camera to the middle of the lens and repeat; if it stays, the image position needs adjusting';
}
async function photoPixels(file){
 const image=await createImageBitmap(file),f=Math.min(1,1200/Math.max(image.width,image.height)),c=document.createElement('canvas');c.width=Math.round(image.width*f);c.height=Math.round(image.height*f);
 const g=c.getContext('2d',{willReadFrequently:true});g.imageSmoothingQuality='high';g.drawImage(image,0,0,c.width,c.height);image.close();return gridPhoto(g.getImageData(0,0,c.width,c.height).data,c.width,c.height);
}
function choosePhoto(e,say){
 if(!el('lensGrid').checked){say('Turn on Lens grid, start the headset, then photograph the '+(e?'right':'left')+' lens from where your eye would be.');return;}
 const input=document.createElement('input');input.type='file';input.accept='image/*';
 input.onchange=async()=>{const file=input.files[0];if(!file)return;try{
  say('Measuring lens…');await new Promise(r=>setTimeout(r,30));const applied=await api('/applied');if(!applied.ok)throw Error('Keep the game stream running while measuring');const k=lensK(e),w=Number(el('width').value),h=Number(el('height').value),S=1+Math.max(0,Math.min(.3,Number((await applied.json()).overscan)||0)),scale=[w*S/Math.min(w,Number(el(regionIds[e*2]).value)||w)/8,h*S/Math.min(h,Number(el(regionIds[e*2+1]).value)||h)/8];
  const shot=await photoPixels(file),crossings=gridCrossings(shot),fit=fitLens(crossings,scale,k),problem=lensVerdict(fit);if(problem)throw Error(problem);
  const fringe=el(e?'optRCA':'optLCA'),oldFringe=opticalParams(e)[4],change=measureFringing(shot,crossings),newFringe=change===null?oldFringe:Math.max(-.08,Math.min(.08,Math.round((oldFringe+change)*1000)/1000));
  const value=Math.round(fit.k*1000)/1000,text=(e?'Right':'Left')+' lens: '+value+' (now '+k+'), '+fit.points+' crossings, error '+(fit.error*100).toFixed(1)+'% of the grid spacing; color fringing '+(change===null?'could not be measured':newFringe+' (now '+oldFringe+')')+centerHint(fit);
//)HTML",R"HTML(
  if(!confirm(text+'. Apply?')){say(text+'. Not applied.');return;}
  backupSettings();if(!el('independentOptics').checked){el('leftDistortion').value=el('rightDistortion').value=el('distortion').value;el('independentOptics').checked=true;}
  el(e?'rightDistortion':'leftDistortion').value=value;fringe.value=newFringe;updateControls();for(const id of ['independentOptics',e?'rightDistortion':'leftDistortion',fringe.id])el(id).dispatchEvent(new Event('change',{bubbles:true}));say(text+'. Applied; take another photo to confirm.');
 }catch(error){say(error.message);}};input.click();
}
// ---- Lens grid: shown through the same correction as the game image ----
let lensGridCanvas=null;
function lensGrid(a){
 if(!el('lensGrid').checked)return null;const w=a[0]*2,h=a[1];
 if(!lensGridCanvas||lensGridCanvas.width!==w||lensGridCanvas.height!==h){
  lensGridCanvas=document.createElement('canvas');lensGridCanvas.width=w;lensGridCanvas.height=h;const c=lensGridCanvas.getContext('2d');c.fillStyle='#000';c.fillRect(0,0,w,h);
  for(let e=0;e<2;e++)for(let i=0;i<=16;i++){c.strokeStyle=i===8?'#ff5544':'#ffffff';c.lineWidth=2;const x=e*a[0]+Math.min(a[0]-1,Math.max(1,i*a[0]/16)),y=Math.min(h-1,Math.max(1,i*h/16));c.beginPath();c.moveTo(x,0);c.lineTo(x,h);c.moveTo(e*a[0],y);c.lineTo((e+1)*a[0],y);c.stroke();}
 }
 return lensGridCanvas;
}
syncShared();setInterval(syncShared,350);
//)HTML",R"HTML(
// ---- Guided calibration: the controller asks, the phone shows test pictures, the space bar answers ----
// edges: per eye [left, top, right, bottom] that eye can see, in phone pixels. shift: pictures outwards, and left up / right down.
function guideLayout(W,H,edges,shift){
 const out={};
 for(let e=0;e<2;e++){
  const [l,t,r,b]=edges[e],side=e?1:-1,low=e*W/2,high=(e+1)*W/2,cx=(l+r)/2+side*shift[0],cy=(t+b)/2+side*shift[1];
  // Shrink around the lens center instead of sliding away from it.
  const w=Math.floor(Math.min((r-l)/2,cx-low,high-cx,1024))*2,h=Math.floor(Math.min((b-t)/2,cy,H-cy,1024))*2;
  if(!(w>=64&&h>=64))throw Error('The measured area is too small. Please repeat the edges.');
  out[e?'rightX':'leftX']=Math.max(0,Math.floor(cx-w/2));out[e?'rightY':'leftY']=Math.max(0,Math.floor(cy-h/2));out[e?'rw':'lw']=w;out[e?'rh':'lh']=h;
 }
 out.width=Math.max(out.lw,out.rw);out.height=Math.max(out.lh,out.rh);return out;
}
function guideLine(s,ms){const d=Math.sign(s.to-s.from)||1,p=s.from+d*s.speed*Math.max(0,ms)/1000;return (s.to-p)*d<=0?s.to:p;}
function guideDraw(c,s,ms,W,H){
 const eye=(e,draw)=>{c.save();c.beginPath();c.rect(e*W/2,0,W/2,H);c.clip();draw();c.restore();};
 const path=(points,width,color)=>{c.strokeStyle=color;c.lineWidth=width;c.beginPath();points.forEach(([x,y],i)=>i?c.lineTo(x,y):c.moveTo(x,y));c.stroke();};
 const text=(t,x,y,size)=>{c.fillStyle='#fff';c.font='600 '+size+'px system-ui,sans-serif';c.textAlign='center';c.textBaseline='middle';t.split('\n').forEach((l,i,a)=>c.fillText(l,x,y+(i-(a.length-1)/2)*size*1.35));};
 c.fillStyle='#000';c.fillRect(0,0,W,H);
 if(s.kind==='text'||s.kind==='line')eye(s.eye,()=>{
  if(s.kind==='line'){const p=guideLine(s,ms);path(s.edge%2?[[0,p],[W,p]]:[[p,0],[p,H]],6,'#fff');}
  text(s.text,(s.eye+.5)*W/2,H/2,Math.round(H/42));});
 else for(let e=0;e<2;e++)eye(e,()=>{const [x,y,w,h]=s.regions[e];
  if(s.kind==='align'){const cx=x+w/2,cy=y+h/2,R=Math.min(w,h)*.2,ring=[];for(let i=0;i<=64;i++)ring.push([cx+R*Math.cos(i/32*Math.PI),cy+R*Math.sin(i/32*Math.PI)]);
   path(ring,5,'#fff');path(e?[[cx+8,cy],[cx+R*.8,cy]]:[[cx-R*.8,cy],[cx-8,cy]],5,e?'#6cf':'#fc6');text(s.text,cx,cy+R*1.35,Math.round(H/50));return;}
  // The same correction as the game image.
  for(let i=0;i<=8;i++)for(const flip of [0,1]){const line=[];for(let j=0;j<=40;j++){const p=flip?lensPoint(j/40*w,i/8*h,w,h,s.k):lensPoint(i/8*w,j/40*h,w,h,s.k);if(p&&p[0]>=-1&&p[1]>=-1&&p[0]<=w+1&&p[1]<=h+1)line.push([x+p[0],y+p[1]]);}if(line.length>1)path(line,3,i===4?'#fff':'#bbb');}});
}
let guideScene=null,guideAt=0,guideBusy=false;
function guideFrame(n){
 if(!guideScene||guideScene.n!==n||remoteMode!==2)return;
 const W=Math.round(innerWidth*devicePixelRatio),H=Math.round(innerHeight*devicePixelRatio);if(view.width!==W||view.height!==H){view.width=W;view.height=H;}
 view.style.display='block';guideDraw(view.getContext('2d'),guideScene,performance.now()-guideAt,W,H);
 if(guideScene.kind==='line')requestAnimationFrame(()=>guideFrame(n));
}
async function pollGuide(){
 if(remoteMode!==2||!headsetArmed){guideScene=null;return;}
 if(guideBusy)return;guideBusy=true;
 try{const r=await api('/calibration');if(!r.ok)return;const hex=await r.text(),s=hex?decodeShared(hex):null;
  if(!s)guideScene=null;else if(s.n!==guideScene?.n){guideScene=s;guideAt=performance.now();guideFrame(s.n);}else if(s.kind!=='line')guideFrame(s.n);
 }catch{}finally{guideBusy=false;}
}
if(role==='headset')setInterval(pollGuide,100);
//)HTML",R"HTML(
let guideOpen=false;
async function runGuide(){
 if(guideOpen)return;
 if(!remoteHead?.online)throw Error('Connect your phone first. The link is on the Play page.');
 guideOpen=true;const wait=ms=>new Promise(r=>setTimeout(r,ms)),EYES=['left','right'],SIDES=['left','top','right','bottom'],WAYS=['left','up','right','down'];
 const fill=make('i'),title=make('h1'),info=make('p'),hint=make('p',{className:'note'}),keys=make('p',{className:'keys'}),choices=make('div',{className:'choices'}),voice=make('input',{type:'checkbox',checked:true,id:'guideVoice'}),stop=make('button',{type:'button',textContent:'Stop calibration'});
 const box=make('div',{id:'guide',tabIndex:-1},make('div',{className:'track'},fill),title,info,hint,keys,choices,make('div',{className:'foot'},voice,make('label',{htmlFor:'guideVoice',textContent:'Speak the instructions'}),stop));
 box.setAttribute('role','dialog');box.setAttribute('aria-modal','true');box.setAttribute('aria-label','Lens calibration');title.setAttribute('aria-live','polite');document.body.append(box);box.focus();voice.onchange=()=>box.focus();
 let onKey=null,stopped=false,size=null,scene=null,serial=Date.now();stop.onclick=()=>{stopped=true;};
 const codes={' ':'space',Enter:'space',Backspace:'back',ArrowLeft:'left',ArrowRight:'right',ArrowUp:'up',ArrowDown:'down'};
 const keydown=e=>{if(e.key==='Escape'){stopped=true;return;}const k=codes[e.key];if(!k)return;if(onKey&&e.target!==stop){e.preventDefault();if(e.repeat&&(k==='space'||k==='back'))return;const f=onKey;onKey=null;f(k);}else if(!box.contains(e.target))e.preventDefault();};
 document.addEventListener('keydown',keydown,true);
 const show=(a,b='',k='',c='')=>{title.textContent=a;info.textContent=b;keys.textContent=k;hint.textContent=c;choices.replaceChildren();};
 const speak=text=>{if(!voice.checked||!window.speechSynthesis)return Promise.resolve();speechSynthesis.cancel();return new Promise(r=>{const u=new SpeechSynthesisUtterance(text);u.lang='en-US';u.onend=u.onerror=r;speechSynthesis.speak(u);setTimeout(r,1500+text.length*90);});};
 const post=()=>remotePost('/calibration','&data='+(scene?encodeShared(scene):''));
 // The phone starts moving a line slightly late. Measuring outwards and inwards cancels that, and reaction time.
 const send=async s=>{scene={...s,n:++serial};await post();return performance.now();};
 // The mod forgets the picture after a few seconds, so a closed page cannot leave the phone stuck.
 const renew=setInterval(()=>{if(scene)post().catch(()=>{});},2000);
 const phoneOK=()=>remoteHead?.online&&remoteHead.armed&&remoteHead.w>remoteHead.h&&(!size||(remoteHead.w===size[0]&&remoteHead.h===size[1]));
 const check=()=>{if(stopped)throw Error('stopped');if(!phoneOK())throw Error('phone');};
 const key=async()=>{const p=new Promise(r=>onKey=r);for(;;){const k=await Promise.race([p,wait(200)]);if(k)return k;check();}};
 const choose=(...labels)=>new Promise((yes,no)=>{const timer=setInterval(()=>{if(stopped){clearInterval(timer);no(Error('stopped'));}},100);choices.replaceChildren(...labels.map((l,i)=>{const b=make('button',{type:'button',textContent:l,className:i?'':'main'});b.onclick=()=>{clearInterval(timer);yes(i);};return b;}));});
 const move=async s=>{const start=await send({...s,kind:'line',speed:110}),p=new Promise(r=>onKey=r);let end=0;
  for(;;){check();const k=await Promise.race([p,wait(20)]),now=performance.now(),pos=guideLine({...s,speed:110},now-start);if(k==='space')return {pos};if(k==='back')return {back:true};if(k)return move({...s,from:pos});
   if(pos===s.to){end=end||now;if(now-end>s.hold){onKey=null;return {pos,end:true};}}}};
 const edge=async(e,side,first)=>{
  const [W,H]=size,sign=side<2?-1:1,middle=side%2?H/2:(e+.5)*W/2,limit=side%2?(sign<0?3:H-3):(sign<0?e*W/2+3:(e+1)*W/2-3),room=Math.abs(limit-middle);
  for(;;){
   show('Press space when the line disappears','Keep looking straight ahead. The line moves '+WAYS[side]+'.','Space: it is gone · Backspace: go back one','Testing the '+SIDES[side]+' edge of your '+EYES[e]+' eye. If you still see the line when it stops, just wait.');
   await send({kind:'text',eye:e,text:'Look here'});await speak(first?'A white line moves '+WAYS[side]+'. Keep looking straight ahead. Press space when it disappears. If it never disappears, just wait.':WAYS[side]+'. Press when it disappears.');
   const out=await move({eye:e,edge:side,from:middle+sign*room*.3,to:limit,hold:2500,text:'SPACE when it\ndisappears'});if(out.back)return null;if(out.end)return limit;
   show('Press space when the line comes back','Keep looking straight ahead.','Space: I see it · Backspace: go back one');await send({kind:'text',eye:e,text:'Wait…'});await speak('Now press when it comes back.');await wait(400+Math.random()*900);
   const back=await move({eye:e,edge:side,from:sign<0?Math.max(limit,out.pos-200):Math.min(limit,out.pos+200),to:middle+sign*room*.1,hold:0,text:'SPACE when\nyou see it'});if(back.back)return null;
   if(!back.end&&Math.abs(back.pos-out.pos)<room*.3)return (back.pos+out.pos)/2;
   show('Let’s try that edge again','The two answers did not match.');await speak('Those two answers did not match. Let us try that edge again.');
  }};
 const regions=r=>[[r.leftX,r.leftY,r.lw,r.lh],[r.rightX,r.rightY,r.rw,r.rh]];
 const edges=[[],[]];let at=0,eyeShown=-1,shift=[0,0],k=0,result=null;
 const steps=async()=>{
  while(at<10){
   check();fill.style.width=at*10+'%';
   if(at<8){const e=at>>2;
    if(eyeShown!==e){show('Close your '+EYES[1-e]+' eye','Look at the text with your '+EYES[e]+' eye, then press space.','Space: ready');await send({kind:'text',eye:e,text:EYES[e].toUpperCase()+' EYE\nClose the other one,\nthen press SPACE'});speak('Close your '+EYES[1-e]+' eye. Look at the text with your '+EYES[e]+' eye, then press space.');while(await key()!=='space');eyeShown=e;}
    const v=await edge(e,at%4,at%4===0);if(v===null)at=Math.max(0,at-1);else{edges[e][at%4]=v;at++;}continue;}
   result=guideLayout(...size,edges,shift);
   if(at===8){show('Open both eyes','You should see one circle, not two, and both lines at the same height.','← →: until there is one circle · ↑ ↓: until the lines are level · Space: looks right');
    speak('Open both eyes. You should see one circle, not two. Use the left and right arrow keys until there is one circle, and up and down until the two lines are level. Then press space.');
    for(;;){await send({kind:'align',regions:regions(result),text:'arrows, then SPACE'});const a=await key();if(a==='space'){at=9;break;}if(a==='back'){at=7;eyeShown=-1;break;}
     const next=[shift[0]+(a==='right'?4:a==='left'?-4:0),shift[1]+(a==='down'?2:a==='up'?-2:0)];try{result=guideLayout(...size,edges,next);shift=next;}catch{}}continue;}
   speak('Last step. Look at the grid. Press the up or down arrow until the lines look straight, not curved. Then press space.');
   for(;;){show('Make the lines straight','Press ↑ if the lines curve towards the middle, ↓ if they bulge outwards.','↑ ↓: change · Space: looks straight · Backspace: go back one','Correction: '+k.toFixed(2));await send({kind:'grid',regions:regions(result),k});
    const a=await key();if(a==='space'){at=10;break;}if(a==='back'){at=8;break;}if(a==='up'||a==='down')k=Math.round(Math.max(-.3,Math.min(.5,k+(a==='up'?.02:-.02)))*100)/100;}
  }};
 try{
  show('Calibrate your lenses','You wear the headset and answer with the keyboard. The instructions are spoken, because you cannot see this screen. It takes about three minutes.','Space: answer · Backspace: go back one','Turn your sound on and set the phone’s screen timeout to at least 5 minutes.');await choose('Start');box.focus();
  await setRemoteMode(2);
  while(at<10){
   if(!phoneOK()){scene=null;show('Check your phone','Tap “Enter headset view” on the phone and hold it sideways.','','Your answers so far are kept.');speak('Please check your phone.');
    while(!phoneOK()){if(stopped)throw Error('stopped');if(size&&remoteHead?.online&&remoteHead.armed&&remoteHead.w>remoteHead.h){size=null;at=0;}await wait(200);}}
   if(!size)size=[remoteHead.w,remoteHead.h];eyeShown=-1;
   try{await steps();}catch(e){onKey=null;if(e.message==='stopped')throw e;if(e.message==='phone')continue;show('That did not work',explainFailure(e));speak('That did not work. Please look at the computer.');if(await choose('Measure again','Try to continue')===0){at=0;shift=[0,0];}box.focus();}
  }
  fill.style.width='100%';await send({kind:'text',eye:0,text:'Done'});speak('Done. You can take the headset off.');
  show('Done. Take the headset off.','Left picture '+result.lw+' × '+result.lh+', right picture '+result.rw+' × '+result.rh+', lens correction '+k.toFixed(2)+'.','','Your previous lens settings are backed up.');
  if(await choose('Save lens setup','Discard')===0)for(;;)try{
   backupSettings();for(const [id,v] of Object.entries(result))el(id).value=v;el('distortion').value=k;el('independentOptics').checked=false;el('lensGrid').checked=false;updateControls();document.dispatchEvent(new Event('change'));
   await setRemoteMode(0);actionStatus.textContent='Lens setup saved. Each eye needs '+result.width+' × '+result.height+'.';el('page-play')&&document.querySelector('[data-page=play]').click();break;
  }catch(e){show('Could not save',explainFailure(e));await choose('Try again');}
 }catch(e){if(e.message!=='stopped')throw e;}
 finally{clearInterval(renew);scene=null;document.removeEventListener('keydown',keydown,true);window.speechSynthesis?.cancel();box.remove();guideOpen=false;post().catch(()=>{});if(remoteHead?.mode===2)remotePost('/remote-mode','&mode=0').catch(()=>{});}
}
if(role==='controller')remoteButton('Guided calibration',runGuide);
//)HTML",R"HTML(
// ---- Layout: every control gets a named place, a plain title and one sentence of help ----
// Item: [control id or old button text, title, help, unit]. 'a|b' is a left and right eye pair; '=id' moves a text or picture as it is.
const layoutPages=[
 ['play','Play','',[
  ['While you play','',[
   ['Recenter headset tracking','Recenter the view','Makes the direction you face now the new "forward".','Recenter'],
   ['controllerPreview','Show the picture here','Refreshes once a second, so you can check what the phone gets.'],['=previewStatus'],['=previewImage'],
   ['black','Black out the game window','Skyrim shows black on the Mac while the phone is streaming.'],
   ['quitGame','Quit Skyrim','Asks the game to close. Save first.','Quit']]]]],
 ['lenses','Phone & lenses','Line the two pictures up with your headset lenses. Start with "Calibrate".',[
  ['Quick setup','',[
   ['Guided calibration','Calibrate with the headset on','Put the headset on and answer spoken questions with the space bar. About three minutes.','Calibrate'],
   ['Estimate lens layout from headset','Fit to my phone','Works out picture sizes from the connected phone. Hold it sideways first.','Fit'],
   ['Show calibration','Show the alignment grid','Puts a grid on the phone so you can check the position through the lenses.','Show'],
   ['Center headset lenses','Center both pictures','Centers each picture in its half of the screen.','Center']]],
  ['Picture position','In phone pixels, measured from the top left corner in landscape.',[
   ['leftX|rightX','From the left edge','Move the pictures apart or together.'],['leftY|rightY','From the top edge','Move the pictures up or down.'],['lw|rw','Width',''],['lh|rh','Height','']]],
  ['Size Skyrim draws','Each eye is drawn at this size. It only changes after Skyrim restarts.',[
   ['derive','Calculate from the picture sizes','Picks one size that suits both eyes.','Calculate'],['width','Width','Even number, 64 to 2048.','px'],['height','Height','Even number, 64 to 2048.','px'],
   ['applyRes','Save this size for Skyrim','Then save your game, quit and start again through SKSE.','Save size']]],
  ['Lens correction','Removes the bulge that headset lenses add.',[
   ['lensGrid','Show a lens grid','Adjust the strength until the lines look straight through the lenses.'],['optics','Lens type',''],['distortion','Correction strength','0 is off.'],
   ['independentOptics','Correct each eye separately',''],['leftDistortion|rightDistortion','Strength per eye',''],
   ['Measure left lens from photo','Measure the left lens','Needs the lens grid and a running stream. Photograph the lens from where your eye would be.','Choose photo'],
   ['Measure right lens from photo','Measure the right lens','Same, for the other eye.','Choose photo']]],
  ['Color per eye','',[['optLGain|optRGain','Brightness','1 is unchanged.'],['optLRed|optRRed','Red',''],['optLGreen|optRGreen','Green',''],['optLBlue|optRBlue','Blue',''],['optLCA|optRCA','Color fringe correction','Removes red and blue edges.'],['optLMargin|optRMargin','Black border','Hides the outer edge of the lens.']],1],
  ['Calibration files','',[['Export calibration','Save lens setup to a file','','Export'],['Import calibration','Load lens setup from a file','','Import']],1]]],
 ['picture','Picture quality','Lower these if the picture stutters. Raise them if it looks blocky.',[
  ['Stream','',[
   ['streamPreset','Quality','Sets data rate and frame rate together.'],['bitrate','Data rate','More is sharper and needs better Wi-Fi.','kbps'],['fps','Frames per second','Used the next time the stream starts.','fps'],
   ['adaptive','Adjust automatically','Lowers quality when Wi-Fi gets slow.'],['=adaptStatus'],['reconnect','Reconnect by itself','Restarts the stream after a dropout.'],
   ['frameInterpolation','Smoother motion','Adds in-between frames. Costs one frame of delay.'],
   ['rtcMode','Use video streaming','Turn off to send single pictures instead. Slower, but works when video fails.'],['quality','Single picture quality','40 to 95.']]],
  ['Skyrim graphics','Turn effects off for more speed. Saved together with the size, and used after Skyrim restarts.',[
   ['ao','Turn off ambient occlusion','Soft shadows in corners.'],['ssr','Turn off reflections',''],['dof','Turn off depth of field','Blur on distant things.'],['flare','Turn off lens flare',''],
   ['independent','Do not wait for the Mac display','Skyrim draws at its own pace, up to 60 cycles a second.']]]]],
 ['vision','Animal vision','See through different eyes. Pick an animal, then add color and light effects.',[
  ['Eye position','Changes the game camera right away.',[['=tiles']]],
  ['Color and light','Drawn on the phone.',[['perceptionPreset','Effect','Replaces the per-eye effect values below.'],['resetPerception','Clear trails','Forgets earlier frames used for trails and motion.','Clear']]],
  ['Movement in the picture','',[['flowMode','Highlight','Marks movement or bright areas.'],['lightThreshold','Brightness limit',''],['flowStrength','Strength',''],['flowCompensation','Ignore camera movement',''],['flowRotation','Also ignore tilting',''],['flowExpansion','Also ignore moving forward','']]],
  ['Camera details','Press "Use these camera values" when you are done.',[
   ['separation','Eye distance','Larger makes the world look smaller.'],['convergence','Focus distance','Where both pictures line up.'],['overscan','Extra picture around the edge','Hides black edges when you turn quickly.'],
   ['leftyaw|rightyaw','Turn sideways','Degrees. Positive is right.'],['leftpitch|rightpitch','Tilt up or down','Degrees. Positive is up.'],['leftroll|rightroll','Roll','Degrees.'],['leftfov|rightfov','Field of view','Degrees. 0 keeps the game setting.'],
   ['leftx|rightx','Move sideways',''],['lefty|righty','Move up or down',''],['leftz|rightz','Move forward or back',''],['preset','Name of this camera',''],['loadPreset','Load the values of that camera','Fills in the fields without applying them.','Load'],
   ['applyProfile','Use these camera values','Sends them to the game.','Apply']],1],
  ['Effect details per eye','',[
   ['pLgain|pRgain','Brightness',''],['pLcontrast|pRcontrast','Contrast',''],['pLcolor|pRcolor','Colors',''],['pLacuity|pRacuity','Sharpness',''],['pLperipheralAcuity|pRperipheralAcuity','Sharpness change at the edge',''],['pLadapt|pRadapt','Adapt to light over time',''],['pLlocal|pRlocal','Even out light and dark areas',''],['pLglare|pRglare','Glare',''],['pLlightTrail|pRlightTrail','Light trails',''],
   ['pLmotion|pRmotion','Highlight movement',''],['pLthreshold|pRthreshold','Movement needed',''],['pLstatic|pRstatic','Visibility of still things',''],['pLtrail|pRtrail','Movement trails',''],['pLperipheral|pRperipheral','More movement at the edge',''],['pLhz|pRhz','Updates per second','0 is every frame.'],['pLdelay|pRdelay','Delay','Milliseconds.']],1]]],
 ['senses','Extra senses','Shows things you could not normally see, using data from the game.',[
  ['Sense','',[['worldMode','What to sense',''],['=worldStatus'],['worldPlacement','Where to show it',''],['worldRange','How far','In game units.'],['worldStrength','Strength',''],['worldDepth','Show distance as',''],['worldTrails','Show where things are heading',''],['predictionMs','Look ahead','','ms'],['signalMix','Overall mix','']]],
  ['What goes into the blend','Used when the sense is "Combined (blended)".',['Thermal:Living things','Motion:Movement','Approach:Coming closer','Accel:Speeding up','Combat:In combat','Hostile:Hostile','Health:Low health','Stamina:Low stamina','Magicka:Magical energy','Attack:Attacking','Encounter:Enemies on course for you','Casting:Casting spells','Locomotion:Walking or running','Vertical:Moving up or down','Retreat:Moving away'].map(x=>['mix'+x.split(':')[0],x.split(':')[1],'']),1],
//)HTML",R"HTML(
  ['Distance vision','Needs the file PhoneVR-depth.enable next to the plugin.',[['liveDepth','View',''],['liveDepthStrength','Strength','','%'],['liveDepthCutoff','What counts as near','','%'],['liveDepthReverse','Swap near and far','Use this if distances look inverted.']]]]],
 ['head','Head movement','Turn head tracking on from the phone. It needs the https address.',[
  ['Feel','',[['trackSmooth','Smoothing','Less shaking, more delay.','ms'],['trackPredict','Prediction','Makes up for delay. Too much overshoots.','ms'],['trackYaw','Left and right','','%'],['trackPitch','Up and down','','%'],['trackRoll','Tilt','','%'],['trackLimit','Largest turn','','°'],['trackDead','Ignore small movements','','°'],['trackDrift','Slow drift correction','Degrees per minute.','°'],['trackHz','Updates per second','','Hz'],['neckModel','Move with your neck','Shifts the camera slightly as you turn.']]],
  ['Reduce delay (experimental)','The phone shifts each frame to match your newest head position.',[['rollReproject','Correct tilt','Needed for the options below.'],['perspectiveReproject','Correct turning',''],['depthReproject','Correct movement','Needs PhoneVR-depth.enable.'],['shiftReproject','Simple shift instead',''],['shiftYaw','Sideways amount',''],['shiftPitch','Up and down amount','']],1]]],
 ['saved','Saved setups','Settings save themselves. Use a setup to keep several versions.',[
  ['Setups in Skyrim','Available on every device.',[['Save server preset','Save the current setup','Asks for a name.','Save'],['Load server preset','Load a setup','','Load'],['Delete server preset','Delete a setup','','Delete'],['Restore previous server settings','Undo the last change','Brings back the settings from before.','Undo']]],
  ['Setups in this browser','',[['deviceName','Name',''],['deviceSave','Save under this name','','Save'],['deviceList','Saved here',''],['deviceLoad','Load the selected setup','','Load'],['deviceDelete','Delete the selected setup','','Delete'],['recoverProfile','Undo the last load','','Undo']],1],
  ['Files','',[['exportProfile','Save all settings to a file','','Export'],['importProfile','Load settings from a file','']],1]]],
 ['help','Help & tests','For finding out why something does not work.',[
  ['Check','',[
   ['Verify native settings','Compare settings with the game','Lists anything Skyrim has not taken over.','Compare'],['Verify native resolution','Check the picture size','','Check'],['Runtime health','Count problems','Shows failed captures and encoder errors.','Show'],['Check hardware encoder','Check the video encoder','','Check'],
   ['Run 30 s benchmark','Measure speed','Needs a running stream. Takes 30 seconds.','Measure'],['Export diagnostics','Save a report','A file to attach when you ask for help.','Save'],['=diag'],['=extraDiag']]],
  ['Connection','',[['Show headset pairing link','Show the phone link','Private. Anyone with it can connect as the phone.','Show'],['Take control','Control from this page','Use this if another page is in control.','Take over'],['Publish settings','Send all settings again','Normally automatic.','Send']]],
  ['Restart helper','Only works with supervise_mac.py running.',[['restartGame','Restart Skyrim at the chosen size','','Restart'],['Publish and restart at lens resolution','Calculate the size and restart','','Restart'],['restartPlan','Download the restart file','','Download'],['plan','Download the size file','','Download']],1],
  ['Rendering','',[['gpu','Draw effects on the graphics chip','Turn off if the phone shows wrong colors.'],['Inspect native rendering resources','Save a list of render targets','','Save'],['Inspect scene materials and lights','Save a list of materials and lights','Needs a running stream.','Save']],1],
  ['Distance data','Needs PhoneVR-depth.enable.',[['depthPreview','Show distance picture',''],['=depthMessage'],['=depthCanvas'],['depthVisual','Display as',''],['depthStrength','Strength',''],['depthEye','Eye',''],['depthReverse','Swap near and far',''],['depthLinear','Even distance scale',''],['depthAuto','Use the game camera range',''],['depthNear','Nearest',''],['depthFar','Farthest',''],['depthSide','Detail',''],['depthHz','Updates per second',''],['depthApply','Use detail and update rate','','Apply']],1]]]
];
const animalTiles=[['human','Human','Both eyes forward'],['predator','Predator','Slightly wider, eyes forward'],['horse-gentle','Horse, gentle','Eyes turned 20° outward'],['horse','Horse','Eyes turned 55° outward'],['horse-wide','Horse, wide','Eyes turned 70° outward'],['chameleon','Chameleon','Each eye looks fully sideways']];
const senseGroups={'Creatures':['thermal','motion','approach','retreat','acceleration','locomotion','gait','turning','vertical','creatureKind','raceSignature','behavior'],'Danger':['combat','hostility','threat','encounter','intent','attention','attack','casting','readiness','projectiles','projectileDanger','traps'],'Condition':['health','stamina','magicka','exertion'],'Smell, sound and heat':['scentProximity','scentTrail','heatTrail','thermalPersistence','movementSound','soundEvents'],'Light and surroundings':['lightBearing','lightProximity','lightSources','lightAim','sunDirection','weather','gameTime','material','environment'],'Mixed':['auto','context','combined']};
// The one thing to do next. s: what the game reports, h: what the phone reports, w and h: the wanted size.
function nextStep(s,h,want,held,saved){
 if(!s)return {at:0,warn:true,title:'Skyrim is not answering',text:'Start Skyrim through SKSE and wait for the main menu. This page reconnects by itself.'};
 if(!held)return {at:0,warn:true,title:'Another page is in control',text:'Only one page can change settings at a time.',go:'control',label:'Control from here'};
 if(!h||!h.online)return {at:0,title:'Connect your phone',text:'Open the phone link in the browser of your phone. It has to be on the same Wi-Fi as this computer.',go:'link',label:'Show phone link'};
 if(!h.armed)return {at:1,title:'Tap the button on your phone',text:'The phone is connected. Tap "Enter headset view" there and hold it sideways.'};
 if(!s.actualWidth)return {at:2,title:'Load a save in Skyrim',text:'The game has not drawn anything yet.'};
 if(s.actualWidth!==want[0]||s.actualHeight!==want[1]){
  // One side is right and the other too short: the system shrank the window to fit the screen. Restarting repeats that.
  if(s.actualWidth<=want[0]&&s.actualHeight<=want[1]&&(s.actualWidth===want[0]||s.actualHeight===want[1])){const usable=s.actualWidth>=64&&s.actualHeight>=64&&s.actualWidth%2===0&&s.actualHeight%2===0;
   return {at:2,warn:true,title:'The game window does not fit your screen',text:'Your lenses need '+want[0]+' × '+want[1]+', but the window was cut to '+s.actualWidth+' × '+s.actualHeight+'. On a Mac, turn on High Resolution Mode for this bottle in CrossOver, then restart Skyrim.'+(usable?' Or play now with a smaller picture.':''),...(usable?{go:'crop',label:'Use '+s.actualWidth+' × '+s.actualHeight}:{})};}
  if(saved)return {at:2,warn:true,title:'Now restart Skyrim',text:'The new size is saved. Save your game, quit, and start again through SKSE.'};
  return {at:2,warn:true,title:'Skyrim draws the wrong size',text:'It draws '+s.actualWidth+' × '+s.actualHeight+', but your phone setup needs '+want[0]+' × '+want[1]+'. Skyrim has to restart once to change this.',go:'size',label:'Set '+want[0]+' × '+want[1]};
 }
 if(h.mode===1&&h.playing)return {at:4,title:'You are streaming',text:(h.pfps/10).toFixed(0)+' pictures a second'+(h.latencyMs?', '+h.latencyMs+' ms delay':'')+'.'+(h.tracking?'':' Head tracking is off. It needs the https link on the phone.'),go:'stop',label:'Stop stream'};
 if(h.mode===1)return {at:3,title:'Starting the stream',text:'This takes a few seconds. If nothing happens, make sure Skyrim is not paused in a menu.',go:'stop',label:'Cancel'};
 return {at:3,title:'Ready to play',text:'Phone and game are set up. Put the phone in the headset after you start.',go:'start',label:'Start stream'};
}
// Regions cut to the size the game really draws, around the same lens centers. r: x, y, width, height per eye.
function cropRegions(r,w,h){return r.map(([x,y,rw,rh])=>{const nw=Math.min(rw,w),nh=Math.min(rh,h);return [x+Math.floor((rw-nw)/2),y+Math.floor((rh-nh)/2),nw,nh];});}
function make(tag,props,...children){const n=Object.assign(document.createElement(tag),props);n.append(...children);return n;}
function toaster(){let timer;const box=make('div',{id:'toast',hidden:true});box.setAttribute('role','status');document.body.append(box);return text=>{if(!text)return;box.textContent=text;box.hidden=false;clearTimeout(timer);timer=setTimeout(()=>{box.hidden=true;},7000);};}
function buildController(){
 const buttons=new Map(Array.from(remotePanel.querySelectorAll('button'),b=>[b.textContent,b])),find=key=>el(key)||buttons.get(key),toast=toaster();
 const press=key=>find(key).click();
 const watch=(node,skip)=>new MutationObserver(()=>{if(!skip?.test(node.textContent))toast(node.textContent);}).observe(node,{childList:true,characterData:true,subtree:true});
 // Lists get readable names; values stay the same.
 const mode=el('worldMode'),options=new Map(Array.from(mode.options,o=>[o.value,o])),chosen=mode.value;
 for(const [name,values] of Object.entries(senseGroups)){const group=make('optgroup',{label:name});for(const v of values)if(options.has(v))group.append(options.get(v));mode.append(group);}
 mode.value=chosen;
 for(const id of ['perceptionPreset','preset','pLcolor','pRcolor'])for(const o of el(id).options){const v=o.value;o.value=v;o.textContent=({neutral:'None',normal:'Normal',mono:'Black and white',dichromatic:'Two-color (dog, horse)',falsecolor:'False color',redfilter:'Red filter',slowvision:'Slow vision'})[v]||v[0].toUpperCase()+v.slice(1).replace('-',', ');}
 const tiles=make('div',{id:'tiles'});for(const [value,name,help] of animalTiles){const b=make('button',{type:'button'},make('strong',{textContent:name}),make('small',{textContent:help}));b.dataset.value=value;b.onclick=()=>{el('preset').value=value;press('loadPreset');el('preset').dispatchEvent(new Event('change',{bubbles:true}));press('applyProfile');};tiles.append(b);}document.body.append(tiles);
//)HTML",R"HTML(
 const sliders=[];
 const control=(row,node,unit)=>{
  if(node.type==='number'&&node.min!==''&&node.max!==''&&row.className==='row'){const slider=make('input',{type:'range',min:node.min,max:node.max,step:node.step&&node.step!=='any'?node.step:Number(node.max)-Number(node.min)>20?1:.005,value:node.value});slider.setAttribute('aria-hidden','true');slider.tabIndex=-1;
   slider.oninput=()=>{node.value=slider.value;node.dispatchEvent(new Event('input',{bubbles:true}));};slider.onchange=()=>node.dispatchEvent(new Event('change',{bubbles:true}));sliders.push([slider,node]);row.append(slider);}
  row.append(node);if(unit)row.append(make('span',{className:'unit',textContent:unit}));};
 const row=([key,title,help,extra])=>{
  if(key[0]==='='){const n=el(key.slice(1));if(!/^(tiles|previewImage|depthCanvas)$/.test(n.id))n.classList.add('note');return n;}
  const [a,b]=key.split('|'),first=find(a);if(!first)throw Error('No control '+a);
  const isButton=first.tagName==='BUTTON',caption=isButton?make('strong',{textContent:title}):make('label',{textContent:title});if(!isButton)caption.htmlFor=a;
  const text=make('div',{className:'txt'},caption);if(help)text.append(make('small',{textContent:help}));const r=make('div',{className:'row'},text);
  if(isButton){first.textContent=extra||title;first.setAttribute('aria-label',title);first.disabled=false;r.append(first);return r;}
  if(!b){control(r,first,extra);return r;}
  for(const [id,name] of [[a,'Left'],[b,'Right']]){const n=find(id),eye=make('span',{className:'eye'},name);n.setAttribute('aria-label',title+', '+name.toLowerCase()+' eye');
   if([...names,...regionIds].includes(id)){const nudge=d=>{const k=make('button',{type:'button',textContent:d<0?'−':'+'});k.setAttribute('aria-label',(d<0?'Less':'More')+': '+title+', '+name.toLowerCase());k.onclick=()=>{n.value=Math.max(regionIds.includes(id)?64:0,Number(n.value)+d);n.dispatchEvent(new Event('change',{bubbles:true}));};return k;};eye.append(nudge(-5),n,nudge(5));}else eye.append(n);r.append(eye);}
  return r;};
 const app=make('div',{id:'app'}),nav=make('nav',{},make('b',{textContent:'PhoneVR'})),main=make('main'),state=make('span'),primary=make('button',{type:'button',className:'main'}),bar=make('div',{id:'bar'},state,primary);nav.setAttribute('aria-label','Sections');
 main.append(bar);const sections={};
 for(const [id,title,intro,groups] of layoutPages){
  const section=make('section',{id:'page-'+id});if(id!=='play')section.append(make('h1',{textContent:title}));if(intro)section.append(make('p',{className:'intro',textContent:intro}));
  for(const [name,help,items,more] of groups){const box=more?make('details',{className:'more'},make('summary',{textContent:name})):make('div',{},make('h2',{textContent:name}));if(help)box.append(make('p',{className:'intro',textContent:help}));box.append(...items.map(row));section.append(box);}
  sections[id]=section;main.append(section);const b=make('button',{type:'button',textContent:title});b.onclick=()=>show(id);b.dataset.page=id;nav.append(b);}
 const show=id=>{if(!sections[id])id='play';for(const [k,s] of Object.entries(sections))s.hidden=k!==id;for(const b of nav.querySelectorAll('button'))b.toggleAttribute('aria-current',b.dataset.page===id);try{sessionStorage.setItem('phonevr-page',id);}catch{}scrollTo(0,0);if(ready)refresh();};let ready=false;
 const headline=make('h1'),detail=make('p'),link=make('code',{id:'link',hidden:true}),act=make('button',{type:'button',className:'main'}),lenses=make('button',{type:'button',textContent:'Calibrate lenses',hidden:true}),next=make('div',{id:'next'},headline,detail,link,act,lenses),steps=make('ol',{id:'steps'});next.setAttribute('aria-live','polite');
 for(const name of ['Connect phone','Enter headset view','Match picture size','Start stream'])steps.append(make('li',{},name,make('small')));
 sections.play.prepend(next,steps);
 // Whatever is left belongs to the old page; keep it for the code that reads it.
 const old=make('div',{id:'old',hidden:true});for(const n of Array.from(document.body.children))if(!['SCRIPT','STYLE'].includes(n.tagName)&&!['view','remote','toast','waitingNote'].includes(n.id))old.append(n);
 app.append(nav,main);document.body.prepend(app);document.body.append(old);document.body.classList.remove('controller');updateControls();
 let saved='',game=null,current={};
 const actions={control:()=>press('Take control'),start:()=>press('Start headset'),stop:()=>press('Stop headset'),
  size:async()=>{await applyRes.onclick();if(/saved/i.test(el('status').textContent))saved=values().slice(0,2).join();refresh();},
  crop:()=>{backupSettings();const ids=[['leftX','leftY','lw','lh'],['rightX','rightY','rw','rh']],w=game.actualWidth,h=game.actualHeight;cropRegions(ids.map(e=>e.map(id=>Number(el(id).value))),w,h).forEach((r,e)=>r.forEach((v,i)=>{el(ids[e][i]).value=v;}));el('width').value=w;el('height').value=h;document.dispatchEvent(new Event('change'));pending=true;refresh();},
  link:async()=>{try{const r=await api('/pair-link');if(!r.ok)throw Error(await r.text());const u=new URL(location.origin+'/');u.searchParams.set('token',(await r.text()).trim());const local=/^(localhost|127\.)/.test(location.hostname);link.textContent=u.href;link.hidden=false;if(local)toast('Replace "'+location.hostname+'" in the link with the Wi-Fi address of this computer.');}catch(e){toast(explainFailure(e));}}};
 lenses.onclick=()=>press('Guided calibration');
 act.onclick=primary.onclick=()=>actions[current.go]?.();
 const refresh=()=>{
  current=nextStep(game,remoteHead,values(),leaseHeld,saved===values().slice(0,2).join());
  headline.textContent=current.title;detail.textContent=current.text;next.classList.toggle('warn',!!current.warn);lenses.hidden=!(leaseHeld&&remoteHead?.online&&remoteHead.armed&&!remoteHead.playing);act.hidden=!current.go;act.textContent=current.label||'';if(current.go!=='link')link.hidden=true;
  Array.from(steps.children).forEach((n,i)=>{n.className=i<current.at?'ok':i===current.at?'now':'';n.lastChild.textContent=i<current.at?'Done':i===current.at?'Do this now':'Later';});
  state.textContent=current.title;bar.hidden=!sections.play.hidden;primary.hidden=!current.go;primary.textContent=current.label||'';
  for(const [slider,node] of sliders)if(document.activeElement!==slider&&slider.value!==node.value)slider.value=node.value;
  for(const id of ['previewStatus','depthMessage'])el(id).hidden=el(id).textContent==='Disabled';
  for(const b of tiles.children)b.setAttribute('aria-pressed',String(b.dataset.value===el('preset').value));};
 const poll=async()=>{try{const r=await api('/status');game=r.ok?await r.json():null;}catch{game=null;}refresh();};
 watch(actionStatus);watch(el('status'));watch(roleStatus,/settings synchronized$/);
 let start='play';try{start=sessionStorage.getItem('phonevr-page')||start;}catch{}ready=true;show(start);poll();setInterval(poll,1500);setInterval(refresh,500);
}
function buildHeadset(){
 const buttons=new Map(Array.from(remotePanel.querySelectorAll('button'),b=>[b.textContent,b])),named=(old,text)=>{const b=buttons.get(old);b.textContent=text;return b;};
 const enter=named('Enable headset','Enter headset view');enter.className='main';
 const tracking=make('details',{open:!isSecureContext},make('summary',{textContent:'Head tracking'}),make('p',{className:'note',textContent:isSecureContext?'Starts with the headset view. Look straight ahead, then recenter.':'Off: your browser only allows this on the https address.'}),
  named('Enable tracking','Turn on or off'),named('Recenter','Recenter'),named('Calibrate tracking axes','Fix wrong direction'),named('Reset tracking axes','Reset direction'),named('Start or stop position tracking (WebXR)','Track position (WebXR)'),el('trackingStatus'));
 const steps=make('ol',{},...['Turn the phone sideways.','Tap the button below.','Press "Start stream" on the computer.'].map(textContent=>make('li',{textContent})));
 const screen=make('div',{id:'hs'},make('h1',{textContent:'Your phone is the headset'}),steps,enter,tracking,actionStatus,connectionStatus);
 roleBar.style.cssText='';roleStatus.hidden=true;remotePanel.hidden=true;roleBar.append(screen);
 // Without fullscreen (iPhone) there is no gesture to leave, so a tap on the waiting screen does it.
 waitingNote.onclick=()=>{headsetArmed=false;showWaiting();roleBar.style.display='block';};
}
if(role==='controller')buildController();else buildHeadset();
</script>)HTML"};
const std::string& page(){static const std::string html=[]{std::string out;for(auto part:pageParts)out+=part;return out;}();return html;}
bool number(std::string_view q,std::string_view key,unsigned& v){size_t p=0;while(p<q.size()&&!q.substr(p).starts_with(key)){auto next=q.find('&',p);if(next==q.npos)return false;p=next+1;}if(p>=q.size())return false;p+=key.size();auto end=q.find('&',p);auto a=q.substr(p,end-p);auto r=std::from_chars(a.data(),a.data()+a.size(),v);return r.ec==std::errc{}&&r.ptr==a.data()+a.size();}
// Use the Windows Documents known folder inside the active Wine bottle.
std::filesystem::path prefsPath(){
    PWSTR raw=nullptr;
    if(FAILED(SHGetKnownFolderPath(FOLDERID_Documents,0,nullptr,&raw))) throw std::runtime_error("Documents folder unavailable");
    std::filesystem::path docs(raw);CoTaskMemFree(raw);
    auto overridePath=std::filesystem::path("Data/SKSE/Plugins/PhoneVR-prefs-path.txt");
    if(std::filesystem::exists(overridePath)){
        std::ifstream in(overridePath);std::string line;std::getline(in,line);if(!line.empty()&&line.back()=='\r')line.pop_back();
        auto p=std::filesystem::u8path(line);if(!p.is_absolute()||_wcsicmp(p.filename().c_str(),L"SkyrimPrefs.ini")!=0)throw std::runtime_error("Invalid preferences override");return p;
    }
    auto base=docs/L"My Games";auto standard=base/L"Skyrim Special Edition"/L"SkyrimPrefs.ini";auto gog=base/L"Skyrim Special Edition GOG"/L"SkyrimPrefs.ini";
    bool a=std::filesystem::is_regular_file(standard),b=std::filesystem::is_regular_file(gog);
    if(a==b)throw std::runtime_error("Cannot identify one preferences file; set PhoneVR-prefs-path.txt");return a?standard:gog;
}
void applyPrefs(unsigned w,unsigned h,unsigned effects=0,unsigned independent=0){
    auto p=prefsPath();if(!std::filesystem::is_regular_file(p))throw std::runtime_error("Preferences file missing");
    auto stamp=std::to_wstring(std::chrono::system_clock::now().time_since_epoch().count());
    auto backup=p;backup+=L".phonevr-"+stamp+L".bak";auto temp=p;temp+=L".phonevr-"+stamp+L".tmp";
    std::filesystem::copy_file(p,backup);std::filesystem::copy_file(p,temp);
    try{
        auto write=[&](const wchar_t* key,const std::wstring& value){if(!WritePrivateProfileStringW(L"Display",key,value.c_str(),temp.c_str()))throw std::runtime_error("INI write failed");};
        write(L"iSize W",std::to_wstring(w));write(L"iSize H",std::to_wstring(h));write(L"bFull Screen",L"0");write(L"bBorderless",L"0");
        write(L"iVSyncPresentInterval",independent?L"0":L"1");
        write(L"bPhoneVRIndependent",independent?L"1":L"0");
        if(effects&1)write(L"bSAOEnable",L"0");
        if(effects&2)write(L"bScreenSpaceReflectionEnabled",L"0");
        if(effects&4)write(L"bDoDepthOfField",L"0");
        if(effects&8)write(L"bLensFlare",L"0");
        WritePrivateProfileStringW(nullptr,nullptr,nullptr,temp.c_str());
        if(GetPrivateProfileIntW(L"Display",L"iSize W",0,temp.c_str())!=w||GetPrivateProfileIntW(L"Display",L"iSize H",0,temp.c_str())!=h||GetPrivateProfileIntW(L"Display",L"iVSyncPresentInterval",99,temp.c_str())!=(independent?0u:1u)||GetPrivateProfileIntW(L"Display",L"bPhoneVRIndependent",99,temp.c_str())!=independent)throw std::runtime_error("INI verification failed");
        if(!MoveFileExW(temp.c_str(),p.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))throw std::runtime_error("INI replacement failed");
        logger::info("PhoneVR saved requested resolution {}x{}; restart Skyrim",w,h);
    }catch(...){std::error_code ec;std::filesystem::remove(temp,ec);throw;}
}
// Skyrim writes its own preferences when it quits, which would undo a resolution applied while it ran.
struct PendingPrefs { std::mutex lock; unsigned w=0,h=0,effects=0,independent=0; };
PendingPrefs& pendingPrefs(){static PendingPrefs p;return p;}
void keepPrefsOnQuit() noexcept {
    try{
        auto& p=pendingPrefs();std::lock_guard l(p.lock);if(!p.w)return;
        // Memory for a save that is still to come, the file for one that already happened.
        if(auto* prefs=RE::INIPrefSettingCollection::GetSingleton()){
            const auto integer=[&](std::string_view name,unsigned v){if(auto* setting=prefs->GetSetting(name))setting->data.i=static_cast<std::int32_t>(v);};
            const auto flag=[&](std::string_view name,bool v){if(auto* setting=prefs->GetSetting(name))setting->data.b=v;};
            integer("iSize W:Display",p.w);integer("iSize H:Display",p.h);integer("iVSyncPresentInterval:Display",p.independent?0u:1u);
            flag("bFull Screen:Display",false);flag("bBorderless:Display",false);
            if(p.effects&1)flag("bSAOEnable:Display",false);
            if(p.effects&2)flag("bScreenSpaceReflectionEnabled:Display",false);
            if(p.effects&4)flag("bDoDepthOfField:Display",false);
            if(p.effects&8)flag("bLensFlare:Display",false);
        }
        applyPrefs(p.w,p.h,p.effects,p.independent);
    }catch(const std::exception& e){logger::warn("PhoneVR preferences on quit: {}",e.what());}catch(...){}
}
std::mutex videoGate;
void invalidateRtcSession();
void applyPose(const std::array<float,4>& q,const std::array<float,3>& position){auto& s=state();std::lock_guard l(s.lock);s.pose=q;s.position=position;s.poseTime=Clock::now();}
// Metres, same integer mapping as pose components.
bool decodePosition(const std::array<unsigned,3>& raw,std::array<float,3>& p){for(unsigned i=0;i<3;++i){if(raw[i]>200000)return false;p[i]=float(raw[i])/100000.f-1.f;}return true;}
// Pose components arrive as integers 0..200000 mapped to -1..1.
bool decodePose(const std::array<unsigned,4>& raw,std::array<float,4>& q){
    float norm=0;for(unsigned i=0;i<4;++i){if(raw[i]>200000)return false;q[i]=float(raw[i])/100000.f-1.f;norm+=q[i]*q[i];}
    if(norm<.9f||norm>1.1f)return false;for(auto& v:q)v/=std::sqrt(norm);return true;
}
// Control socket: headset poses and clock sync in, desired state and depth out.
struct SocketClient { SOCKET socket; deviceaccess::Role role; std::string in,out; Clock::time_point seen=Clock::now(); unsigned mode=~0u,recenter=~0u; bool depth=false; std::array<Clock::time_point,2> depthAt{}; };
std::mutex socketLock;
std::vector<SocketClient> socketQueue;
bool socketTaken=false; // HTTP worker only: serve() handed the connection to socketLoop
constexpr size_t maxSockets=4,maxSocketOutput=262144;
bool socketMessage(SocketClient& client,const std::string& text){
    std::istringstream in(text);std::string kind;in>>kind;
    if(kind=="T"){ // clock exchange: echo the phone timestamp with server time
        std::string stamp;in>>stamp;if(stamp.size()>24||stamp.find_first_not_of("0123456789.")!=stamp.npos)return false;
        client.out+=websocket::frame(websocket::Opcode::text,std::format("T {} {:.3f}",stamp,clockMs(Clock::now())));return true;
    }
    if(client.role!=deviceaccess::Role::headset)return true;
    if(kind=="P"){std::array<unsigned,4> raw{};for(auto& v:raw)if(!(in>>v))return false;std::array<float,4> q{};if(!decodePose(raw,q))return false;std::array<float,3> p{};if(std::array<unsigned,3> xyz{};in>>xyz[0]&&(!(in>>xyz[1]>>xyz[2])||!decodePosition(xyz,p)))return false;applyPose(q,p);return true;}
    if(kind=="D"){unsigned enabled=0;in>>enabled;client.depth=enabled==1;return true;}
    return true;
}
void queueDepth(SocketClient& client){
    if(!client.depth||!client.out.empty())return; // never build a backlog of stale depth
    auto& s=state();std::string packet;
    {std::lock_guard l(s.lock);const auto now=Clock::now();
        for(unsigned e=0;e<2;++e){const auto& eye=s.eyeDepth[e];
            if(!s.depthRead||eye.generation!=s.generation||now>=s.expires||!eye.valid||eye.at==client.depthAt[e]||now-eye.at>std::chrono::seconds(1))continue;
            client.depthAt[e]=eye.at;
            // Header: eye, valid camera, serial, age; then 16 camera floats, planes and grid (little endian).
            const std::uint32_t head[2]={e,eye.camera.valid?1u:0u};const double numbers[2]={double(eye.serial),clockMs(now)-clockMs(eye.at)};
            std::array<float,18> values{};std::copy(eye.camera.rotation.begin(),eye.camera.rotation.end(),values.begin());std::copy(eye.camera.origin.begin(),eye.camera.origin.end(),values.begin()+9);std::copy(eye.camera.frustum.begin(),eye.camera.frustum.end(),values.begin()+12);values[16]=eye.planes[0];values[17]=eye.planes[1];
            packet.assign(reinterpret_cast<const char*>(head),sizeof(head));packet.append(reinterpret_cast<const char*>(numbers),sizeof(numbers));packet.append(reinterpret_cast<const char*>(values.data()),sizeof(values));packet.append(reinterpret_cast<const char*>(eye.grid.data()),eye.grid.size());
            break;
        }}
    if(!packet.empty())client.out+=websocket::frame(websocket::Opcode::binary,packet);
}
// False closes the connection.
bool serviceSocket(SocketClient& client){
    const auto now=Clock::now();char buffer[2048];
    for(int reads=0;reads<8;++reads){
        const int n=recv(client.socket,buffer,static_cast<int>(sizeof(buffer)),0);
        if(n==0)return false;
        if(n<0){if(WSAGetLastError()!=WSAEWOULDBLOCK)return false;break;}
        client.in.append(buffer,static_cast<size_t>(n));client.seen=now;
        for(websocket::Message m;;){
            const auto result=websocket::parse(client.in,m);
            if(result==websocket::Parse::invalid)return false;
            if(result==websocket::Parse::incomplete)break;
            if(m.opcode==websocket::Opcode::close)return false;
            if(m.opcode==websocket::Opcode::ping)client.out+=websocket::frame(websocket::Opcode::pong,m.payload);
            if(m.opcode==websocket::Opcode::text&&!socketMessage(client,m.payload))return false;
        }
    }
    if(now-client.seen>std::chrono::seconds(15))return false;
    const unsigned mode=remoteMode,recenter=recenterSerial;
    if(mode!=client.mode||recenter!=client.recenter){client.mode=mode;client.recenter=recenter;client.out+=websocket::frame(websocket::Opcode::text,std::format("M {} {}",mode,recenter));}
    queueDepth(client);
    if(client.out.size()>maxSocketOutput)return false;
    while(!client.out.empty()){
        const int n=send(client.socket,client.out.data(),static_cast<int>(std::min<size_t>(client.out.size(),65536)),0);
        if(n<=0)return n<0&&WSAGetLastError()==WSAEWOULDBLOCK;
        client.out.erase(0,static_cast<size_t>(n));
    }
    return true;
}
void socketLoop() noexcept {
    std::vector<SocketClient> clients;
    phonevr::ScopeExit cleanup([&]() noexcept {std::lock_guard l(socketLock);for(auto& c:clients)closesocket(c.socket);for(auto& c:socketQueue)closesocket(c.socket);socketQueue.clear();});
    while(state().running){
        try{
            {std::lock_guard l(socketLock);while(!socketQueue.empty()){clients.push_back(std::move(socketQueue.back()));socketQueue.pop_back();}}
            for(size_t i=0;i<clients.size();){
                bool keep=false;try{keep=serviceSocket(clients[i]);}catch(...){health(HealthEvent::clientException);}
                if(keep)++i;else{closesocket(clients[i].socket);clients.erase(clients.begin()+static_cast<std::ptrdiff_t>(i));}
            }
            while(clients.size()>maxSockets){closesocket(clients.front().socket);clients.erase(clients.begin());} // newest connections win
        }catch(...){health(HealthEvent::clientException);}
        std::this_thread::sleep_for(std::chrono::milliseconds(clients.empty()?50:2));
    }
}
// Settings the native side is actually using, for comparison with requested settings.
std::string appliedJson(){
    const auto profile=plugin::pairProfile.load();std::string encoder;unsigned rate=0;
    {std::lock_guard gate(videoGate);encoder=phonevideo::activeEncoder();rate=phonevideo::activeBitrate();}
    auto eye=[](const eyeprofile::Eye& e){return std::format("[{},{},{},{},{},{},{}]",e.yaw,e.pitch,e.roll,e.hfov,e.x,e.y,e.z);};
    auto flag=[](bool v){return v?"true":"false";};
    auto& s=state();std::lock_guard l(s.lock);
    return std::format("{{\"width\":{},\"height\":{},\"active\":{},\"quality\":{},\"black\":{},\"fps\":{},\"bitrate\":{},\"encoder\":\"{}\",\"independent\":{},\"depthRead\":{},\"depthSide\":{},\"depthHz\":{},\"gpuDepth\":{},\"gpuNv12\":{},\"sparsePresent\":{},\"pairs\":{},\"encodedPairs\":{},\"unsentPairs\":{},\"rejectedPairs\":{},\"separation\":{},\"convergence\":{},\"overscan\":{},\"left\":{},\"right\":{}}}",
        s.actualWidth,s.actualHeight,flag(Clock::now()<s.expires),s.quality,flag(s.black),s.fps,rate?rate:s.bitrate,encoder,flag(independentTiming()),flag(s.depthRead),s.depthSide,s.depthHz,flag(s.gpuDepth),flag(s.pairPlanar),flag(s.sparsePresent),s.sequence,s.encodedPairs,s.unsentPairs,s.rejectedPairs,profile->separation,profile->convergence,profile->overscan,eye(profile->left),eye(profile->right));
}
void serve(SOCKET c){
    BOOL noDelay=TRUE;setsockopt(c,IPPROTO_TCP,TCP_NODELAY,reinterpret_cast<const char*>(&noDelay),sizeof(noDelay));
    DWORD timeout=1000;setsockopt(c,SOL_SOCKET,SO_RCVTIMEO,reinterpret_cast<const char*>(&timeout),static_cast<int>(sizeof(timeout)));setsockopt(c,SOL_SOCKET,SO_SNDTIMEO,reinterpret_cast<const char*>(&timeout),static_cast<int>(sizeof(timeout)));
    std::string req;char buf[1024];auto deadline=Clock::now()+std::chrono::seconds(2);while(req.find("\r\n\r\n")==req.npos&&req.size()<65536){if(!state().running||Clock::now()>=deadline)return;int n=recv(c,buf,static_cast<int>(sizeof(buf)),0);if(n<=0)return;req.append(buf,static_cast<size_t>(n));}
    if(req.find("\r\n\r\n")==req.npos||req.size()>65536)return;
    bool post=req.starts_with("POST ");if(!post&&!req.starts_with("GET "))return;size_t offset=post?5:4;auto end=req.find(' ',offset);if(end==req.npos)return;auto target=req.substr(offset,end-offset);auto mark=target.find('?');auto path=target.substr(0,mark);auto query=mark==target.npos?std::string{}:target.substr(mark+1);auto& s=state();
    using deviceaccess::Role;
    Role access=Role::none;unsigned credentials=0;
    for(size_t p=0;p<query.size();){auto e=query.find('&',p);auto part=query.substr(p,e-p);if(part.starts_with("token=")){++credentials;if(part=="token="+s.token)access=Role::controller;else if(part=="token="+s.headsetToken)access=Role::headset;}if(e==query.npos)break;p=e+1;}
    if(credentials!=1||!deviceaccess::allowed(access,path,post)){msg(c,"403 Forbidden","Device permission denied");return;}
    if(path=="/"){auto html=page();auto pos=html.find("const role=new URLSearchParams(location.search).get('role')==='headset'?'headset':'controller';");if(pos==html.npos){msg(c,"500 Internal Server Error","Role initialization failed");return;}html.replace(pos,strlen("const role=new URLSearchParams(location.search).get('role')==='headset'?'headset':'controller';"),access==Role::headset?"const role='headset';":"const role='controller';");reply(c,"200 OK","text/html; charset=utf-8",html.data(),html.size());return;}
    if(path=="/ws"){
        const auto key=websocket::header(req,"Sec-WebSocket-Key");
        if(_stricmp(websocket::header(req,"Upgrade").c_str(),"websocket")!=0||key.size()!=24||websocket::header(req,"Sec-WebSocket-Version")!="13"){msg(c,"400 Bad Request","WebSocket upgrade required");return;}
        const auto head="HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: "+websocket::acceptKey(key)+"\r\n\r\n";
        u_long nonblocking=1;if(!sendall(c,head.data(),head.size())||ioctlsocket(c,FIONBIO,&nonblocking)!=0)return;
        SocketClient client{c,access};client.in=req.substr(req.find("\r\n\r\n")+4);
        {std::lock_guard l(socketLock);if(socketQueue.size()>=maxSockets)return;socketQueue.push_back(std::move(client));}
        socketTaken=true;return;
    }
    if(path=="/clock"){msg(c,"200 OK",std::format("{:.3f}",clockMs(Clock::now())));return;}
    if(path=="/applied"){auto body=appliedJson();reply(c,"200 OK","application/json",body.data(),body.size());return;}
    if(post&&access==Role::controller){
        auto pos=query.find("ctl=");const auto id=pos==query.npos||(pos&&query[pos-1]!='&')?std::string{}:query.substr(pos+4,query.find('&',pos)-pos-4);const auto now=Clock::now();
        if(path=="/controller-lease"){
            unsigned take=0,release=0;number(query,"take=",take);number(query,"release=",release);
            if(release==1){lease.release(id);msg(c,"200 OK","Released");return;}
            if(lease.claim(id,take==1,now))msg(c,"200 OK","Granted");else msg(c,"423 Locked","Another controller is active");
            return;
        }
        if(!lease.permits(id,now)){msg(c,"423 Locked","Another controller is active; take control first");return;}
    }
    if(path=="/pair-link"){msg(c,"200 OK",s.headsetToken);return;}
    if(path=="/profiles"){
        auto file=std::filesystem::path("Data/SKSE/Plugins/PhoneVR-profiles.hex");
        if(post){auto pos=query.find("&data=");auto hex=pos==query.npos?std::string{}:query.substr(pos+6);if(hex.empty()||hex.size()>24000||hex.size()%2||hex.find_first_not_of("0123456789abcdef")!=hex.npos){msg(c,"400 Bad Request","Invalid profile collection");return;}try{auto bp=query.find("&base=");if(bp==query.npos||bp>pos){msg(c,"409 Conflict","Missing preset revision");return;}auto base=query.substr(bp+6,pos-bp-6);std::ifstream current(file,std::ios::binary);std::string old(24001,'\0');current.read(old.data(),old.size());old.resize(static_cast<size_t>(current.gcount()));current.close();if(old!=base){msg(c,"409 Conflict","Presets changed; reload and retry");return;}auto tmp=file;tmp+=L".tmp";{std::ofstream out(tmp,std::ios::binary);out<<hex;out.close();if(!out)throw std::runtime_error("Write failed");}if(!MoveFileExW(tmp.c_str(),file.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))throw std::runtime_error("Replace failed");msg(c,"200 OK","OK");}catch(...){msg(c,"500 Internal Server Error","Profile save failed");}return;}
        std::ifstream in(file,std::ios::binary);std::string hex(24001,'\0');in.read(hex.data(),hex.size());hex.resize(static_cast<size_t>(in.gcount()));if(hex.size()>24000){msg(c,"500 Internal Server Error","Profile collection too large");return;}msg(c,"200 OK",hex);return;
    }
    // Only the HTTP worker owns remote state. It is intentionally not persisted.
    static unsigned headLatency=0,headPressure=0;
    static unsigned headW=0,headH=0,headArmed=0,headPlaying=0,headTracking=0,headFps=0,headGaps=0,headAck=0,headTransport=0,headBattery=0;
    static Clock::time_point headSeen{};
    if(path=="/headset-status"){
        unsigned w=0,h=0,a=0,p=0,t=0;
        if(!post||!number(query,"w=",w)||!number(query,"h=",h)||!number(query,"armed=",a)||!number(query,"playing=",p)||!number(query,"tracking=",t)||w<1||h<1||w>16384||h>16384||a>1||p>1||t>1){msg(c,"400 Bad Request","Invalid headset status");return;}
        unsigned fps=0,gaps=0,ack=0,transport=0,battery=0;number(query,"transport=",transport);number(query,"battery=",battery);headTransport=transport<=2?transport:0;headBattery=battery<=202?battery:0;number(query,"ack=",ack);headAck=ack;unsigned latency=0,pressure=0;number(query,"latency=",latency);number(query,"pressure=",pressure);headLatency=std::min(latency,10000u);headPressure=pressure<=4?pressure:0;number(query,"pfps=",fps);number(query,"pgaps=",gaps);headFps=std::min(fps,2400u);headGaps=std::min(gaps,1000000000u);headW=w;headH=h;headArmed=a;headPlaying=p;headTracking=t;headSeen=Clock::now();msg(c,"200 OK","OK");return;
    }
    if(path=="/remote-recenter"){if(!post){msg(c,"400 Bad Request","POST required");return;}++recenterSerial;msg(c,"200 OK","OK");return;}
    if(path=="/remote-mode"){
        if(post){unsigned m=0;if(!number(query,"mode=",m)||m>2){msg(c,"400 Bad Request","Invalid remote mode");return;}remoteMode=m;msg(c,"200 OK","OK");return;}
        bool online=Clock::now()-headSeen<std::chrono::seconds(4);
        auto body=std::format("{{\"mode\":{},\"recenter\":{},\"online\":{},\"w\":{},\"h\":{},\"armed\":{},\"playing\":{},\"tracking\":{},\"pfps\":{},\"pgaps\":{},\"ack\":{},\"transport\":{},\"battery\":{},\"latencyMs\":{},\"pressure\":{}}}",remoteMode.load(),recenterSerial.load(),online?"true":"false",headW,headH,online&&headArmed?"true":"false",online&&headPlaying?"true":"false",online&&headTracking?"true":"false",online?headFps:0,online?headGaps:0,online?headAck:0,online?headTransport:0,online?headBattery:0,online?headLatency:0,online?headPressure:0);
        reply(c,"200 OK","application/json",body.data(),body.size());return;
    }
    if(path=="/calibration"){
        // Only the HTTP worker runs this. The controller renews the picture while it is calibrating.
        static std::string scene;static Clock::time_point until{};
        if(post){
            const auto pos=query.find("&data=");if(pos==query.npos){msg(c,"400 Bad Request","Missing calibration picture");return;}
            auto hex=query.substr(pos+6);if(hex.size()>4000||hex.size()%2||hex.find_first_not_of("0123456789abcdef")!=hex.npos){msg(c,"400 Bad Request","Invalid calibration picture");return;}
            scene=std::move(hex);until=Clock::now()+std::chrono::seconds(6);msg(c,"200 OK","OK");return;
        }
        msg(c,"200 OK",Clock::now()<until?scene:std::string{});return;
    }
    if(path=="/shared-backup"){
        auto file=std::filesystem::path("Data/SKSE/Plugins/PhoneVR-shared.hex.bak");
        std::ifstream in(file,std::ios::binary);std::string hex(24001,'\0');in.read(hex.data(),hex.size());hex.resize(static_cast<size_t>(in.gcount()));
        if(hex.empty()||hex.size()>24000||hex.size()%2||hex.find_first_not_of("0123456789abcdef")!=hex.npos){msg(c,"404 Not Found","No valid settings backup");return;}msg(c,"200 OK",hex);return;
    }
    if(path=="/shared"){
        auto file=std::filesystem::path("Data/SKSE/Plugins/PhoneVR-shared.hex");
        if(post){auto pos=query.find("&data=");if(pos==query.npos){msg(c,"400 Bad Request","Missing settings");return;}auto hex=query.substr(pos+6);if(hex.empty()||hex.size()>24000||hex.size()%2||hex.find_first_not_of("0123456789abcdef")!=hex.npos){msg(c,"400 Bad Request","Invalid settings encoding");return;}
            try{auto bp=query.find("&base=");if(bp==query.npos||bp>pos){msg(c,"409 Conflict","Missing settings revision");return;}auto base=query.substr(bp+6,pos-bp-6);std::ifstream current(file,std::ios::binary);std::string old(24001,'\0');current.read(old.data(),old.size());old.resize(static_cast<size_t>(current.gcount()));current.close();if(old!=base){msg(c,"409 Conflict","Settings changed on server");return;}if(!old.empty()){auto bak=file;bak+=L".bak";auto bt=bak;bt+=L".tmp";{std::ofstream out(bt,std::ios::binary);out<<old;out.close();if(!out)throw std::runtime_error("Backup failed");}if(!MoveFileExW(bt.c_str(),bak.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))throw std::runtime_error("Backup replacement failed");}auto tmp=file;tmp+=L".tmp";{std::ofstream out(tmp,std::ios::binary);out<<hex;out.close();if(!out)throw std::runtime_error("Settings write failed");}if(!MoveFileExW(tmp.c_str(),file.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))throw std::runtime_error("Settings replacement failed");msg(c,"200 OK","OK");}catch(const std::exception& e){msg(c,"500 Internal Server Error",e.what());}return;}
        std::ifstream in(file,std::ios::binary);std::string hex;if(in){hex.resize(24001);in.read(hex.data(),hex.size());hex.resize(static_cast<size_t>(in.gcount()));if(hex.size()>24000){msg(c,"500 Internal Server Error","Settings too large");return;}}msg(c,"200 OK",hex);return;
    }
    if(path=="/fps"){std::lock_guard gate(videoGate);unsigned f=0;if(!post||!number(query,"fps=",f)||f<10||f>60){msg(c,"400 Bad Request","Invalid FPS");return;}if(!phonevideo::setFPS(f)){msg(c,"409 Conflict","Encoder unavailable");return;}{std::lock_guard l(s.lock);s.fps=f;}msg(c,"200 OK","OK");return;}
    if(path=="/bitrate"){std::lock_guard gate(videoGate);unsigned b=0;if(!post||!number(query,"kbps=",b)||b<500||b>20000){msg(c,"400 Bad Request","Invalid bitrate");return;}if(!phonevideo::setBitrate(b)){msg(c,"409 Conflict","Encoder unavailable");return;}{std::lock_guard l(s.lock);s.bitrate=b;}msg(c,"200 OK","OK");return;}
    if(path=="/pose"){
        if(!post){msg(c,"405 Method Not Allowed","POST required");return;}
        std::array<unsigned,4> raw{};std::array<float,4> q{};for(unsigned i=0;i<4;i++)if(!number(query,"q"+std::to_string(i)+"=",raw[i])){msg(c,"400 Bad Request","Invalid pose");return;}
        if(!decodePose(raw,q)){msg(c,"400 Bad Request","Invalid quaternion");return;}std::array<float,3> p{};if(std::array<unsigned,3> xyz{};number(query,"p0=",xyz[0])&&(!number(query,"p1=",xyz[1])||!number(query,"p2=",xyz[2])||!decodePosition(xyz,p))){msg(c,"400 Bad Request","Invalid position");return;}applyPose(q,p);msg(c,"200 OK","OK");return;
    }
    if(path=="/apply-resolution"){
        if(!post){msg(c,"405 Method Not Allowed","POST required");return;}
        unsigned w=0,h=0;if(!number(query,"w=",w)||!number(query,"h=",h)||w<64||h<64||w>maxSide||h>maxSide||w%2||h%2){msg(c,"400 Bad Request","Even dimensions 64-2048 required");return;}
        unsigned effects=0;number(query,"effects=",effects);unsigned independent=0;number(query,"independent=",independent);if(independent>1){msg(c,"400 Bad Request","Invalid timing mode");return;}try{applyPrefs(w,h,effects,independent);{auto& p=pendingPrefs();std::lock_guard pending(p.lock);p.w=w;p.h=h;p.effects=effects;p.independent=independent;}msg(c,"200 OK","Preferences saved and backed up. Save your game, quit normally, then restart through SKSE. Verify actual resolution before streaming.");}catch(const std::exception& e){logger::warn("PhoneVR preferences: {}",e.what());msg(c,"500 Internal Server Error",e.what());}return;
    }
    if(path=="/restart"){
        unsigned w=0,h=0;if(!post||!number(query,"w=",w)||!number(query,"h=",h)||w<64||h<64||w>maxSide||h>maxSide||w%2||h%2){msg(c,"400 Bad Request","Invalid restart dimensions");return;}
        auto base=std::filesystem::path("Data/SKSE/Plugins");auto arm=base/"PhoneVR-supervisor.arm";auto request=base/"PhoneVR-restart.json";auto tmp=base/"PhoneVR-restart.tmp";
        HWND window;{std::lock_guard l(s.lock);window=s.window;}DWORD pid=0;
        if(!window||!GetWindowThreadProcessId(window,&pid)||pid!=GetCurrentProcessId()){msg(c,"409 Conflict","Game window unavailable");return;}
        try{std::ifstream in(arm);std::string nonce;in>>nonce;if(nonce.size()!=32||nonce.find_first_not_of("0123456789abcdef")!=std::string::npos){msg(c,"409 Conflict","Mac supervisor not armed");return;}
        {std::ofstream out(tmp);out<<"{\"nonce\":\""<<nonce<<"\",\"schema\":2,\"renderWidth\":"<<w<<",\"renderHeight\":"<<h<<"}";out.close();if(!out)throw std::runtime_error("Restart request write failed");}
        if(!MoveFileExW(tmp.c_str(),request.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))throw std::runtime_error("Restart request replacement failed");
        if(!PostMessageW(window,WM_CLOSE,0,0)){std::filesystem::remove(request);throw std::runtime_error("Close request failed");}msg(c,"200 OK","Restart requested; supervisor waits for game exit");
        }catch(const std::exception& e){msg(c,"500 Internal Server Error",e.what());}return;
    }
    if(path=="/quit"){
        if(!post){msg(c,"405 Method Not Allowed","POST required");return;}
        HWND window;{std::lock_guard l(s.lock);window=s.window;}
        DWORD pid=0;if(!window||!GetWindowThreadProcessId(window,&pid)||pid!=GetCurrentProcessId()){msg(c,"409 Conflict","Game window unavailable; quit manually");return;}
        if(!PostMessageW(window,WM_CLOSE,0,0)){msg(c,"500 Internal Server Error","Close request failed");return;}msg(c,"200 OK","Close requested; restart manually through SKSE");return;
    }
    if(path=="/profile"){
        if(!post){msg(c,"405 Method Not Allowed","POST required");return;}
        auto pos=query.find("ini=");if(pos==query.npos){msg(c,"400 Bad Request","Missing profile");return;}
        auto hex=query.substr(pos+4);hex=hex.substr(0,hex.find('&'));std::string decoded;
        if(hex.size()>8192||hex.size()%2){msg(c,"400 Bad Request","Invalid profile");return;}
        for(size_t i=0;i<hex.size();i+=2){unsigned v;auto r=std::from_chars(hex.data()+i,hex.data()+i+2,v,16);if(r.ec!=std::errc{}||r.ptr!=hex.data()+i+2){msg(c,"400 Bad Request","Invalid hex");return;}decoded+=static_cast<char>(v);}
        try{std::istringstream input(decoded);eyeprofile::parse(input);auto p=std::filesystem::path("Data/SKSE/Plugins/AEVRSSE.ini");auto tmp=p;tmp+=L".phonevr.tmp";if(std::filesystem::exists(p)){auto backup=p;backup+=L".phonevr.bak";std::filesystem::copy_file(p,backup,std::filesystem::copy_options::overwrite_existing);} {std::ofstream out(tmp,std::ios::binary);out<<decoded;out.close();if(!out)throw std::runtime_error("Profile write failed");}if(!MoveFileExW(tmp.c_str(),p.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))throw std::runtime_error("Profile replacement failed");msg(c,"200 OK","Profile saved; reload within one second");}catch(const std::exception& e){msg(c,"400 Bad Request",e.what());}return;
    }
    if(path=="/depth-config"&&post){unsigned side=0,hz=0;if(!number(query,"side=",side)||!number(query,"hz=",hz)||(side!=32&&side!=64&&side!=128)||(hz!=1&&hz!=2&&hz!=4&&hz!=10&&hz!=20)){msg(c,"400 Bad Request","Invalid depth settings");return;} {std::lock_guard l(s.lock);s.depthSide=side;s.depthHz=hz;++s.depthRevision;s.eyeDepth={};s.eyeProbe={};s.depthValid=0;s.depthMin=s.depthMax=0;}msg(c,"200 OK","Depth settings applied");return;}
    if(post){msg(c,"405 Method Not Allowed","GET required");return;}
    if(path=="/start"){std::lock_guard gate(videoGate);unsigned w=0,h=0;if(!number(query,"w=",w)||!number(query,"h=",h)||w<64||h<64||w>maxSide||h>maxSide){msg(c,"400 Bad Request","Dimensions 64-2048");return;} {std::lock_guard l(s.lock);if(s.actualWidth!=w||s.actualHeight!=h){msg(c,"409 Conflict",std::format("The game renders {}x{} but {}x{} is requested; apply the resolution and restart Skyrim",s.actualWidth,s.actualHeight,w,h));return;}s.width=w;s.height=h;s.rtcActive=false;unsigned quality=80,black=1;number(query,"quality=",quality);number(query,"black=",black);s.quality=std::clamp(quality,40u,95u);unsigned bitrate=4000,fps=30;number(query,"bitrate=",bitrate);number(query,"fps=",fps);s.bitrate=std::clamp(bitrate,500u,20000u);s.fps=std::clamp(fps,10u,60u);s.black=black!=0;++s.generation;s.frameHistory.clear();s.pair.clear();s.fresh[0]=s.fresh[1]=false;s.expires=Clock::now()+std::chrono::seconds(3);}phonevideo::stop();msg(c,"200 OK","Waiting for matching game render target");return;}
    if(path=="/stop"){std::lock_guard gate(videoGate);phonevideo::stop(); {std::lock_guard l(s.lock);s.expires={};s.rtcActive=false;s.sentAt={};s.poseTime={};s.fresh[0]=s.fresh[1]=false;++s.generation;s.frameHistory.clear();s.pair.clear();}msg(c,"200 OK","Stopped");return;}
    if(path=="/world"){bool active;{std::lock_guard l(s.lock);active=Clock::now()<s.expires;}if(!active){msg(c,"409 Conflict","Stream inactive");return;}unsigned lights=0;number(query,"lights=",lights);unsigned projectiles=0;number(query,"projectiles=",projectiles);unsigned detail=0;number(query,"detail=",detail);worldsignals::requestDetail(detail==1);worldsignals::request(lights==1,projectiles==1);auto body=worldsignals::snapshot();if(!body.empty()&&body.back()=='}'){body.pop_back();body+=",\"matrices\":"+worldsignals::projectionSnapshot()+"}";}reply(c,"200 OK","application/json",body.data(),body.size());return;}
    if(path=="/depth-planes"){auto body=worldsignals::projectionPlanes();reply(c,"200 OK","application/json",body.data(),body.size());return;}
    if(path=="/depth-packet"){std::vector<unsigned char> packet;bool valid;long long age=0;std::string camera;unsigned long long serial=0;{std::lock_guard l(s.lock);unsigned e=0;number(query,"eye=",e);auto& eye=s.eyeDepth[e==1?1:0];valid=s.depthRead&&eye.generation==s.generation&&Clock::now()<s.expires&&Clock::now()-eye.at<std::chrono::seconds(3)&&eye.valid>0;age=std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now()-eye.at).count();packet.resize(8+eye.grid.size());std::memcpy(packet.data(),eye.planes.data(),8);std::copy(eye.grid.begin(),eye.grid.end(),packet.begin()+8);camera=cameraJson(eye.camera);serial=eye.serial;}if(!valid){msg(c,"409 Conflict","Depth unavailable");return;}reply(c,"200 OK","application/octet-stream",reinterpret_cast<const char*>(packet.data()),packet.size(),std::format("X-Depth-Age-Ms: {}\r\nX-Depth-Serial: {}\r\nX-Depth-Camera: {}\r\n",age,serial,camera));return;}
    if(path=="/depth-map"){std::vector<unsigned char> grid;bool valid;{std::lock_guard l(s.lock);auto& eye=s.eyeDepth[([&]{unsigned e=0;number(query,"eye=",e);return e==1;})()?1:0];valid=s.depthRead&&eye.generation==s.generation&&Clock::now()<s.expires&&Clock::now()-eye.at<std::chrono::seconds(3)&&eye.valid>0;grid=eye.grid;}if(!valid){msg(c,"409 Conflict","Depth unavailable");return;}reply(c,"200 OK","application/octet-stream",reinterpret_cast<const char*>(grid.data()),grid.size());return;}
    if(path=="/frame-history"){std::string body="[";{std::lock_guard l(s.lock);auto now=Clock::now();if(s.rtcActive&&now<s.expires){unsigned count=0;for(auto it=s.frameHistory.rbegin();it!=s.frameHistory.rend()&&count<16;++it){const auto& f=*it;if(f.generation!=s.generation||now-f.at>std::chrono::milliseconds(500)||poseDelta(f.poses[0],f.poses[1])<0)continue;if(count++)body+=",";body+=frameJson(f);}}}body+="]";reply(c,"200 OK","application/json",body.data(),body.size());return;}
    if(path=="/frame-meta"){unsigned requested=0;bool exact=number(query,"rtp=",requested);std::string body;{std::lock_guard l(s.lock);if(!s.rtcActive||s.sentGeneration!=s.generation||Clock::now()>=s.expires||Clock::now()-s.sentAt>std::chrono::seconds(2)){msg(c,"409 Conflict","No recent encoded frame");return;}State::FrameRecord record{s.sentGeneration,s.sentRtp,s.sentSequence,s.sentProcessingMs,s.sentAt,s.sentPose,s.sentInfo};if(exact){auto it=std::find_if(s.frameHistory.rbegin(),s.frameHistory.rend(),[&](const auto& f){return f.rtp==requested&&f.generation==s.generation&&Clock::now()-f.at<=std::chrono::seconds(2);});if(it==s.frameHistory.rend()){msg(c,"404 Not Found","Frame metadata unavailable");return;}record=*it;}if(poseDelta(record.poses[0],record.poses[1])<0){msg(c,"409 Conflict","Invalid pose");return;}body=frameJson(record);}reply(c,"200 OK","application/json",body.data(),body.size());return;}
    if(path=="/render-inventory"){std::string body;{std::lock_guard l(s.lock);auto now=Clock::now();if(now>=s.inventoryUntil){s.inventory={};s.inventoryAt={};s.inventoryUntil=now+std::chrono::seconds(5);}auto eye=[&](unsigned i){return s.inventoryAt[i]!=Clock::time_point{}&&now-s.inventoryAt[i]<std::chrono::seconds(3)?s.inventory[i]:std::string("null");};body=std::format("{{\"phase\":\"pre-present\",\"left\":{},\"right\":{}}}",eye(0),eye(1));}reply(c,"200 OK","application/json",body.data(),body.size());return;}
    if(path=="/scene-report"){bool streaming;{std::lock_guard l(s.lock);streaming=Clock::now()<s.expires;}if(!streaming){msg(c,"409 Conflict","Stream inactive");return;}const auto body=scenereport::request();reply(c,"200 OK","application/json",body.data(),body.size());return;}
    if(path=="/runtime-health"){
        auto body=phonevr::runtimeHealth().json();
        body.pop_back();
        const auto process=GetCurrentProcess();
        PROCESS_MEMORY_COUNTERS_EX memory{};
        if(GetProcessMemoryInfo(process,reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&memory),sizeof(memory)))
            body+=std::format(",\"processWorkingSetBytes\":{},\"processPrivateBytes\":{}",memory.WorkingSetSize,memory.PrivateUsage);
        FILETIME created{},exited{},kernel{},user{};
        if(GetProcessTimes(process,&created,&exited,&kernel,&user)){
            auto ticks=[](FILETIME t){return (std::uint64_t{t.dwHighDateTime}<<32)|t.dwLowDateTime;};
            body+=std::format(",\"processCpuTimeMs\":{}",(ticks(kernel)+ticks(user))/10000);
        }
        body+='}';
        reply(c,"200 OK","application/json",body.data(),body.size());return;
    }
    if(path=="/encoder-capabilities"){std::string encoder;{std::lock_guard gate(videoGate);encoder=phonevideo::activeEncoder();}auto body=phonevideo::encoderCapabilities(encoder);reply(c,"200 OK","application/json",body.data(),body.size());return;}
    if(path=="/status"){std::string body;{std::lock_guard l(s.lock);body=std::format("{{\"actualWidth\":{},\"actualHeight\":{},\"depthWidth\":{},\"depthHeight\":{},\"depthFormat\":{},\"depthSamples\":{},\"depthValid\":{},\"depthMin\":{},\"depthMax\":{},\"requestedWidth\":{},\"requestedHeight\":{},\"sequence\":{},\"pairAgeMs\":{},\"generation\":{},\"poseDeltaDeg\":{},\"pairSkewMs\":{},\"rejectedPairs\":{},\"independent\":{},\"active\":{}}}",s.actualWidth,s.actualHeight,s.depthWidth,s.depthHeight,s.depthFormat,s.depthSamples,s.depthValid,s.depthMin,s.depthMax,s.width,s.height,s.sequence,(s.pair.empty()||Clock::now()>=s.expires)?-1LL:static_cast<long long>(std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now()-s.pairAt).count()),s.generation,(s.pair.empty()||Clock::now()>=s.expires)?-1.0:poseDelta(s.pairPose[0],s.pairPose[1]),(s.pair.empty()||Clock::now()>=s.expires)?-1.0:s.pairSkewMs,s.rejectedPairs,independentTiming()?"true":"false",Clock::now()<s.expires?"true":"false");}reply(c,"200 OK","application/json",body.data(),body.size());return;}
    if(path=="/rtc-offer") {std::lock_guard gate(videoGate);unsigned w,h,bitrate,fps;{std::lock_guard l(s.lock);w=s.width;h=s.height;bitrate=s.bitrate;fps=s.fps;}try{auto offer=phonevideo::offer(w*2,h,bitrate,fps);{std::lock_guard l(s.lock);s.expires=Clock::now()+std::chrono::seconds(10);s.rtcActive=true;s.sentAt={};s.frameHistory.clear();}reply(c,"200 OK","text/plain",offer.data(),offer.size());}catch(const std::exception& e){invalidateRtcSession();msg(c,"503 Service Unavailable",e.what());}return;}
    if(path=="/rtc-answer") {std::lock_guard gate(videoGate);auto pos=query.find("sdp=");if(pos==query.npos){msg(c,"400 Bad Request","Missing SDP");return;}auto hex=query.substr(pos+4);hex=hex.substr(0,hex.find('&'));std::string decoded;if(hex.size()%2){msg(c,"400 Bad Request","Invalid SDP");return;}for(size_t i=0;i<hex.size();i+=2){unsigned v;auto r=std::from_chars(hex.data()+i,hex.data()+i+2,v,16);if(r.ec!=std::errc{}||r.ptr!=hex.data()+i+2){msg(c,"400 Bad Request","Invalid SDP");return;}decoded+=static_cast<char>(v);}try{if(phonevideo::answer(decoded)){std::lock_guard l(s.lock);s.expires=Clock::now()+std::chrono::seconds(10);msg(c,"200 OK","Connected");}else msg(c,"409 Conflict","No offer");}catch(...){msg(c,"400 Bad Request","Invalid answer");}return;}
    if(path=="/rtc-keepalive"){std::lock_guard l(s.lock);if(!s.rtcActive||Clock::now()>=s.expires){msg(c,"409 Conflict","RTC session inactive");return;}s.expires=Clock::now()+std::chrono::seconds(10);msg(c,"200 OK","OK");return;}
    if(path=="/frame"||path=="/preview"){
        // Only the HTTP worker accesses this cache. Encode each published pair at most once.
        static unsigned cachedGeneration=0;static unsigned long long cachedSequence=0;static std::vector<unsigned char> encoded;
        std::vector<unsigned char> b;bool planar=false;unsigned w=0,h=0,quality=80,generation=0;unsigned long long sequence=0;
        {std::lock_guard l(s.lock);if(s.width&&Clock::now()<s.expires){if(path=="/frame")s.expires=Clock::now()+std::chrono::seconds(3);if(!s.pair.empty()){w=s.width;h=s.height;quality=s.quality;generation=s.generation;sequence=s.sequence;if(encoded.empty()||generation!=cachedGeneration||sequence!=cachedSequence){b=s.pair;planar=s.pairPlanar;}}}}
        if(!w&&phonevideo::sharedFramesWanted()){msg(c,"409 Conflict","Preview is unavailable while zero-copy encoding is active");return;}
        if(!w){msg(c,"409 Conflict","No matching stereo frame; check game resolution or restart stream");return;}
        if(planar&&!b.empty()){std::vector<unsigned char> bgra;if(!phonevideo::i420ToBgra(b,w*2,h,bgra))bgra.clear();b=std::move(bgra);}
        if(!b.empty()){encoded=jpeg(b,w*2,h,quality);cachedGeneration=generation;cachedSequence=sequence;}
        if(encoded.empty())msg(c,"503 Service Unavailable","JPEG encoder failed");else reply(c,"200 OK","image/jpeg",reinterpret_cast<const char*>(encoded.data()),encoded.size(),std::format("X-PhoneVR-Pair: {}:{}\r\n",cachedGeneration,cachedSequence));return;
    }
    msg(c,"404 Not Found","Not found");
}
// Called with videoGate held; invalidate the lease as well as the peer.
void invalidateRtcSession(){
    phonevideo::stop();
    auto& s=state();std::lock_guard l(s.lock);
    s.rtcActive=false;s.expires={};s.sentAt={};s.frameHistory.clear();
    s.pair.clear();s.pairAt={};s.fresh[0]=s.fresh[1]=false;s.poseTime={};++s.generation;
}
void encodeLoop(){unsigned long long sent=0;unsigned lastGeneration=0;bool wasExpired=false;while(state().running){try{std::lock_guard gate(videoGate);auto& s=state();std::vector<unsigned char> b;unsigned w=0,h=0,generation=0;unsigned long long sequence=0;std::array<std::array<float,4>,2> poses{};State::PairInfo info{};bool planar=false;std::shared_ptr<SharedPair> shared;bool expired;{std::lock_guard l(s.lock);expired=Clock::now()>=s.expires;if(!expired&&s.rtcActive&&(s.sequence!=sent||s.generation!=lastGeneration)&&(!s.pair.empty()||sharedCurrent(s))){if(sharedCurrent(s))shared=s.sharedPair;sent=sequence=s.sequence;lastGeneration=generation=s.generation;b=s.pair;w=s.width;h=s.height;poses=s.pairPose;info=s.pairInfo;planar=s.pairPlanar;}}if(expired){if(!wasExpired){phonevideo::stop();std::lock_guard l(s.lock);s.rtcActive=false;s.sentAt={};s.frameHistory.clear();}wasExpired=true;lastGeneration=0;sent=0;}else {wasExpired=false;}if(!expired&&(!b.empty()||shared)){auto result=shared?phonevideo::frameShared(shared->frame,w*2,h):planar?phonevideo::frameI420(b,w*2,h):phonevideo::frame(b,w*2,h);{std::lock_guard l(s.lock);++(result.sent?s.encodedPairs:s.unsentPairs);}if(!result.sent)health(HealthEvent::encoderNotSent);if(result.sent){std::string metadata;{std::lock_guard l(s.lock);if(s.generation==generation&&s.rtcActive){s.sentGeneration=generation;s.sentSequence=sequence;s.sentRtp=result.rtpTimestamp;s.sentProcessingMs=result.processingMs;s.sentPose=poses;s.sentInfo=info;s.sentAt=Clock::now();s.frameHistory.push_back({generation,result.rtpTimestamp,sequence,result.processingMs,s.sentAt,poses,info});while(s.frameHistory.size()>128)s.frameHistory.pop_front();if(poseDelta(poses[0],poses[1])>=0){metadata=frameJson(s.frameHistory.back());}}}if(!metadata.empty())phonevideo::sendMetadata(metadata);}}}catch(...){health(HealthEvent::encoderException);std::lock_guard gate(videoGate);invalidateRtcSession();lastGeneration=0;sent=0;}std::this_thread::sleep_for(std::chrono::milliseconds(5));}}
void run() noexcept {
    auto& s=state();
    phonevr::ScopeExit reset([&]() noexcept {s.running=false;});
    try {
        WSADATA data{};
        if(WSAStartup(MAKEWORD(2,2),&data)){health(HealthEvent::listenerFailed);return;}
        phonevr::ScopeExit winsock([]() noexcept {WSACleanup();});
        SOCKET sock=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
        if(sock==INVALID_SOCKET){health(HealthEvent::listenerFailed);return;}
        phonevr::ScopeExit listener([&]() noexcept {closesocket(sock);});
        sockaddr_in a{};a.sin_family=AF_INET;a.sin_port=htons(8766);a.sin_addr.s_addr=htonl(INADDR_ANY);
        if(bind(sock,reinterpret_cast<sockaddr*>(&a),static_cast<int>(sizeof(a)))!=0||listen(sock,4)!=0){health(HealthEvent::listenerFailed);logger::warn("Native PhoneVR could not bind port 8766");return;}
        logger::info("Native PhoneVR listening on port 8766; credentials are stored in the plugin token files");
        std::thread encoder(encodeLoop);
        phonevr::ScopeExit join([&]() noexcept {s.running=false;encoder.join();try{phonevideo::stop();}catch(...){}});
        std::thread sockets(socketLoop);
        phonevr::ScopeExit joinSockets([&]() noexcept {s.running=false;sockets.join();});
        while(s.running){
            fd_set f;FD_ZERO(&f);FD_SET(sock,&f);timeval tv{0,10000};
            int ready=select(0,&f,nullptr,nullptr,&tv);
            if(ready==SOCKET_ERROR){health(HealthEvent::listenerFailed);break;}
            if(ready>0){SOCKET c=accept(sock,nullptr,nullptr);if(c!=INVALID_SOCKET){socketTaken=false;phonevr::ScopeExit client([&]() noexcept {if(!socketTaken)closesocket(c);});try{serve(c);}catch(...){health(HealthEvent::clientException);}}}
        }
    }catch(...){s.running=false;}
}
}
std::array<float,4> headPose() noexcept {auto& s=state();std::lock_guard l(s.lock);if(Clock::now()>=s.expires||Clock::now()-s.poseTime>std::chrono::milliseconds(350))return {1,0,0,0};return s.pose;}
std::array<float,3> headPosition() noexcept {auto& s=state();std::lock_guard l(s.lock);if(Clock::now()>=s.expires||Clock::now()-s.poseTime>std::chrono::milliseconds(350))return {};return s.position;}
void start(){auto& s=state();std::lock_guard lifecycle(s.lifecycle);if(s.running||!std::filesystem::exists("Data/SKSE/Plugins/PhoneVR.enable"))return;if(s.worker.joinable())s.worker.join();s.token.clear();s.headsetToken.clear();try{auto p=prefsPath();s.independent=GetPrivateProfileIntW(L"Display",L"bPhoneVRIndependent",0,p.c_str())==1;}catch(...){s.independent=false;}unsigned char random[16]{};if(BCryptGenRandom(nullptr,random,static_cast<ULONG>(sizeof(random)),BCRYPT_USE_SYSTEM_PREFERRED_RNG)!=0)return;for(auto v:random)s.token+=std::format("{:02x}",v);try{auto p=std::filesystem::path("Data/SKSE/Plugins/PhoneVR-token.txt");std::ifstream in(p);std::string saved;std::getline(in,saved);if(saved.size()==32&&saved.find_first_not_of("0123456789abcdef")==std::string::npos)s.token=saved;else{std::ofstream out(p,std::ios::trunc);out<<s.token;}}catch(...){}if(BCryptGenRandom(nullptr,random,static_cast<ULONG>(sizeof(random)),BCRYPT_USE_SYSTEM_PREFERRED_RNG)!=0)return;for(auto v:random)s.headsetToken+=std::format("{:02x}",v);try{auto p=std::filesystem::path("Data/SKSE/Plugins/PhoneVR-headset-token.txt");std::ifstream in(p);std::string saved;std::getline(in,saved);if(saved.size()==32&&saved!=s.token&&saved.find_first_not_of("0123456789abcdef")==std::string::npos)s.headsetToken=saved;else{std::ofstream out(p,std::ios::trunc);out<<s.headsetToken;out.close();if(!out)return;}}catch(...){return;}if(s.token==s.headsetToken){logger::warn("PhoneVR credential collision; startup refused");return;}std::lock_guard renderLock(s.lock);s.sparsePresent=std::filesystem::exists("Data/SKSE/Plugins/PhoneVR-sparse-present.enable");s.depthRead=std::filesystem::exists("Data/SKSE/Plugins/PhoneVR-depth.enable");s.gpuNv12=std::filesystem::exists("Data/SKSE/Plugins/PhoneVR-gpu-nv12.enable");s.gpuNv12Failed=false;phonevideo::configureAcceleration(std::filesystem::exists("Data/SKSE/Plugins/PhoneVR-videotoolbox.enable"),std::filesystem::exists("Data/SKSE/Plugins/PhoneVR-zero-copy.enable"));phonevideo::configure(std::filesystem::exists("Data/SKSE/Plugins/PhoneVR-hardware-encoder.enable"),std::filesystem::exists("Data/SKSE/Plugins/PhoneVR-adaptive-bitrate.enable"));s.running=true;try{s.worker=std::thread(run);}catch(...){s.running=false;logger::warn("PhoneVR worker creation failed");}}
bool independentTiming() noexcept {auto& s=state();return s.running.load()&&s.independent.load();}
bool running() noexcept {return state().running.load();}
void saveOnQuit() noexcept {keepPrefsOnQuit();}
void stop(){auto& s=state();std::lock_guard lifecycle(s.lifecycle);s.running=false;if(s.worker.joinable())s.worker.join();std::lock_guard l(s.lock);s.expires={};s.rtcActive=false;++s.generation;s.frameHistory.clear();s.sentAt={};s.poseTime={};s.fresh[0]=s.fresh[1]=false;s.sharedPair.reset();std::vector<unsigned char>().swap(s.pair);for(auto& eye:s.eyes)std::vector<unsigned char>().swap(eye);readback()=Readback{};depthReadback()=DepthReadback{};s.eyeDepth={};}
namespace {
// Publish pairs the GPU has finished. Render thread, State::lock held.
HRESULT publishShared(State& s,Readback& r,ID3D11DeviceContext* ctx){
    while(!r.waiting.empty()){
        const auto hr=phonevideo::pollGpuNv12(ctx,r.waiting.front()->done.Get());
        if(hr==S_FALSE)return S_OK;
        if(FAILED(hr))return hr;
        auto pair=std::move(r.waiting.front());r.waiting.pop_front();
        if(pair->generation!=s.generation)continue;
        s.pairSkewMs=std::abs(std::chrono::duration<double,std::milli>(pair->at[0]-pair->at[1]).count());
        s.pairInfo={pair->serials,pair->cameras,clockMs(std::min(pair->at[0],pair->at[1]))};s.pairPose=pair->poses;
        s.pair.clear();s.sharedPair=std::move(pair);s.sharedSequence=++s.sequence;s.pairAt=Clock::now();
    }
    return S_OK;
}
// Convert this eye into the texture being filled. S_FALSE means every texture is still in use.
HRESULT shareEye(State& s,Readback& r,ID3D11Device* dev,ID3D11DeviceContext* ctx,ID3D11Texture2D* src,bool right,const std::array<float,4>& pose){
    auto hr=publishShared(s,r,ctx);if(FAILED(hr))return hr;
    if(r.filling&&r.filling->generation!=s.generation)r.filling.reset();
    if(!r.filling){
        // Only the ring still refers to a texture that is neither waiting, published nor being encoded.
        for(auto& entry:r.ring){
            if(!entry){auto made=std::make_shared<SharedPair>();hr=phonevideo::createSharedStereo(dev,s.width,s.height,*made);if(FAILED(hr))return hr;entry=std::move(made);}
            if(entry.use_count()==1){r.filling=entry;break;}
        }
        if(!r.filling)return S_FALSE;
        r.filling->generation=s.generation;r.filling->has[0]=r.filling->has[1]=false;
    }
    hr=phonevideo::convertGpuNv12(ctx,src,r.eyeNv12,&r.processor);if(FAILED(hr))return hr;
    ctx->CopySubresourceRegion(r.filling->texture.Get(),0,right?s.width:0,0,0,r.eyeNv12.Get(),0,nullptr);
    const unsigned e=right?1:0;auto& pair=*r.filling;
    pair.has[e]=true;pair.at[e]=Clock::now();pair.poses[e]=pose;pair.serials[e]=++r.serial;pair.cameras[e]=worldsignals::captureCamera(right);
    if(!pair.has[0]||!pair.has[1])return S_OK;
    if(const int old=stereotiming::discard(pair.at[0],pair.at[1],Clock::now());old>=0){pair.has[old]=false;++s.rejectedPairs;return S_OK;}
    ctx->End(pair.done.Get());ctx->Flush();r.waiting.push_back(std::move(r.filling));r.filling.reset();return S_OK;
}
}
bool capture(void* ptr,bool right,const std::array<float,4>& pose) noexcept {try{
    auto& s=state();if(!s.running||!ptr)return false;std::unique_lock l(s.lock,std::try_to_lock);if(!l){health(HealthEvent::captureBusy);return false;}if(!s.running)return false;
    auto* swap=reinterpret_cast<IDXGISwapChain*>(ptr);DXGI_SWAP_CHAIN_DESC sd{};const bool descOK=SUCCEEDED(swap->GetDesc(&sd));if(descOK)s.window=sd.OutputWindow;ComPtr<ID3D11Texture2D> src;if(FAILED(swap->GetBuffer(0,IID_PPV_ARGS(&src)))){health(HealthEvent::surfaceUnavailable);return false;}D3D11_TEXTURE2D_DESC d{};src->GetDesc(&d);if(s.actualWidth!=d.Width||s.actualHeight!=d.Height||s.actualFormat!=static_cast<unsigned>(d.Format)||s.actualSamples!=d.SampleDesc.Count){
        // Invalidate all published data before accepting a new render surface.
        ++s.generation;s.pair.clear();s.pairAt={};s.fresh[0]=s.fresh[1]=false;
        s.sentAt={};s.frameHistory.clear();s.eyeDepth={};s.eyeProbe={};
        s.depthValid=s.depthWidth=s.depthHeight=s.depthFormat=s.depthSamples=0;s.depthMin=s.depthMax=0;
        s.inventory={};s.inventoryAt={};readback()=Readback{};depthReadback()=DepthReadback{};
    }s.actualWidth=d.Width;s.actualHeight=d.Height;s.actualFormat=static_cast<unsigned>(d.Format);s.actualSamples=d.SampleDesc.Count;if(Clock::now()>=s.expires){s.fresh[0]=s.fresh[1]=false;s.sharedPair.reset();if(readback().device)readback()=Readback{};if(depthReadback().device)depthReadback()=DepthReadback{};return false;}if(d.Width!=s.width||d.Height!=s.height||d.SampleDesc.Count!=1){health(HealthEvent::incompatibleSurface);return false;}
    bool rgba=d.Format==DXGI_FORMAT_R8G8B8A8_UNORM||d.Format==DXGI_FORMAT_R8G8B8A8_UNORM_SRGB; if(!rgba&&d.Format!=DXGI_FORMAT_B8G8R8A8_UNORM&&d.Format!=DXGI_FORMAT_B8G8R8A8_UNORM_SRGB){health(HealthEvent::incompatibleSurface);return false;}
    ComPtr<ID3D11Device> dev;src->GetDevice(&dev);ComPtr<ID3D11DeviceContext> ctx;dev->GetImmediateContext(&ctx);auto& r=readback();
    // Invalidate the previous device before issuing either depth or color copies.
    if(r.device&&r.device.Get()!=dev.Get()){
        r=Readback{};s.fresh[0]=s.fresh[1]=false;s.gpuNv12Failed=false;
        ++s.generation;s.pair.clear();s.pairAt={};s.frameHistory.clear();s.sentAt={};
        s.eyeDepth={};s.eyeProbe={};s.inventory={};s.inventoryAt={};
        s.depthValid=s.depthWidth=s.depthHeight=s.depthFormat=s.depthSamples=0;s.depthMin=s.depthMax=0;
    }
    if(Clock::now()<s.inventoryUntil&&Clock::now()-s.inventoryAt[right?1:0]>=std::chrono::seconds(1)){try{s.inventory[right?1:0]=renderinventory::inspect(ctx.Get());s.inventoryAt[right?1:0]=Clock::now();}catch(...){}}auto& dr=depthReadback();if(dr.device.Get()!=dev.Get()){dr=DepthReadback{};dr.device=dev;}
    if(dr.pending){D3D11_MAPPED_SUBRESOURCE dm{};auto hr=ctx->Map(dr.texture.Get(),0,D3D11_MAP_READ,D3D11_MAP_FLAG_DO_NOT_WAIT,&dm);
        if(hr==DXGI_ERROR_WAS_STILL_DRAWING)health(HealthEvent::depthMapBusy);
        if(hr!=DXGI_ERROR_WAS_STILL_DRAWING){dr.pending=false;if(SUCCEEDED(hr)){phonevr::ScopeExit unmap([&]() noexcept {ctx->Unmap(dr.texture.Get(),0);});unsigned count=0;float lo=1,hi=0;std::array<unsigned char,32768> grid{};grid.fill(255);D3D11_TEXTURE2D_DESC dd{};dr.texture->GetDesc(&dd);auto b=depthsample::bytes(dr.format);
            if(!dm.pData||!b||dm.RowPitch<size_t(dd.Width)*b){health(HealthEvent::invalidMapping);return false;}
            for(unsigned y=0;y<dr.side;y++)for(unsigned x=0;x<dr.side;x++){auto v=depthsample::decode(dr.format,static_cast<const unsigned char*>(dm.pData)+size_t((2*y+1)*dd.Height/(2*dr.side))*dm.RowPitch+size_t((2*x+1)*dd.Width/(2*dr.side))*b);if(depthsample::valid(v)){++count;lo=std::min(lo,v);hi=std::max(hi,v);auto q=static_cast<unsigned>(v*65534+.5f);grid[2*(y*dr.side+x)]=static_cast<unsigned char>(q&255);grid[2*(y*dr.side+x)+1]=static_cast<unsigned char>(q>>8);}}
            unmap.run();if(depthsample::current(dr.generation,s.generation,dr.revision,s.depthRevision,dr.side,s.depthSide)&&Clock::now()-dr.captured<std::chrono::seconds(3)){auto& eye=s.eyeDepth[dr.right?1:0];eye.grid.assign(grid.begin(),grid.begin()+size_t(dr.side)*dr.side*2);eye.side=dr.side;eye.at=dr.captured;eye.generation=dr.generation;eye.valid=count;eye.planes=dr.planes;eye.serial=dr.serial;eye.camera=dr.camera;s.depthValid=count;s.depthMin=count?lo:0;s.depthMax=count?hi:0;}}else{health(HealthEvent::depthMapFailed);dr.texture.Reset();}}}
    bool depthSubmitted=false;
    if(Clock::now()-s.eyeProbe[right?1:0]>=std::chrono::milliseconds(1000/s.depthHz)&&!dr.pending){
        s.eyeProbe[right?1:0]=Clock::now();s.depthWidth=s.depthHeight=s.depthFormat=s.depthSamples=0;
        // Prefer the engine's main scene depth (index 0, kMAIN); presentation rarely leaves one bound.
        ComPtr<ID3D11Texture2D> texture;ComPtr<ID3D11ShaderResourceView> depthView;
        if(auto* renderer=RE::BSGraphics::Renderer::GetSingleton()){const auto& scene=renderer->GetDepthStencilData().depthStencils[0];texture=reinterpret_cast<ID3D11Texture2D*>(scene.texture);depthView=reinterpret_cast<ID3D11ShaderResourceView*>(scene.depthSRV);}
        if(!texture){ComPtr<ID3D11DepthStencilView> view;ctx->OMGetRenderTargets(0,nullptr,view.GetAddressOf());ComPtr<ID3D11Resource> resource;if(view)view->GetResource(resource.GetAddressOf());if(resource)resource.As(&texture);}
        {
            if(texture){D3D11_TEXTURE2D_DESC dd{};texture->GetDesc(&dd);s.depthWidth=dd.Width;s.depthHeight=dd.Height;s.depthFormat=static_cast<unsigned>(dd.Format);s.depthSamples=dd.SampleDesc.Count;
            if(s.depthRead&&depthView&&dd.Width==d.Width&&dd.Height==d.Height&&dd.SampleDesc.Count==1){
                if(dr.format!=39)dr.texture.Reset(); // never hand a full-size staging copy to the reducer
                if(SUCCEEDED(dr.reducer.submit(ctx.Get(),depthView.Get(),dd.Width,dd.Height,s.depthSide,dr.texture))){dr.width=dr.height=s.depthSide;dr.pending=depthSubmitted=true;dr.format=39;}
            }
            s.gpuDepth=depthSubmitted;
            if(s.depthRead&&!dr.pending&&dd.Width==d.Width&&dd.Height==d.Height&&dd.SampleDesc.Count==1&&dd.ArraySize==1&&dd.MipLevels==1&&depthsample::bytes(s.depthFormat)){
                dd.Usage=D3D11_USAGE_STAGING;dd.BindFlags=0;dd.CPUAccessFlags=D3D11_CPU_ACCESS_READ;dd.MiscFlags=0;
                if(dr.texture&&(dr.width!=dd.Width||dr.height!=dd.Height||dr.format!=s.depthFormat))dr.texture.Reset();
                if(dr.texture||SUCCEEDED(dev->CreateTexture2D(&dd,nullptr,dr.texture.ReleaseAndGetAddressOf()))){dr.width=dd.Width;dr.height=dd.Height;ctx->CopyResource(dr.texture.Get(),texture.Get());dr.pending=depthSubmitted=true;dr.format=s.depthFormat;}}
            if(depthSubmitted){dr.generation=s.generation;dr.right=right;dr.side=s.depthSide;dr.revision=s.depthRevision;dr.captured=Clock::now();dr.serial=0;dr.planes=worldsignals::capturePlanes(right);dr.camera=worldsignals::captureCamera(right);}
}}
    }
    if(r.device.Get()!=dev.Get()||r.w!=d.Width||r.h!=d.Height||r.format!=d.Format){r=Readback{};s.fresh[0]=s.fresh[1]=false;r.device=dev;r.w=d.Width;r.h=d.Height;r.format=d.Format;}
    d.Usage=D3D11_USAGE_STAGING;d.BindFlags=0;d.CPUAccessFlags=D3D11_CPU_ACCESS_READ;d.MiscFlags=0;
    for(auto& slot:r.slots){
        if(!slot.pending)continue;
        D3D11_MAPPED_SUBRESOURCE m{};
        auto hr=ctx->Map(slot.texture.Get(),0,D3D11_MAP_READ,D3D11_MAP_FLAG_DO_NOT_WAIT,&m);
        if(hr==DXGI_ERROR_WAS_STILL_DRAWING){health(HealthEvent::colorMapBusy);continue;}
        slot.pending=false;if(FAILED(hr)){health(HealthEvent::colorMapFailed);slot.texture.Reset();continue;}
        phonevr::ScopeExit unmap([&]() noexcept {ctx->Unmap(slot.texture.Get(),0);});
        if(!m.pData || m.RowPitch < size_t(s.width)*(slot.planar?1:4)){health(HealthEvent::invalidMapping);continue;}
        if(slot.generation==s.generation && slot.serial>r.latest[slot.right?1:0]){
            r.latest[slot.right?1:0]=slot.serial;
            auto& out=s.eyes[slot.right?1:0];
            // NV12 staging maps luma rows followed by interleaved chroma rows at the same pitch.
            const size_t rowBytes=static_cast<size_t>(s.width)*(slot.planar?1:4),rows=slot.planar?s.height*3/2:s.height;
            out.resize(rowBytes*rows);
            for(size_t y=0;y<rows;++y){auto* dst=out.data()+y*rowBytes;memcpy(dst,static_cast<const unsigned char*>(m.pData)+y*m.RowPitch,rowBytes);if(slot.rgba&&!slot.planar)for(unsigned x=0;x<s.width;++x)std::swap(dst[x*4],dst[x*4+2]);}
            s.eyePlanar[slot.right?1:0]=slot.planar;s.eyeSerial[slot.right?1:0]=slot.serial;s.eyeCamera[slot.right?1:0]=slot.camera;
            s.eyeAt[slot.right?1:0]=slot.captured; s.eyePose[slot.right?1:0]=slot.pose; s.fresh[slot.right?1:0]=true;
        }
        unmap.run();
    }
    if(s.fresh[0]&&s.fresh[1]){int discard=stereotiming::discard(s.eyeAt[0],s.eyeAt[1],Clock::now());if(discard>=0){s.fresh[discard]=false;++s.rejectedPairs;}}
    // Formats differ only while a stream switches transport; drop the older eye.
    if(s.fresh[0]&&s.fresh[1]&&s.eyePlanar[0]!=s.eyePlanar[1]){s.fresh[s.eyeAt[0]<s.eyeAt[1]?0:1]=false;++s.rejectedPairs;}
    if(s.fresh[0]&&s.fresh[1]){s.pairSkewMs=std::abs(std::chrono::duration<double,std::milli>(s.eyeAt[0]-s.eyeAt[1]).count());s.pairPlanar=s.eyePlanar[0];s.pairInfo={s.eyeSerial,s.eyeCamera,clockMs(std::min(s.eyeAt[0],s.eyeAt[1]))};
        if(s.pairPlanar)phonevideo::stereoI420(s.eyes[0],s.eyes[1],s.width,s.height,s.pair);else{s.pair.resize(static_cast<size_t>(s.width)*s.height*8);for(unsigned y=0;y<s.height;++y)for(unsigned e=0;e<2;++e)memcpy(s.pair.data()+(static_cast<size_t>(y)*2*s.width+e*s.width)*4,s.eyes[e].data()+static_cast<size_t>(y)*s.width*4,static_cast<size_t>(s.width)*4);}
        s.fresh[0]=s.fresh[1]=false;++s.sequence;s.pairAt=Clock::now();s.pairPose=s.eyePose;}
    bool copied=false,sharing=s.rtcActive&&phonevideo::sharedFramesWanted();
    if(sharing){
        const auto hr=shareEye(s,r,dev.Get(),ctx.Get(),src.Get(),right,pose);
        if(FAILED(hr)){sharing=false;phonevideo::rejectSharedFrames();r.waiting.clear();r.filling.reset();for(auto& entry:r.ring)entry.reset();logger::info("PhoneVR zero-copy encoding unavailable ({:08x}); using readback",static_cast<unsigned>(hr));}
        else if(hr==S_OK){copied=true;if(depthSubmitted)dr.serial=r.serial;}
    }
    if(!sharing)s.sharedPair.reset();
    if(!sharing)for(auto& slot:r.slots){if(slot.pending)continue;
        // JPEG clients need BGRA; the H.264 path can read back 1.5 instead of 4 bytes per pixel.
        bool planar=s.gpuNv12&&!s.gpuNv12Failed&&s.rtcActive;
        if(planar&&FAILED(phonevideo::convertGpuNv12(ctx.Get(),src.Get(),slot.nv12,&r.processor))){planar=false;s.gpuNv12Failed=true;logger::info("PhoneVR GPU NV12 conversion unavailable; using BGRA readback");}
        if(slot.planar!=planar)slot.texture.Reset();
        auto staging=d;if(planar)staging.Format=DXGI_FORMAT_NV12;staging.MipLevels=staging.ArraySize=1;
        if(!slot.texture&&FAILED(dev->CreateTexture2D(&staging,nullptr,&slot.texture))){health(HealthEvent::stagingFailed);if(planar)s.gpuNv12Failed=true;continue;}
        ctx->CopyResource(slot.texture.Get(),planar?static_cast<ID3D11Resource*>(slot.nv12.Get()):src.Get());slot.planar=planar;slot.camera=worldsignals::captureCamera(right);slot.pending=true;slot.right=right;slot.rgba=rgba;slot.generation=s.generation;slot.serial=++r.serial;if(depthSubmitted)dr.serial=slot.serial;slot.pose=pose;slot.captured=Clock::now();copied=true;break;}
    if(!copied)health(HealthEvent::ringFull);
    const bool shared=sharedCurrent(s)&&s.black&&Clock::now()-s.pairAt<=std::chrono::milliseconds(500);
    if(!shared&&(s.pair.empty()||!s.black||Clock::now()-s.pairAt>std::chrono::milliseconds(500)))return false;
    // Clear only the presentation buffer after extracting the eye. Do not change engine resources.
    // Do not retain swap-chain buffers across Present/ResizeBuffers.
    ComPtr<ID3D11RenderTargetView> rtv;if(SUCCEEDED(dev->CreateRenderTargetView(src.Get(),nullptr,&rtv))){const float black[4]={0,0,0,1};ctx->ClearRenderTargetView(rtv.Get(),black);}
    const auto now=Clock::now();
    const bool legacy=descOK&&(sd.SwapEffect==DXGI_SWAP_EFFECT_DISCARD||sd.SwapEffect==DXGI_SWAP_EFFECT_SEQUENTIAL);
    if(presentationpolicy::suppress(s.sparsePresent,s.independent.load(),now<s.expires,s.black,(shared||!s.pair.empty())&&now-s.pairAt<std::chrono::milliseconds(250),copied,legacy,descOK&&sd.Windowed,now-s.lastPresent>=std::chrono::milliseconds(250))){ctx->Flush();return true;}
    s.lastPresent=now;
    return false;
}catch(...){health(HealthEvent::captureException);return false;} }
}
