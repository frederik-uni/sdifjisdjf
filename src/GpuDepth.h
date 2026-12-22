#pragma once
#include <d3d11.h>
#include <wrl/client.h>
namespace phonedepth {
// Samples a depth view down to a small R32_FLOAT grid so only that grid is read back.
// Render thread only. Restores the compute and output-merger state it touches.
class Reducer {
 template<class T> using Ptr=Microsoft::WRL::ComPtr<T>;
 Ptr<ID3D11Device> device;
 Ptr<ID3D11ComputeShader> shader;
 Ptr<ID3D11Buffer> constants;
 Ptr<ID3D11Texture2D> grid;
 Ptr<ID3D11UnorderedAccessView> output;
 unsigned gridSide=0;
 bool failed=false;
 HRESULT prepare(ID3D11Device* dev,unsigned side) noexcept;
public:
 // On success, staging holds a pending side*side copy. Any failure means use full readback.
 HRESULT submit(ID3D11DeviceContext* context,ID3D11ShaderResourceView* depth,unsigned width,unsigned height,unsigned side,Ptr<ID3D11Texture2D>& staging) noexcept;
};
}
