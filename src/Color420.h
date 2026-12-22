#pragma once
#include <algorithm>
#include <cstddef>
#include <vector>
namespace phonevideo {
inline bool valid420(unsigned w,unsigned h){return w&&h&&!(w%2)&&!(h%2)&&w<=8192&&h<=8192;}
inline unsigned char clip(int n){return static_cast<unsigned char>(std::clamp(n,0,255));}
inline bool convert420(const std::vector<unsigned char>& b,unsigned w,unsigned h,std::vector<unsigned char>& out){
 if(!valid420(w,h)||b.size()!=static_cast<size_t>(w)*h*4)return false;
 out.resize(static_cast<size_t>(w)*h*3/2);auto* y=out.data();auto* u=y+static_cast<size_t>(w)*h;auto* v=u+static_cast<size_t>(w)*h/4;
 for(unsigned j=0;j<h;j+=2)for(unsigned i=0;i<w;i+=2){int rr=0,gg=0,bb=0;for(unsigned dy=0;dy<2;++dy)for(unsigned dx=0;dx<2;++dx){auto k=static_cast<size_t>(j+dy)*w+i+dx;int B=b[k*4],G=b[k*4+1],R=b[k*4+2];y[k]=clip(((66*R+129*G+25*B+128)>>8)+16);rr+=R;gg+=G;bb+=B;}rr/=4;gg/=4;bb/=4;auto k=static_cast<size_t>(j/2)*(w/2)+i/2;u[k]=clip(((-38*rr-74*gg+112*bb+128)>>8)+128);v[k]=clip(((112*rr-94*gg-18*bb+128)>>8)+128);}
 return true;
}
}
