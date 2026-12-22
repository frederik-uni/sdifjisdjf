#include "../src/EncoderWorker.h"
#include <cassert>
using namespace phonevideo;
struct Fake:VideoEncoder{
 std::thread::id owner=std::this_thread::get_id();bool fail;bool* destroyed;bool* forced;
 Fake(bool f,bool* d,bool* k):fail(f),destroyed(d),forced(k){}
 ~Fake(){assert(owner==std::this_thread::get_id());*destroyed=true;}
 bool setBitrate(unsigned)override{assert(owner==std::this_thread::get_id());return true;}
 int sharedLeft=0;EncodeResult encodeShared(const SharedFrame& f,std::int64_t,bool key,std::vector<std::byte>& out)override{assert(owner==std::this_thread::get_id()&&f.id==7);*forced=key;out.push_back(std::byte{3});return sharedLeft-->0?EncodeResult::produced:EncodeResult::failed;}
 EncodeResult encode(const unsigned char*,std::size_t,std::int64_t,bool key,std::vector<std::byte>& out)override{assert(owner==std::this_thread::get_id());*forced=key;out.push_back(fail?std::byte{2}:std::byte{1});return fail?EncodeResult::failed:EncodeResult::produced;}
};
int main(){bool hd=false,sd=false,hk=false,sk=false;int count=0;EncoderConfig c{64,64,1000,30};std::vector<unsigned char> in(64*64*3/2);std::vector<std::byte> out;
 auto sw=[&](EncoderConfig cfg){assert(cfg.kbps==1500||cfg.kbps==1000);++count;return std::make_unique<Fake>(false,&sd,&sk);};
 {EncoderWorker w(c,sw,[&](EncoderConfig){return std::make_unique<Fake>(true,&hd,&hk);});assert(w.setBitrate(1500));assert(!w.setBitrate(1));assert(w.encode(in.data(),in.size(),0,false,out)==EncodeResult::produced);assert(hd&&sk&&count==1&&out.size()==1&&out.front()==std::byte{1});assert(w.encode(in.data(),in.size(),34,false,out)==EncodeResult::produced);assert(!sk&&count==1&&out.size()==1&&out.front()==std::byte{1});assert(w.encode(nullptr,0,0,false,out)==EncodeResult::failed&&out.empty());}assert(sd);
 {EncoderWorker w(c,sw,[](EncoderConfig)->std::unique_ptr<VideoEncoder>{throw std::runtime_error("unavailable");});assert(w.encode(in.data(),in.size(),0,false,out)==EncodeResult::produced);assert(count==2);}
 // Shared textures: used until the first failure, then memory frames restart with a key frame.
 {bool gd=false,gk=false;int made=0;SharedFrame f{&gd,1,2,7};auto gpu=[&](EncoderConfig,const SharedFrame& first){assert(first.id==7);++made;auto e=std::make_unique<Fake>(false,&gd,&gk);e->sharedLeft=2;return e;};
  EncoderWorker w(c,sw,{},gpu);assert(count==3);assert(w.encodeShared({},0,false,out)==EncodeResult::failed&&!made);
  assert(w.encodeShared(f,0,false,out)==EncodeResult::produced&&gk&&made==1&&out.front()==std::byte{3});assert(w.encodeShared(f,1,false,out)==EncodeResult::produced&&!gk);
  assert(w.encodeShared(f,2,false,out)==EncodeResult::failed&&out.empty()&&gd&&count==4);sk=false;
  assert(w.encode(in.data(),in.size(),3,false,out)==EncodeResult::produced&&sk);assert(w.encode(in.data(),in.size(),4,false,out)==EncodeResult::produced&&!sk);
  assert(w.encodeShared(f,5,false,out)==EncodeResult::failed&&made==1);}
 // A memory frame while sharing is active switches back too; a failing shared factory leaves a working encoder.
 {bool gd=false,gk=false;SharedFrame f{&gd,1,2,7};EncoderWorker w(c,sw,{},[&](EncoderConfig,const SharedFrame&){auto e=std::make_unique<Fake>(false,&gd,&gk);e->sharedLeft=9;return e;});assert(w.encodeShared(f,0,false,out)==EncodeResult::produced);assert(w.encode(in.data(),in.size(),1,false,out)==EncodeResult::produced&&gd&&sk&&out.front()==std::byte{1});}
 {SharedFrame f{&c,1,2,7};EncoderWorker w(c,sw,{},[](EncoderConfig,const SharedFrame&)->std::unique_ptr<VideoEncoder>{throw std::runtime_error("no device");});assert(w.encodeShared(f,0,false,out)==EncodeResult::failed);assert(w.encode(in.data(),in.size(),1,false,out)==EncodeResult::produced&&sk);}
}
