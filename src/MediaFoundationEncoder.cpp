#include "MediaFoundation.h"
#include "VideoEncoder.h"
#include "Nv12.h"
#include "StreamLimits.h"
#include <d3d11_4.h>
#include <dxgi.h>
#include <wrl/client.h>
#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <memory>
#include <stdexcept>
#include <thread>
#include <utility>
#include <vector>
namespace phonevideo {
namespace {
using Microsoft::WRL::ComPtr;
void check(HRESULT hr){if(FAILED(hr))throw std::runtime_error("Media Foundation encoder operation failed");}
struct Apartment { HRESULT hr=CoInitializeEx(nullptr,COINIT_MULTITHREADED); Apartment(){check(hr);} ~Apartment(){CoUninitialize();} };
struct Platform { Platform(){check(MFStartup(MF_VERSION));} ~Platform(){MFShutdown();} };
struct Candidates { IMFActivate** p=nullptr; UINT32 n=0; ~Candidates(){if(p){for(UINT32 i=0;i<n;++i)p[i]->Release();CoTaskMemFree(p);}} };
class MFEncoder final: public VideoEncoder {
 Apartment ownerApartment;
 Platform platform;
 ComPtr<IMFActivate> activation;
 ComPtr<IMFTransform> transform;
 ComPtr<IMFMediaEventGenerator> events;
 DWORD inputId=0,outputId=0;
 unsigned inputCredits=0;
 EncoderConfig c;
 std::vector<unsigned char> nv12;
 // Shared-texture mode only: a separate device on the game's adapter.
 ComPtr<ID3D11Device> device;
 ComPtr<IMFDXGIDeviceManager> manager;
 struct Opened {std::uint64_t id;ComPtr<ID3D11Texture2D> texture;};
 std::vector<Opened> opened;
 void openDevice(const SharedFrame& frame){
  ComPtr<IDXGIFactory1> factory;check(CreateDXGIFactory1(IID_PPV_ARGS(&factory)));
  ComPtr<IDXGIAdapter1> adapter;
  for(UINT i=0;;++i){
   check(factory->EnumAdapters1(i,adapter.ReleaseAndGetAddressOf()));DXGI_ADAPTER_DESC1 d{};check(adapter->GetDesc1(&d));
   if(d.AdapterLuid.LowPart==frame.adapterLow&&d.AdapterLuid.HighPart==frame.adapterHigh)break;
  }
  check(D3D11CreateDevice(adapter.Get(),D3D_DRIVER_TYPE_UNKNOWN,nullptr,D3D11_CREATE_DEVICE_VIDEO_SUPPORT|D3D11_CREATE_DEVICE_BGRA_SUPPORT,nullptr,0,D3D11_SDK_VERSION,&device,nullptr,nullptr));
  ComPtr<ID3D11Multithread> guard;check(device.As(&guard));guard->SetMultithreadProtected(TRUE);
  UINT token=0;check(MFCreateDXGIDeviceManager(&token,&manager));check(manager->ResetDevice(device.Get(),token));
 }
 ID3D11Texture2D* open(const SharedFrame& frame){
  for(auto& o:opened)if(o.id==frame.id)return o.texture.Get();
  if(opened.size()>=8)opened.clear();
  ComPtr<ID3D11Texture2D> texture;check(device->OpenSharedResource(static_cast<HANDLE>(frame.handle),IID_PPV_ARGS(&texture)));
  D3D11_TEXTURE2D_DESC d{};texture->GetDesc(&d);if(d.Width!=c.width||d.Height!=c.height||d.Format!=DXGI_FORMAT_NV12)throw std::runtime_error("Unexpected shared texture");
  opened.push_back({frame.id,texture});return opened.back().texture.Get();
 }
 LONGLONG origin=-1;
 using Clock=std::chrono::steady_clock;
 // The streaming interface associates exactly one output with this call's timestamp.
 // Reject transforms that require pipelining rather than waiting indefinitely.
 void waitFor(MediaEventType wanted,Clock::time_point deadline){
  if(!events)return;
  if(wanted==METransformNeedInput&&inputCredits){--inputCredits;return;}
  while(Clock::now()<deadline){
   ComPtr<IMFMediaEvent> event;
   const auto hr=events->GetEvent(MF_EVENT_FLAG_NO_WAIT,&event);
   if(hr==MF_E_NO_EVENTS_AVAILABLE){std::this_thread::sleep_for(std::chrono::milliseconds(1));continue;}
   check(hr);
   HRESULT status=S_OK;check(event->GetStatus(&status));check(status);
   MediaEventType type=MEUnknown;check(event->GetType(&type));
   if(type==wanted)return;
   if(type==METransformNeedInput)++inputCredits;
   if(type==MEError||type==METransformHaveOutput)throw std::runtime_error("Unexpected hardware encoder event");
  }
  throw std::runtime_error("Hardware encoder event timed out");
 }
public:
 explicit MFEncoder(EncoderConfig cfg,const SharedFrame* shared=nullptr):c(cfg){
  if(shared)openDevice(*shared);
  Candidates list; MFT_REGISTER_TYPE_INFO in{MFMediaType_Video,MFVideoFormat_NV12},out{MFMediaType_Video,MFVideoFormat_H264};
  check(MFTEnumEx(MFT_CATEGORY_VIDEO_ENCODER,MFT_ENUM_FLAG_HARDWARE|MFT_ENUM_FLAG_SORTANDFILTER,&in,&out,&list.p,&list.n));
  for(UINT32 i=0;i<list.n;++i){try{
   ComPtr<IMFTransform> t;check(list.p[i]->ActivateObject(IID_PPV_ARGS(&t)));
   ComPtr<IMFAttributes> attrs;
   ComPtr<IMFMediaEventGenerator> eventSource;
   if(SUCCEEDED(t->GetAttributes(&attrs))){
    UINT32 async=0;
    if(SUCCEEDED(attrs->GetUINT32(MF_TRANSFORM_ASYNC,&async))&&async){
     check(attrs->SetUINT32(MF_TRANSFORM_ASYNC_UNLOCK,TRUE));
     check(t.As(&eventSource));
    }
    // Best effort: some drivers expose this only through ICodecAPI.
    attrs->SetUINT32(MF_LOW_LATENCY,TRUE);
   }
   if(manager){
    UINT32 aware=0;if(!attrs||FAILED(attrs->GetUINT32(MF_SA_D3D11_AWARE,&aware))||!aware)throw std::runtime_error("Encoder cannot read textures");
    check(t->ProcessMessage(MFT_MESSAGE_SET_D3D_MANAGER,reinterpret_cast<ULONG_PTR>(manager.Get())));
   }
   DWORD inputs=0,outputs=0,inStream=0,outStream=0;
   check(t->GetStreamCount(&inputs,&outputs));
   if(inputs!=1||outputs!=1)throw std::runtime_error("Unsupported hardware encoder stream count");
   const auto ids=t->GetStreamIDs(1,&inStream,1,&outStream);
   if(ids!=E_NOTIMPL)check(ids);
   ComPtr<IMFMediaType> output,input;check(MFCreateMediaType(&output));check(MFCreateMediaType(&input));
   for(auto* type:{output.Get(),input.Get()}){check(type->SetGUID(MF_MT_MAJOR_TYPE,MFMediaType_Video));check(MFSetAttributeSize(type,MF_MT_FRAME_SIZE,c.width,c.height));check(MFSetAttributeRatio(type,MF_MT_FRAME_RATE,c.fps,1));check(type->SetUINT32(MF_MT_INTERLACE_MODE,MFVideoInterlace_Progressive));}
   check(output->SetGUID(MF_MT_SUBTYPE,MFVideoFormat_H264));check(output->SetUINT32(MF_MT_AVG_BITRATE,c.kbps*1000));check(output->SetUINT32(MF_MT_MPEG2_PROFILE,66));check(t->SetOutputType(outStream,output.Get(),0));
   check(input->SetGUID(MF_MT_SUBTYPE,MFVideoFormat_NV12));check(input->SetUINT32(MF_MT_DEFAULT_STRIDE,c.width));check(t->SetInputType(inStream,input.Get(),0));
   ComPtr<ICodecAPI> codec;
   if(SUCCEEDED(t.As(&codec))){
    VARIANT lowLatency{};lowLatency.vt=VT_BOOL;lowLatency.boolVal=VARIANT_TRUE;
    codec->SetValue(&CODECAPI_AVLowLatencyMode,&lowLatency);
   }
   check(t->ProcessMessage(MFT_MESSAGE_NOTIFY_BEGIN_STREAMING,0));check(t->ProcessMessage(MFT_MESSAGE_NOTIFY_START_OF_STREAM,0));
   activation=list.p[i];transform=std::move(t);events=std::move(eventSource);inputId=inStream;outputId=outStream;break;
  }catch(...){list.p[i]->ShutdownObject();}}
  if(!transform)throw std::runtime_error("No compatible hardware H264 encoder");
 }
 ~MFEncoder() override{
  transform->ProcessMessage(MFT_MESSAGE_NOTIFY_END_OF_STREAM,inputId);
  transform->ProcessMessage(MFT_MESSAGE_NOTIFY_END_STREAMING,0);
  events.Reset();transform.Reset();activation->ShutdownObject();
 }
 const char* name() const noexcept override {return manager?"Media Foundation zero-copy":"Media Foundation hardware";}
 // Dynamic mean bitrate is optional; false keeps the current rate.
 bool setBitrate(unsigned kbps) override{
  ComPtr<ICodecAPI> codec;if(!validBitrate(kbps)||FAILED(transform.As(&codec)))return false;
  if(codec->IsModifiable(&CODECAPI_AVEncCommonMeanBitRate)!=S_OK)return false;
  VARIANT v{};v.vt=VT_UI4;v.ulVal=kbps*1000;
  if(FAILED(codec->SetValue(&CODECAPI_AVEncCommonMeanBitRate,&v)))return false;
  c.kbps=kbps;return true;
 }
 EncodeResult encode(const unsigned char* data,std::size_t size,std::int64_t ts,bool key,std::vector<std::byte>& out) override{
  out.clear();try{if(manager||!i420ToNv12(data,size,c.width,c.height,nv12))return EncodeResult::failed;
   ComPtr<IMFMediaBuffer> buffer;check(MFCreateMemoryBuffer(static_cast<DWORD>(size),&buffer));BYTE* p=nullptr;check(buffer->Lock(&p,nullptr,nullptr));std::copy(nv12.begin(),nv12.end(),p);check(buffer->Unlock());check(buffer->SetCurrentLength(static_cast<DWORD>(size)));
   return encodeBuffer(buffer.Get(),ts,key,out);
  }catch(...){out.clear();return EncodeResult::failed;}
 }
 EncodeResult encodeShared(const SharedFrame& frame,std::int64_t ts,bool key,std::vector<std::byte>& out) override{
  out.clear();try{if(!manager)return EncodeResult::failed;
   ComPtr<IMFMediaBuffer> buffer;check(MFCreateDXGISurfaceBuffer(__uuidof(ID3D11Texture2D),open(frame),0,FALSE,&buffer));
   ComPtr<IMF2DBuffer> surface;check(buffer.As(&surface));DWORD size=0;check(surface->GetContiguousLength(&size));check(buffer->SetCurrentLength(size));
   return encodeBuffer(buffer.Get(),ts,key,out);
  }catch(...){out.clear();return EncodeResult::failed;}
 }
private:
 EncodeResult encodeBuffer(IMFMediaBuffer* buffer,std::int64_t ts,bool key,std::vector<std::byte>& out){
  out.clear();try{
   ComPtr<IMFSample> sample;check(MFCreateSample(&sample));check(sample->AddBuffer(buffer));if(origin<0)origin=ts;check(sample->SetSampleTime((ts-origin)*10000));check(sample->SetSampleDuration(10000000/c.fps));
   const auto deadline=Clock::now()+std::chrono::milliseconds(100);
   waitFor(METransformNeedInput,deadline);
   if(key){ComPtr<ICodecAPI> codec;check(transform.As(&codec));VARIANT v{};v.vt=VT_UI4;v.ulVal=1;check(codec->SetValue(&CODECAPI_AVEncVideoForceKeyFrame,&v));}
   check(transform->ProcessInput(inputId,sample.Get(),0));
   waitFor(METransformHaveOutput,deadline);
   MFT_OUTPUT_STREAM_INFO info{};check(transform->GetOutputStreamInfo(outputId,&info));ComPtr<IMFSample> supplied; if(!(info.dwFlags&(MFT_OUTPUT_STREAM_PROVIDES_SAMPLES|MFT_OUTPUT_STREAM_CAN_PROVIDE_SAMPLES))){check(MFCreateSample(&supplied));ComPtr<IMFMediaBuffer> b;check(MFCreateAlignedMemoryBuffer(info.cbSize,info.cbAlignment?info.cbAlignment-1:0,&b));check(supplied->AddBuffer(b.Get()));}
   MFT_OUTPUT_DATA_BUFFER result{};result.dwStreamID=outputId;result.pSample=supplied.Get();DWORD status=0;auto hr=transform->ProcessOutput(0,1,&result,&status);ComPtr<IMFSample> produced;if(result.pSample==supplied.Get())produced=supplied;else produced.Attach(result.pSample);if(result.pEvents)result.pEvents->Release();if(hr==MF_E_TRANSFORM_NEED_MORE_INPUT)return EncodeResult::failed;check(hr);if(!produced||(result.dwStatus&MFT_OUTPUT_DATA_BUFFER_INCOMPLETE))return EncodeResult::failed;
   LONGLONG actual=0;check(produced->GetSampleTime(&actual));if(actual!=(ts-origin)*10000)return EncodeResult::failed;
   ComPtr<IMFMediaBuffer> bytes;check(produced->ConvertToContiguousBuffer(&bytes));DWORD len=0;BYTE* p=nullptr;check(bytes->Lock(&p,nullptr,&len));
   const bool annexB=len>=4&&p[0]==0&&p[1]==0&&(p[2]==1||(p[2]==0&&p[3]==1));
   try{if(annexB)out.assign(reinterpret_cast<std::byte*>(p),reinterpret_cast<std::byte*>(p)+len);}catch(...){bytes->Unlock();throw;}
   check(bytes->Unlock());return annexB?EncodeResult::produced:EncodeResult::failed;
  }catch(...){out.clear();return EncodeResult::failed;}
 }
};
}
std::unique_ptr<VideoEncoder> createHardwareEncoder(EncoderConfig c){if(!validStream(c.width,c.height,c.kbps,c.fps))throw std::invalid_argument("Invalid encoder configuration");return std::make_unique<MFEncoder>(c);}
std::unique_ptr<VideoEncoder> createSharedEncoder(EncoderConfig c,const SharedFrame& first){if(!validStream(c.width,c.height,c.kbps,c.fps)||!first.handle)throw std::invalid_argument("Invalid encoder configuration");return std::make_unique<MFEncoder>(c,&first);}
}
