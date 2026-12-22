#pragma once
#include <d3d11.h>
#include <wrl/client.h>
#include <array>
#include <string>
#include <format>
#include <type_traits>
namespace renderinventory {
using Microsoft::WRL::ComPtr;
// Metadata only: never copy, map, bind or modify a game resource.
template<class View> void append(std::string& out, View* view, const char* stage, unsigned slot) {
    if (!view) return;
    ComPtr<ID3D11Resource> resource; view->GetResource(resource.GetAddressOf());
    ComPtr<ID3D11Texture2D> texture;
    if (!resource || FAILED(resource.As(&texture))) return;
    D3D11_TEXTURE2D_DESC d{}; texture->GetDesc(&d);
    std::conditional_t<std::is_same_v<View,ID3D11RenderTargetView>,D3D11_RENDER_TARGET_VIEW_DESC,
        std::conditional_t<std::is_same_v<View,ID3D11DepthStencilView>,D3D11_DEPTH_STENCIL_VIEW_DESC,D3D11_SHADER_RESOURCE_VIEW_DESC>> v{};
    view->GetDesc(&v);
    if (!out.empty()) out += ',';
    out += std::format("{{\"stage\":\"{}\",\"slot\":{},\"width\":{},\"height\":{},\"format\":{},\"viewFormat\":{},\"samples\":{},\"mips\":{},\"arraySize\":{},\"bindFlags\":{}}}",stage,slot,d.Width,d.Height,unsigned(d.Format),unsigned(v.Format),d.SampleDesc.Count,d.MipLevels,d.ArraySize,d.BindFlags);
}
inline std::string inspect(ID3D11DeviceContext* ctx) {
    std::string out;
    std::array<ID3D11RenderTargetView*,8> raw{}; ID3D11DepthStencilView* depth=nullptr;
    ctx->OMGetRenderTargets(unsigned(raw.size()),raw.data(),&depth);
    std::array<ComPtr<ID3D11RenderTargetView>,8> targets; ComPtr<ID3D11DepthStencilView> ds;
    ds.Attach(depth); for(unsigned i=0;i<raw.size();++i) targets[i].Attach(raw[i]);
    for(unsigned i=0;i<targets.size();++i) append(out,targets[i].Get(),"OM",i);
    append(out,ds.Get(),"depth",0);
    for(unsigned stage=0;stage<3;++stage){
        std::array<ID3D11ShaderResourceView*,128> views{};
        if(stage==0)ctx->PSGetShaderResources(0,unsigned(views.size()),views.data());
        else if(stage==1)ctx->VSGetShaderResources(0,unsigned(views.size()),views.data());
        else ctx->CSGetShaderResources(0,unsigned(views.size()),views.data());
        std::array<ComPtr<ID3D11ShaderResourceView>,128> owned;
        for(unsigned i=0;i<views.size();++i)owned[i].Attach(views[i]);
        for(unsigned i=0;i<owned.size();++i)append(out,owned[i].Get(),stage==0?"PS":stage==1?"VS":"CS",i);
    }
    return "["+out+"]";
}
}
