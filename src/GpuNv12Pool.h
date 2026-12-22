#pragma once
#include "GpuNv12.h"
#include <array>
#include <cstdint>
namespace phonevideo {
// Render-thread only. Consumer must release only after all GPU reads finish.
// A failed query quarantines its slot until the pool is destroyed.
class GpuNv12Pool {
 using Texture=Microsoft::WRL::ComPtr<ID3D11Texture2D>;
 using Query=Microsoft::WRL::ComPtr<ID3D11Query>;
 struct Slot { Texture texture; Query query; std::uint64_t token=0; bool leased=false, failed=false; };
 std::array<Slot,3> slots_{};
 Microsoft::WRL::ComPtr<ID3D11DeviceContext> context_;
 std::uint64_t next_=0;
public:
 explicit GpuNv12Pool(ID3D11DeviceContext* context):context_(context){}
 GpuNv12Pool(const GpuNv12Pool&)=delete;
 GpuNv12Pool& operator=(const GpuNv12Pool&)=delete;
 HRESULT submit(ID3D11Texture2D* source, std::uint64_t& token) noexcept {
  if(!context_||!source||next_==UINT64_MAX)return E_INVALIDARG;
  for(auto& s:slots_) {
   if(s.failed||s.leased)continue;
   if(s.query){auto hr=pollGpuNv12(context_.Get(),s.query.Get());if(hr==S_FALSE)continue;if(FAILED(hr)){s.failed=true;continue;}s.query.Reset();}
   auto hr=submitGpuNv12(context_.Get(),source,s.texture,s.query);if(FAILED(hr))return hr;
   s.token=++next_;s.leased=true;token=s.token;return S_OK;
  }return S_FALSE;
 }
 HRESULT acquire(std::uint64_t token, Texture& output) noexcept {
  for(auto& s:slots_)if(s.leased&&s.token==token&&!s.failed){auto hr=pollGpuNv12(context_.Get(),s.query.Get());if(FAILED(hr))s.failed=true;if(hr==S_OK)output=s.texture;return hr;}
  return E_INVALIDARG;
 }
 bool release(std::uint64_t token) noexcept {for(auto& s:slots_)if(s.leased&&s.token==token){s.leased=false;return true;}return false;}
};
}
