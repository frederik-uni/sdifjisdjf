#include "GpuDepth.h"
#include <Windows.h>
#include <d3dcompiler.h>
#include <array>
namespace phonedepth {
using Microsoft::WRL::ComPtr;
namespace {
// Texel centers match the CPU sampler in NativePhone.cpp.
constexpr char source[]=R"(
cbuffer Size:register(b0){uint side,width,height,pad;};
Texture2D<float> depthTexture:register(t0);
RWTexture2D<float> grid:register(u0);
[numthreads(8,8,1)] void main(uint3 id:SV_DispatchThreadID){
 if(id.x>=side||id.y>=side)return;
 uint2 p=(2*id.xy+1)*uint2(width,height)/(2*side);
 grid[id.xy]=depthTexture.Load(int3(p,0));
})";
// Loaded on demand: a missing compiler must not prevent the plugin from loading.
decltype(&D3DCompile) compiler() noexcept {
 static const auto fn=[]{const auto lib=LoadLibraryW(L"d3dcompiler_47.dll");return lib?reinterpret_cast<decltype(&D3DCompile)>(GetProcAddress(lib,"D3DCompile")):nullptr;}();
 return fn;
}
}
HRESULT Reducer::prepare(ID3D11Device* dev,unsigned side) noexcept {
 if(device.Get()!=dev){*this=Reducer{};device=dev;}
 if(failed)return E_FAIL;
 HRESULT hr=S_OK;
 if(!shader){
  failed=true; // cleared only when every step succeeds
  const auto compile=compiler();if(!compile)return E_NOINTERFACE;
  ComPtr<ID3DBlob> code,errors;
  hr=compile(source,sizeof(source)-1,nullptr,nullptr,nullptr,"main","cs_5_0",D3DCOMPILE_OPTIMIZATION_LEVEL3,0,code.GetAddressOf(),errors.GetAddressOf());if(FAILED(hr))return hr;
  D3D11_BUFFER_DESC b{};b.ByteWidth=16;b.Usage=D3D11_USAGE_DEFAULT;b.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
  hr=dev->CreateBuffer(&b,nullptr,constants.ReleaseAndGetAddressOf());if(FAILED(hr))return hr;
  hr=dev->CreateComputeShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,shader.ReleaseAndGetAddressOf());if(FAILED(hr))return hr;
  failed=false;
 }
 if(!grid||gridSide!=side){
  output.Reset();
  D3D11_TEXTURE2D_DESC d{};d.Width=d.Height=side;d.MipLevels=d.ArraySize=1;d.Format=DXGI_FORMAT_R32_FLOAT;d.SampleDesc.Count=1;d.Usage=D3D11_USAGE_DEFAULT;d.BindFlags=D3D11_BIND_UNORDERED_ACCESS;
  hr=dev->CreateTexture2D(&d,nullptr,grid.ReleaseAndGetAddressOf());if(FAILED(hr))return hr;
  hr=dev->CreateUnorderedAccessView(grid.Get(),nullptr,output.GetAddressOf());if(FAILED(hr)){grid.Reset();return hr;}
  gridSide=side;
 }
 return S_OK;
}
HRESULT Reducer::submit(ID3D11DeviceContext* context,ID3D11ShaderResourceView* depth,unsigned width,unsigned height,unsigned side,Ptr<ID3D11Texture2D>& staging) noexcept {
 if(!context||!depth||!width||!height||(side!=32&&side!=64&&side!=128))return E_INVALIDARG;
 ComPtr<ID3D11Device> dev,owner;context->GetDevice(dev.GetAddressOf());depth->GetDevice(owner.GetAddressOf());
 if(dev.Get()!=owner.Get())return E_INVALIDARG;
 D3D11_SHADER_RESOURCE_VIEW_DESC view{};depth->GetDesc(&view);if(view.ViewDimension!=D3D11_SRV_DIMENSION_TEXTURE2D)return E_INVALIDARG;
 HRESULT hr=prepare(dev.Get(),side);if(FAILED(hr))return hr;
 if(staging){D3D11_TEXTURE2D_DESC old{};staging->GetDesc(&old);if(old.Width!=side||old.Height!=side||old.Format!=DXGI_FORMAT_R32_FLOAT)staging.Reset();}
 if(!staging){
  D3D11_TEXTURE2D_DESC d{};d.Width=d.Height=side;d.MipLevels=d.ArraySize=1;d.Format=DXGI_FORMAT_R32_FLOAT;d.SampleDesc.Count=1;d.Usage=D3D11_USAGE_STAGING;d.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
  hr=dev->CreateTexture2D(&d,nullptr,staging.GetAddressOf());if(FAILED(hr))return hr;
 }
 // Save state, attaching every returned reference so it is released.
 ComPtr<ID3D11ComputeShader> oldShader;ComPtr<ID3D11ShaderResourceView> oldView;ComPtr<ID3D11UnorderedAccessView> oldOutput;ComPtr<ID3D11Buffer> oldConstants;
 context->CSGetShader(oldShader.GetAddressOf(),nullptr,nullptr);context->CSGetShaderResources(0,1,oldView.GetAddressOf());context->CSGetUnorderedAccessViews(0,1,oldOutput.GetAddressOf());context->CSGetConstantBuffers(0,1,oldConstants.GetAddressOf());
 std::array<ID3D11RenderTargetView*,D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT> targets{};ID3D11DepthStencilView* depthTarget=nullptr;
 context->OMGetRenderTargets(static_cast<UINT>(targets.size()),targets.data(),&depthTarget);
 // A depth buffer cannot be bound for writing while it is sampled.
 context->OMSetRenderTargets(0,nullptr,nullptr);
 const UINT size[4]={side,width,height,0};context->UpdateSubresource(constants.Get(),0,nullptr,size,0,0);
 ID3D11Buffer* cb=constants.Get();ID3D11UnorderedAccessView* uav=output.Get();
 context->CSSetShader(shader.Get(),nullptr,0);context->CSSetConstantBuffers(0,1,&cb);context->CSSetShaderResources(0,1,&depth);context->CSSetUnorderedAccessViews(0,1,&uav,nullptr);
 context->Dispatch((side+7)/8,(side+7)/8,1);
 ID3D11UnorderedAccessView* noOutput=nullptr;context->CSSetUnorderedAccessViews(0,1,&noOutput,nullptr);
 context->CopyResource(staging.Get(),grid.Get());
 context->CSSetShaderResources(0,1,oldView.GetAddressOf());context->CSSetUnorderedAccessViews(0,1,oldOutput.GetAddressOf(),nullptr);context->CSSetConstantBuffers(0,1,oldConstants.GetAddressOf());context->CSSetShader(oldShader.Get(),nullptr,0);
 context->OMSetRenderTargets(static_cast<UINT>(targets.size()),targets.data(),depthTarget);
 for(auto* target:targets)if(target)target->Release();
 if(depthTarget)depthTarget->Release();
 return S_OK;
}
}
