#pragma once
#include <array>
#include <cmath>
namespace cameramath {
using Matrix=std::array<float,16>;
using Vec3=std::array<float,3>;
// Row-vector convention, LH view space: X right, Y up, Z forward.
struct Camera {
 std::array<float,9> rotation{}; // view = (world-origin)*rotation
 Vec3 origin{};                  // eye position in world units
 std::array<float,4> frustum{};  // left,right,bottom,top tangents (extent / near plane)
 bool valid=false;
};
// Skyrim stores a camera-relative view matrix (translation held in posAdjust).
inline bool cameraRelative(const Matrix& view){return std::abs(view[12])<1&&std::abs(view[13])<1&&std::abs(view[14])<1;}
// Accept absolute world positions: result = translate(-anchor) * matrix.
inline Matrix anchored(Matrix m,const Vec3& anchor){
 for(int j=0;j<4;++j)m[12+j]-=anchor[0]*m[j]+anchor[1]*m[4+j]+anchor[2]*m[8+j];
 return m;
}
inline Camera fromView(const Matrix& view,const Vec3& anchor,const std::array<float,4>& frustum){
 Camera c;c.frustum=frustum;
 for(int i=0;i<3;++i)for(int j=0;j<3;++j)c.rotation[i*3+j]=view[i*4+j];
 // origin = anchor - t * transpose(rotation)
 for(int i=0;i<3;++i)c.origin[i]=anchor[i]-(view[12]*c.rotation[i*3]+view[13]*c.rotation[i*3+1]+view[14]*c.rotation[i*3+2]);
 bool ok=frustum[1]>frustum[0]&&frustum[3]>frustum[2];
 for(float v:c.rotation)ok=ok&&std::isfinite(v);
 for(float v:c.origin)ok=ok&&std::isfinite(v);
 for(float v:c.frustum)ok=ok&&std::isfinite(v);
 for(int i=0;i<3&&ok;++i){float n=0;for(int j=0;j<3;++j)n+=c.rotation[i*3+j]*c.rotation[i*3+j];ok=std::abs(n-1)<.01f;}
 c.valid=ok;return c;
}
}
