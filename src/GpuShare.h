#pragma once
#include "VideoEncoder.h"
#include <d3d11.h>
#include <wrl/client.h>
namespace phonevideo {
// Side-by-side NV12 texture written by the game's device and read by the encoder's device.
// The encoder may read it only after `done` has completed on the game's context.
struct SharedStereo {
 Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
 Microsoft::WRL::ComPtr<ID3D11Query> done;
 SharedFrame frame;
};
// Size is one eye. Fails where the driver cannot share NV12 textures.
HRESULT createSharedStereo(ID3D11Device* device,UINT width,UINT height,SharedStereo& out) noexcept;
}
