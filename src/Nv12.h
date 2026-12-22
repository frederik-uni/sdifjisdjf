#pragma once
#include "StreamLimits.h"
#include <vector>
#include <algorithm>
namespace phonevideo {
inline bool i420ToNv12(const unsigned char* data, std::size_t size,unsigned w,unsigned h,std::vector<unsigned char>& out){
 if(!data||!validStream(w,h,500,10)||size!=static_cast<std::size_t>(w)*h*3/2)return false;
 const auto n=static_cast<std::size_t>(w)*h;out.resize(size);std::copy_n(data,n,out.data());
 for(std::size_t i=0;i<n/4;++i){out[n+2*i]=data[n+i];out[n+2*i+1]=data[n+n/4+i];}return true;
}
}
