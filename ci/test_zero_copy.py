"""Runs the shared-texture ring from NativePhone.cpp against stand-in Direct3D types."""
from pathlib import Path
import subprocess
import tempfile
root = Path(__file__).resolve().parents[1]
s = (root / 'src/NativePhone.cpp').read_text(encoding='utf-8')
cut = lambda a, b: s[s.index(a):s.index(b, s.index(a))]
code = r'''
#include "STEREO"
#include <array>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <deque>
#include <memory>
#include <string>
#include <thread>
#include <vector>
using HRESULT=int;constexpr HRESULT S_OK=0,S_FALSE=1,E_FAIL=-1;
#define FAILED(x) ((x)<0)
struct ID3D11Resource{};
struct ID3D11Texture2D:ID3D11Resource{int left=0,right=0;};
struct ID3D11Query{bool ended=false;};
struct ID3D11Device{};
template<class T>struct ComPtr{std::shared_ptr<T> p;T* Get()const{return p.get();}T* operator->()const{return p.get();}};
struct ID3D11DeviceContext{
 int flushes=0;
 void CopySubresourceRegion(ID3D11Texture2D* to,unsigned,unsigned x,unsigned,unsigned,ID3D11Texture2D* from,unsigned,const void*){assert(x==0||x==64);(x?to->right:to->left)=from->left;}
 void End(ID3D11Query* q){q->ended=true;}
 void Flush(){++flushes;}
};
namespace phonevideo{
struct SharedStereo{ComPtr<ID3D11Texture2D> texture;ComPtr<ID3D11Query> done;};struct Nv12Processor{};
int created=0,polls=0;HRESULT createResult=S_OK,pollResult=S_OK;
HRESULT createSharedStereo(ID3D11Device*,unsigned w,unsigned h,SharedStereo& o){assert(w==64&&h==32);if(FAILED(createResult))return createResult;++created;o.texture.p=std::make_shared<ID3D11Texture2D>();o.done.p=std::make_shared<ID3D11Query>();return S_OK;}
HRESULT pollGpuNv12(ID3D11DeviceContext*,ID3D11Query* q){assert(q->ended);++polls;return pollResult;}
HRESULT convertGpuNv12(ID3D11DeviceContext*,ID3D11Texture2D* src,ComPtr<ID3D11Texture2D>& out,Nv12Processor*){if(!out.p)out.p=std::make_shared<ID3D11Texture2D>();out->left=src->left;return S_OK;}
}
namespace cameramath{struct Camera{bool right=false;};}
namespace worldsignals{cameramath::Camera captureCamera(bool r){return {r};}}
using Clock=std::chrono::steady_clock;
double clockMs(Clock::time_point t){return std::chrono::duration<double,std::milli>(t.time_since_epoch()).count();}
struct SharedPair;
struct State{
 using Cameras=std::array<cameramath::Camera,2>;using Serials=std::array<unsigned long long,2>;struct PairInfo{Serials serials{};Cameras cameras{};double captureMs=0;};
 unsigned width=64,height=32,generation=1;unsigned long long sequence=0,rejectedPairs=0,sharedSequence=0;double pairSkewMs=0;PairInfo pairInfo;std::array<std::array<float,4>,2> pairPose{};std::vector<unsigned char> pair;Clock::time_point pairAt{};std::shared_ptr<SharedPair> sharedPair;
};
PAIR
struct Readback{unsigned long long serial=0;phonevideo::Nv12Processor processor;std::array<std::shared_ptr<SharedPair>,6> ring;std::shared_ptr<SharedPair> filling;std::deque<std::shared_ptr<SharedPair>> waiting;ComPtr<ID3D11Texture2D> eyeNv12;};
RING
int main(){
 State s;Readback r;ID3D11Device dev;ID3D11DeviceContext ctx;ID3D11Texture2D src;int image=0;
 auto eye=[&](bool right){src.left=++image;return shareEye(s,r,&dev,&ctx,&src,right,{float(image),0,0,0});};
 // A pair appears only after both eyes, and only once the GPU reports it finished.
 assert(eye(false)==S_OK&&!s.sharedPair&&!ctx.flushes&&eye(true)==S_OK&&ctx.flushes==1&&!s.sharedPair);
 phonevideo::pollResult=S_FALSE;assert(eye(false)==S_OK&&!s.sharedPair&&!sharedCurrent(s));phonevideo::pollResult=S_OK;assert(eye(true)==S_OK);
 assert(sharedCurrent(s)&&s.sequence==1&&s.sharedPair->texture->left==1&&s.sharedPair->texture->right==2&&s.pairPose[1][0]==2&&s.pairInfo.serials[1]==2&&s.pairInfo.cameras[1].right&&!s.pairInfo.cameras[0].right);
 // A texture held by the encoder is never written, however many frames follow.
 auto held=s.sharedPair;const int left=held->texture->left,right=held->texture->right;
 for(int i=0;i<60;++i){assert(eye(i%2)==S_OK);assert(s.sharedPair->texture->right==s.sharedPair->texture->left+1);}
 assert(held->texture->left==left&&held->texture->right==right&&phonevideo::created<=6);
 // A stalled GPU fills the ring, then frames are skipped without waiting; it recovers afterwards.
 phonevideo::pollResult=S_FALSE;int skipped=0;for(int i=0;i<40;++i)skipped+=eye(i%2)==S_FALSE;assert(skipped>20&&phonevideo::created==6);
 phonevideo::pollResult=S_OK;const auto before=s.sequence;assert(eye(false)==S_OK&&eye(true)==S_OK&&s.sequence>before&&r.waiting.size()==1);
 // A new generation drops everything recorded for the previous size or session.
 ++s.generation;assert(!sharedCurrent(s));const auto old=s.sequence;assert(eye(false)==S_OK&&s.sequence==old&&r.waiting.empty()&&eye(true)==S_OK&&eye(false)==S_OK&&sharedCurrent(s));
 // Eyes captured too far apart are not combined.
 std::this_thread::sleep_for(std::chrono::milliseconds(120));const auto rejected=s.rejectedPairs;assert(eye(true)==S_OK&&s.rejectedPairs==rejected+1&&r.waiting.empty());
 // Failures are reported so the caller can return to readback.
 phonevideo::createResult=E_FAIL;Readback fresh;assert(shareEye(s,fresh,&dev,&ctx,&src,false,{})==E_FAIL);
 assert(eye(false)==S_OK);phonevideo::pollResult=E_FAIL;assert(eye(true)==E_FAIL);
 std::puts("shared texture ring checks passed");
}
'''
code = code.replace('STEREO', str(root / 'src/StereoTiming.h')).replace('PAIR\n', cut('struct SharedPair : ', 'State& state(){')).replace('RING\n', cut('// Publish pairs the GPU has finished.', '}\nbool capture('))
with tempfile.TemporaryDirectory() as tmp:
    source = Path(tmp) / 'ring.cpp'
    source.write_text(code, encoding='utf-8')
    subprocess.run(['g++', '-std=c++20', '-Wall', '-Wextra', '-pthread', '-fsanitize=address,undefined', str(source), '-o', str(Path(tmp) / 'ring')], check=True)
    print(subprocess.run([str(Path(tmp) / 'ring')], check=True, capture_output=True, text=True).stdout.strip())
