#pragma once
#include <cstdint>
#include <cstring>
#include <cmath>
namespace depthsample {
inline bool current(unsigned generation,unsigned activeGeneration,unsigned revision,unsigned activeRevision,unsigned side,unsigned activeSide){return generation==activeGeneration&&revision==activeRevision&&side==activeSide&&(side==32||side==64||side==128); }
// DXGI numeric formats: R32_TYPELESS/D32_FLOAT, R24G8_TYPELESS/D24_UNORM_S8_UINT,
// R16_TYPELESS/D16_UNORM. No assumptions about projection or reversed Z.
inline unsigned bytes(unsigned f){switch(f){case 39:case 40:case 44:case 45:return 4;case 53:case 55:return 2;default:return 0;}}
inline float decode(unsigned f,const void* p){if(f==39||f==40){float v;std::memcpy(&v,p,4);return v;}if(f==44||f==45){std::uint32_t v;std::memcpy(&v,p,4);return float(v&0xffffffu)/16777215.f;}if(f==53||f==55){std::uint16_t v;std::memcpy(&v,p,2);return float(v)/65535.f;}return -1;}
inline bool valid(float v){return std::isfinite(v)&&v>=0&&v<=1;}
}
