#include "MediaFoundation.h"
#include "VideoEncoder.h"
#include "Nv12.h"
#include "StreamLimits.h"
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
 explicit MFEncoder(EncoderConfig cfg):c(cfg){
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
 const char* name() const noexcept override {return "Media Foundation hardware";}
 // Dynamic mean bitrate is optional; false keeps the current rate.
 bool setBitrate(unsigned kbps) override{
  ComPtr<ICodecAPI> codec;if(!validBitrate(kbps)||FAILED(transform.As(&codec)))return false;
  if(codec->IsModifiable(&CODECAPI_AVEncCommonMeanBitRate)!=S_OK)return false;
  VARIANT v{};v.vt=VT_UI4;v.ulVal=kbps*1000;
  if(FAILED(codec->SetValue(&CODECAPI_AVEncCommonMeanBitRate,&v)))return false;
  c.kbps=kbps;return true;
 }
 EncodeResult encode(const unsigned char* data,std::size_t size,std::int64_t ts,bool key,std::vector<std::byte>& out) override{
  out.clear();try{if(!i420ToNv12(data,size,c.width,c.height,nv12))return EncodeResult::failed;
   ComPtr<IMFSample> sample;ComPtr<IMFMediaBuffer> buffer;check(MFCreateSample(&sample));check(MFCreateMemoryBuffer(static_cast<DWORD>(size),&buffer));BYTE* p=nullptr;check(buffer->Lock(&p,nullptr,nullptr));std::copy(nv12.begin(),nv12.end(),p);check(buffer->Unlock());check(buffer->SetCurrentLength(static_cast<DWORD>(size)));check(sample->AddBuffer(buffer.Get()));if(origin<0)origin=ts;check(sample->SetSampleTime((ts-origin)*10000));check(sample->SetSampleDuration(10000000/c.fps));
   const auto deadline=Clock::now()+std::chrono::milliseconds(100);
   waitFor(METransformNeedInput,deadline);
   if(key){ComPtr<ICodecAPI> codec;check(transform.As(&codec));VARIANT v{};v.vt=VT_UI4;v.ulVal=1;check(codec->SetValue(&CODECAPI_AVEncVideoForceKeyFrame,&v));}
   check(transform->ProcessInput(inputId,sample.Get(),0));
   waitFor(METransformHaveOutput,deadline);
   MFT_OUTPUT_STREAM_INFO info{};check(transform->GetOutputStreamInfo(outputId,&info));ComPtr<IMFSample> supplied; if(!(info.dwFlags&(MFT_OUTPUT_STREAM_PROVIDES_SAMPLES|MFT_OUTPUT_STREAM_CAN_PROVIDE_SAMPLES))){check(MFCreateSample(&supplied));ComPtr<IMFMediaBuffer> b;check(MFCreateAlignedMemoryBuffer(info.cbSize,info.cbAlignment?info.cbAlignment-1:0,&b));check(supplied->AddBuffer(b.Get()));}
   MFT_OUTPUT_DATA_BUFFER result{};result.dwStreamID=outputId;result.pSample=supplied.Get();DWORD status=0;auto hr=transform->ProcessOutput(0,1,&result,&status);ComPtr<IMFSample> produced;if(result.pSample==supplied.Get())produced=supplied;else produced.Attach(result.pSample);if(result.pEvents)result.pEvents->Release();if(hr==MF_E_TRANSFORM_NEED_MORE_INPUT)return EncodeResult::failed;check(hr);if(!produced||(result.dwStatus&MFT_OUTPUT_DATA_BUFFER_INCOMPLETE))return EncodeResult::failed;
   LONGLONG actual=0;check(produced->GetSampleTime(&actual));if(actual!=(ts-origin)*10000)return EncodeResult::failed;
   ComPtr<IMFMediaBuffer> bytes;check(produced->ConvertToContiguousBuffer(&bytes));DWORD len=0;check(bytes->Lock(&p,nullptr,&len));
   const bool annexB=len>=4&&p[0]==0&&p[1]==0&&(p[2]==1||(p[2]==0&&p[3]==1));
   try{if(annexB)out.assign(reinterpret_cast<std::byte*>(p),reinterpret_cast<std::byte*>(p)+len);}catch(...){bytes->Unlock();throw;}
   check(bytes->Unlock());return annexB?EncodeResult::produced:EncodeResult::failed;
  }catch(...){out.clear();return EncodeResult::failed;}
 }
};
}
std::unique_ptr<VideoEncoder> createHardwareEncoder(EncoderConfig c){if(!validStream(c.width,c.height,c.kbps,c.fps))throw std::invalid_argument("Invalid encoder configuration");return std::make_unique<MFEncoder>(c);}
}
