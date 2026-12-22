#pragma once
#include "Color420.h"
namespace phonevideo {
// Pack two tightly packed NV12 eyes side by side into one I420 frame.
inline bool stereoI420(const std::vector<unsigned char>& left,const std::vector<unsigned char>& right,unsigned w,unsigned h,std::vector<unsigned char>& out){
 const auto pixels=static_cast<std::size_t>(w)*h;
 if(!valid420(w,h)||w>4096||left.size()!=pixels*3/2||right.size()!=left.size())return false;
 out.resize(pixels*3);
 auto* u=out.data()+pixels*2;auto* v=u+pixels/2;
 for(unsigned e=0;e<2;++e){
  const auto* src=(e?right:left).data();
  for(unsigned y=0;y<h;++y)std::copy_n(src+static_cast<std::size_t>(y)*w,w,out.data()+(static_cast<std::size_t>(y)*2+e)*w);
  for(unsigned y=0;y<h/2;++y){const auto* uv=src+pixels+static_cast<std::size_t>(y)*w;const auto row=static_cast<std::size_t>(y)*w+e*(w/2);
   for(unsigned x=0;x<w/2;++x){u[row+x]=uv[2*x];v[row+x]=uv[2*x+1];}}
 }
 return true;
}
// BT.601 limited-range inverse, for JPEG preview of planar frames.
inline bool i420ToBgra(const std::vector<unsigned char>& in,unsigned w,unsigned h,std::vector<unsigned char>& out){
 const auto pixels=static_cast<std::size_t>(w)*h;
 if(!valid420(w,h)||in.size()!=pixels*3/2)return false;
 out.resize(pixels*4);
 for(unsigned y=0;y<h;++y)for(unsigned x=0;x<w;++x){
  const auto i=static_cast<std::size_t>(y)*w+x,c=static_cast<std::size_t>(y/2)*(w/2)+x/2;
  const int Y=298*(in[i]-16),U=in[pixels+c]-128,V=in[pixels+pixels/4+c]-128;
  out[i*4]=clip((Y+516*U+128)>>8);out[i*4+1]=clip((Y-100*U-208*V+128)>>8);out[i*4+2]=clip((Y+409*V+128)>>8);out[i*4+3]=255;
 }
 return true;
}
}
