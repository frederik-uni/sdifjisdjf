#pragma once
#include <cmath>
#include <vector>
#include <cstdint>
#include <limits>
namespace positionalwarp {
// Reference forward splat in camera coordinates (+Z forward, +Y down).
// Translation is the new camera origin in old camera coordinates, in depth units.
struct Projection { double fx,fy,cx,cy; };
struct Translation { double x,y,z; };
struct Pixel { int source=-1; double depth=std::numeric_limits<double>::infinity(); };
inline bool valid(Projection p){return std::isfinite(p.fx)&&std::isfinite(p.fy)&&std::isfinite(p.cx)&&std::isfinite(p.cy)&&p.fx>0&&p.fy>0;}
// Frustum bounds at the near plane, camera Y up; pixel coordinates Y down.
inline Projection fromFrustum(double l,double r,double b,double t,double n,unsigned w,unsigned h){
 if(!w||!h||!std::isfinite(n)||n<=0||!std::isfinite(l)||!std::isfinite(r)||!std::isfinite(b)||!std::isfinite(t)||r<=l||t<=b)return {NAN,NAN,NAN,NAN};
 Projection p{w*n/(r-l),h*n/(t-b),-double(w)*l/(r-l),h*t/(t-b)};
 return valid(p)?p:Projection{NAN,NAN,NAN,NAN};
}
inline double linearDepth(std::uint16_t raw,double n,double f,bool reverse){
 if(raw==65535||!std::isfinite(n)||!std::isfinite(f)||n<=0||f<=n)return NAN;
 double z=raw/65534.0;if(reverse)z=1-z;return n/(1-z*(1-n/f));
}
inline std::vector<Pixel> forward(const std::vector<std::uint16_t>& depth,unsigned w,unsigned h,Projection oldP,Projection newP,Translation t,double n,double f,bool reverse){
 if(!w||!h||w>2048||h>2048||depth.size()!=std::size_t(w)*h||!valid(oldP)||!valid(newP)||!std::isfinite(t.x)||!std::isfinite(t.y)||!std::isfinite(t.z)||!std::isfinite(n)||!std::isfinite(f)||n<=0||f<=n)return {};
 std::vector<Pixel> out(depth.size());
 for(unsigned y=0;y<h;++y)for(unsigned x=0;x<w;++x){auto i=y*w+x;double d=linearDepth(depth[i],n,f,reverse),z=d-t.z;if(!std::isfinite(z)||z<n||z>f)continue;
 double u=newP.fx*((x+.5-oldP.cx)*d/oldP.fx-t.x)/z+newP.cx;
 double v=newP.fy*((y+.5-oldP.cy)*d/oldP.fy-t.y)/z+newP.cy;
 if(!std::isfinite(u)||!std::isfinite(v)||u<0||v<0||u>=w||v>=h)continue;
 auto& p=out[unsigned(v)*w+unsigned(u)];if(z<p.depth)p={int(i),z};
 }return out;
}
}
