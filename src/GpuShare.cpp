#include "GpuShare.h"
#include <atomic>
#include <dxgi.h>
namespace phonevideo {
using Microsoft::WRL::ComPtr;
HRESULT createSharedStereo(ID3D11Device* device,UINT width,UINT height,SharedStereo& out) noexcept {
 if(!device||!width||!height||width%2||height%2)return E_INVALIDARG;
 static std::atomic<std::uint64_t> next{0};
 D3D11_TEXTURE2D_DESC d{};d.Width=width*2;d.Height=height;d.MipLevels=d.ArraySize=1;d.Format=DXGI_FORMAT_NV12;d.SampleDesc.Count=1;
 d.Usage=D3D11_USAGE_DEFAULT;d.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;d.MiscFlags=D3D11_RESOURCE_MISC_SHARED;
 SharedStereo made;HRESULT hr=device->CreateTexture2D(&d,nullptr,made.texture.GetAddressOf());if(FAILED(hr))return hr;
 const D3D11_QUERY_DESC q{D3D11_QUERY_EVENT,0};hr=device->CreateQuery(&q,made.done.GetAddressOf());if(FAILED(hr))return hr;
 ComPtr<IDXGIResource> resource;hr=made.texture.As(&resource);if(FAILED(hr))return hr;
 HANDLE handle=nullptr;hr=resource->GetSharedHandle(&handle);if(FAILED(hr))return hr;if(!handle)return E_FAIL;
 ComPtr<IDXGIDevice> dxgi;hr=device->QueryInterface(IID_PPV_ARGS(dxgi.GetAddressOf()));if(FAILED(hr))return hr;
 ComPtr<IDXGIAdapter> adapter;hr=dxgi->GetAdapter(adapter.GetAddressOf());if(FAILED(hr))return hr;
 DXGI_ADAPTER_DESC info{};hr=adapter->GetDesc(&info);if(FAILED(hr))return hr;
 made.frame={handle,info.AdapterLuid.LowPart,info.AdapterLuid.HighPart,++next};out=made;return S_OK;
}
}
