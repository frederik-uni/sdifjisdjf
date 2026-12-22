#include "../src/Nv12.h"
#include <cassert>
int main(){std::vector<unsigned char> in(64*64*3/2,7),out;auto n=64*64;std::fill(in.begin()+n,in.begin()+n+n/4,11);std::fill(in.begin()+n+n/4,in.end(),22);assert(phonevideo::i420ToNv12(in.data(),in.size(),64,64,out));assert(out.size()==in.size());for(int i=0;i<n;++i)assert(out[i]==7);for(int i=n;i<(int)out.size();i+=2){assert(out[i]==11);assert(out[i+1]==22);}assert(!phonevideo::i420ToNv12(in.data(),in.size()-1,64,64,out));assert(!phonevideo::i420ToNv12(nullptr,in.size(),64,64,out));}
