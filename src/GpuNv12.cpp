#include "GpuNv12.h"
#include "GpuNv12Pool.h"
#include "GpuNv12Policy.h"
#include <utility>
namespace phonevideo {
using Microsoft::WRL::ComPtr;
HRESULT convertGpuNv12(ID3D11DeviceContext* context, ID3D11Texture2D* source, ComPtr<ID3D11Texture2D>& output,Nv12Processor* cache) noexcept {
 if(!context||!source||context->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE)return E_INVALIDARG;
 D3D11_TEXTURE2D_DESC d{};source->GetDesc(&d);
 if(!validGpuNv12(d.Width,d.Height,d.SampleDesc.Count,d.ArraySize,d.MipLevels))return E_INVALIDARG;
 if(d.Format!=DXGI_FORMAT_B8G8R8A8_UNORM&&d.Format!=DXGI_FORMAT_R8G8B8A8_UNORM)return DXGI_ERROR_UNSUPPORTED;
 ComPtr<ID3D11Device> device,owner;context->GetDevice(&device);source->GetDevice(&owner);
 if(device.Get()!=owner.Get())return E_INVALIDARG;
 ComPtr<ID3D11VideoDevice> vd;ComPtr<ID3D11VideoContext> vc;
 HRESULT hr=device.As(&vd);if(FAILED(hr))return hr;hr=context->QueryInterface(IID_PPV_ARGS(vc.GetAddressOf()));if(FAILED(hr))return hr;
 ComPtr<ID3D11VideoProcessorEnumerator> en;ComPtr<ID3D11VideoProcessor> processor;
 if(cache&&cache->device.Get()==device.Get()&&cache->width==d.Width&&cache->height==d.Height&&cache->format==d.Format){en=cache->enumerator;processor=cache->processor;}
 if(!processor){
  D3D11_VIDEO_PROCESSOR_CONTENT_DESC cd{};cd.InputFrameFormat=D3D11_VIDEO_FRAME_FORMAT_PROGRESSIVE;cd.InputWidth=cd.OutputWidth=d.Width;cd.InputHeight=cd.OutputHeight=d.Height;cd.InputFrameRate={60,1};cd.OutputFrameRate={60,1};cd.Usage=D3D11_VIDEO_USAGE_PLAYBACK_NORMAL;
  hr=vd->CreateVideoProcessorEnumerator(&cd,en.GetAddressOf());if(FAILED(hr))return hr;
  UINT flags=0;hr=en->CheckVideoProcessorFormat(d.Format,&flags);if(FAILED(hr)||!(flags&D3D11_VIDEO_PROCESSOR_FORMAT_SUPPORT_INPUT))return DXGI_ERROR_UNSUPPORTED;
  hr=en->CheckVideoProcessorFormat(DXGI_FORMAT_NV12,&flags);if(FAILED(hr)||!(flags&D3D11_VIDEO_PROCESSOR_FORMAT_SUPPORT_OUTPUT))return DXGI_ERROR_UNSUPPORTED;
  hr=vd->CreateVideoProcessor(en.Get(),0,processor.GetAddressOf());if(FAILED(hr))return hr;
  if(cache)*cache={device,en,processor,d.Width,d.Height,d.Format};
 }
 D3D11_TEXTURE2D_DESC target{};target.Width=d.Width;target.Height=d.Height;target.MipLevels=target.ArraySize=1;target.Format=DXGI_FORMAT_NV12;target.SampleDesc.Count=1;target.Usage=D3D11_USAGE_DEFAULT;target.BindFlags=D3D11_BIND_RENDER_TARGET;
 ComPtr<ID3D11Texture2D> texture;
 if(output && output.Get()!=source){D3D11_TEXTURE2D_DESC old{};output->GetDesc(&old);ComPtr<ID3D11Device> oldDevice;output->GetDevice(&oldDevice);
 if(oldDevice.Get()==device.Get()&&old.Width==target.Width&&old.Height==target.Height&&old.Format==target.Format&&old.MipLevels==1&&old.ArraySize==1&&old.SampleDesc.Count==1&&old.Usage==target.Usage&&old.BindFlags==target.BindFlags&&old.CPUAccessFlags==0&&old.MiscFlags==0)texture=output;}
 if(!texture){hr=device->CreateTexture2D(&target,nullptr,texture.GetAddressOf());if(FAILED(hr))return hr;}
 D3D11_VIDEO_PROCESSOR_INPUT_VIEW_DESC iv{};iv.ViewDimension=D3D11_VPIV_DIMENSION_TEXTURE2D;
 ComPtr<ID3D11VideoProcessorInputView> input;hr=vd->CreateVideoProcessorInputView(source,en.Get(),&iv,input.GetAddressOf());if(FAILED(hr))return hr;
 D3D11_VIDEO_PROCESSOR_OUTPUT_VIEW_DESC ov{};ov.ViewDimension=D3D11_VPOV_DIMENSION_TEXTURE2D;
 ComPtr<ID3D11VideoProcessorOutputView> view;hr=vd->CreateVideoProcessorOutputView(texture.Get(),en.Get(),&ov,view.GetAddressOf());if(FAILED(hr))return hr;
 D3D11_VIDEO_PROCESSOR_COLOR_SPACE in{},out{};in.RGB_Range=0;out.YCbCr_Matrix=0;out.Nominal_Range=D3D11_VIDEO_PROCESSOR_NOMINAL_RANGE_16_235;
 vc->VideoProcessorSetStreamColorSpace(processor.Get(),0,&in);vc->VideoProcessorSetOutputColorSpace(processor.Get(),&out);vc->VideoProcessorSetStreamAutoProcessingMode(processor.Get(),0,FALSE);
 D3D11_VIDEO_PROCESSOR_STREAM stream{};stream.Enable=TRUE;stream.pInputSurface=input.Get();
 hr=vc->VideoProcessorBlt(processor.Get(),view.Get(),0,1,&stream);if(SUCCEEDED(hr))output=texture;return hr;
}
HRESULT submitGpuNv12(ID3D11DeviceContext* context, ID3D11Texture2D* source, ComPtr<ID3D11Texture2D>& output, ComPtr<ID3D11Query>& completion) noexcept {
 if(!context||!source||context->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE)return E_INVALIDARG;
 ComPtr<ID3D11Device> device;context->GetDevice(&device);
 D3D11_QUERY_DESC desc{D3D11_QUERY_EVENT,0};ComPtr<ID3D11Query> query;
 HRESULT hr=device->CreateQuery(&desc,query.GetAddressOf());if(FAILED(hr))return hr;
 ComPtr<ID3D11Texture2D> texture=output;hr=convertGpuNv12(context,source,texture);if(FAILED(hr))return hr;
 context->End(query.Get());output=std::move(texture);completion=std::move(query);return S_OK;
}
HRESULT pollGpuNv12(ID3D11DeviceContext* context, ID3D11Query* completion) noexcept {
 if(!context||!completion||context->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE)return E_INVALIDARG;
 ComPtr<ID3D11Device> device,owner;context->GetDevice(&device);completion->GetDevice(&owner);
 if(device.Get()!=owner.Get())return E_INVALIDARG;
 D3D11_QUERY_DESC desc{};completion->GetDesc(&desc);if(desc.Query!=D3D11_QUERY_EVENT)return E_INVALIDARG;
 BOOL done=FALSE;HRESULT hr=context->GetData(completion,&done,sizeof(done),D3D11_ASYNC_GETDATA_DONOTFLUSH);
 return hr==S_OK&&!done?S_FALSE:hr;
}
}
