#include "../src/EncoderWorker.h"
#include <cassert>
using namespace phonevideo;
struct Fake:VideoEncoder{
 std::thread::id owner=std::this_thread::get_id();bool fail;bool* destroyed;bool* forced;
 Fake(bool f,bool* d,bool* k):fail(f),destroyed(d),forced(k){}
 ~Fake(){assert(owner==std::this_thread::get_id());*destroyed=true;}
 bool setBitrate(unsigned)override{assert(owner==std::this_thread::get_id());return true;}
 EncodeResult encode(const unsigned char*,std::size_t,std::int64_t,bool key,std::vector<std::byte>& out)override{assert(owner==std::this_thread::get_id());*forced=key;out.push_back(fail?std::byte{2}:std::byte{1});return fail?EncodeResult::failed:EncodeResult::produced;}
};
int main(){bool hd=false,sd=false,hk=false,sk=false;int count=0;EncoderConfig c{64,64,1000,30};std::vector<unsigned char> in(64*64*3/2);std::vector<std::byte> out;
 auto sw=[&](EncoderConfig cfg){assert(cfg.kbps==1500||cfg.kbps==1000);++count;return std::make_unique<Fake>(false,&sd,&sk);};
 {EncoderWorker w(c,sw,[&](EncoderConfig){return std::make_unique<Fake>(true,&hd,&hk);});assert(w.setBitrate(1500));assert(!w.setBitrate(1));assert(w.encode(in.data(),in.size(),0,false,out)==EncodeResult::produced);assert(hd&&sk&&count==1&&out.size()==1&&out.front()==std::byte{1});assert(w.encode(in.data(),in.size(),34,false,out)==EncodeResult::produced);assert(!sk&&count==1&&out.size()==1&&out.front()==std::byte{1});assert(w.encode(nullptr,0,0,false,out)==EncodeResult::failed&&out.empty());}assert(sd);
 {EncoderWorker w(c,sw,[](EncoderConfig)->std::unique_ptr<VideoEncoder>{throw std::runtime_error("unavailable");});assert(w.encode(in.data(),in.size(),0,false,out)==EncodeResult::produced);assert(count==2);}
}
