#pragma once
#include <d3d11.h>
#include <dxgi.h>
#include <wrl/client.h>
namespace phonevideo {
// Reusable video processor; recreated when device, size or format changes.
struct Nv12Processor {
 Microsoft::WRL::ComPtr<ID3D11Device> device;
 Microsoft::WRL::ComPtr<ID3D11VideoProcessorEnumerator> enumerator;
 Microsoft::WRL::ComPtr<ID3D11VideoProcessor> processor;
 UINT width=0,height=0;DXGI_FORMAT format=DXGI_FORMAT_UNKNOWN;
};
// Render-thread only. Returned texture is owned by caller; no CPU mapping.
// Existing compatible output may be overwritten; caller must ensure it is idle.
// Output uses the input device and must not be reused until consumers finish.
HRESULT convertGpuNv12(ID3D11DeviceContext* context, ID3D11Texture2D* source,
 Microsoft::WRL::ComPtr<ID3D11Texture2D>& output,Nv12Processor* cache=nullptr) noexcept;
// Submit conversion and an event query transactionally. Poll only on the owning
// immediate context; S_FALSE means pending, failure means discard the frame.
HRESULT submitGpuNv12(ID3D11DeviceContext* context, ID3D11Texture2D* source,
 Microsoft::WRL::ComPtr<ID3D11Texture2D>& output,
 Microsoft::WRL::ComPtr<ID3D11Query>& completion) noexcept;
HRESULT pollGpuNv12(ID3D11DeviceContext* context, ID3D11Query* completion) noexcept;
}
