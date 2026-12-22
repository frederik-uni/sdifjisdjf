// Without arguments: protocol checks against a fake helper.
// With "port width height frames file": drives the real helper, prints latency, writes H.264 and the source.
#include "../src/BridgeEncoder.h"
#include "../src/EncoderWorker.h"
#include <arpa/inet.h>
#include <algorithm>
#include <cassert>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <sys/socket.h>
#include <unistd.h>
using namespace phonevideo;
namespace {
struct FakeHelper {
 int listener=-1;unsigned short port=0;std::thread thread;std::uint32_t hello=0;std::string mode;
 explicit FakeHelper(std::string m,std::uint32_t status=0):hello(status),mode(std::move(m)){
  listener=socket(AF_INET,SOCK_STREAM,0);sockaddr_in a{};a.sin_family=AF_INET;a.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
  assert(bind(listener,reinterpret_cast<sockaddr*>(&a),sizeof a)==0&&listen(listener,1)==0);socklen_t n=sizeof a;getsockname(listener,reinterpret_cast<sockaddr*>(&a),&n);port=ntohs(a.sin_port);
  thread=std::thread([this]{serve();});
 }
 ~FakeHelper(){thread.join();close(listener);}
 static bool take(int fd,void* p,std::size_t n){return recv(fd,p,n,MSG_WAITALL)==static_cast<ssize_t>(n);}
 void serve(){
  const int fd=accept(listener,nullptr,nullptr);std::uint32_t h[6];
  if(take(fd,h,sizeof h)){
   assert(std::memcmp(h,"PVRE",4)==0&&h[1]==1&&h[2]==64&&h[3]==64);send(fd,&hello,4,0);std::uint32_t type;
   while(take(fd,&type,4)){
    if(type==2){std::uint32_t rate,a[2]={0,0};if(!take(fd,&rate,4))break;assert(rate==1500);send(fd,a,8,0);continue;}
    std::uint32_t f[4];if(!take(fd,f,sizeof f))break;std::vector<unsigned char> frame(f[3]);if(!take(fd,frame.data(),frame.size()))break;
    assert(type==1&&f[3]==64*64*3/2&&frame[5]==5&&(std::uint64_t(f[2])<<32|f[1])==0x1234567890ull);
    if(mode=="slow")std::this_thread::sleep_for(std::chrono::milliseconds(400));
    if(mode=="close")break;
    const unsigned char good[]={0,0,0,1,0x65,static_cast<unsigned char>(f[0])},bad[]={9,9,9,9,9,9};
    std::uint32_t a[2]={mode=="skip"?1u:mode=="error"?2u:0u,mode=="skip"||mode=="error"?0u:mode=="huge"?0x7fffffffu:6u};
    send(fd,a,8,0);if(a[1]==6)send(fd,mode=="garbage"?bad:good,6,0);
   }
  }
  close(fd);
 }
};
EncodeResult once(const std::string& mode,std::vector<std::byte>& out){
 FakeHelper helper(mode);auto encoder=createBridgeEncoder({64,64,1000,30},helper.port);
 std::vector<unsigned char> frame(64*64*3/2);for(std::size_t i=0;i<frame.size();++i)frame[i]=static_cast<unsigned char>(i);
 const auto result=encoder->encode(frame.data(),frame.size(),0x1234567890ll,true,out);
 if(mode=="good"){assert(encoder->setBitrate(1500)&&!encoder->setBitrate(1));assert(encoder->encode(frame.data(),frame.size(),0x1234567890ll,false,out)==EncodeResult::produced&&out[5]==std::byte{0});}
 if(mode=="slow"||mode=="huge"||mode=="close"){assert(encoder->encode(frame.data(),frame.size(),0,true,out)==EncodeResult::failed&&!encoder->setBitrate(1500));}
 return result;
}
void real(char** v){
 const unsigned w=std::atoi(v[2]),h=std::atoi(v[3]),frames=std::atoi(v[4]);const std::string file=v[5];
 auto encoder=createBridgeEncoder({w,h,8000,60},static_cast<unsigned short>(std::atoi(v[1])));
 std::vector<unsigned char> frame(std::size_t(w)*h*3/2);std::vector<std::byte> out;std::vector<double> times;std::ofstream video(file+".h264",std::ios::binary),source(file+".yuv",std::ios::binary);std::size_t bytes=0,skipped=0;
 for(unsigned n=0;n<frames;++n){
  for(unsigned y=0;y<h;++y)for(unsigned x=0;x<w;++x)frame[std::size_t(y)*w+x]=static_cast<unsigned char>(40+((x+n*4)/2+y/3)%160);
  for(unsigned y=0;y<h/2;++y)for(unsigned x=0;x<w/2;++x){const auto i=std::size_t(w)*h+std::size_t(y)*(w/2)+x;frame[i]=static_cast<unsigned char>(90+(x+n)/8%70);frame[i+std::size_t(w)*h/4]=static_cast<unsigned char>(90+y/8%70);}
  if(n==frames/2)assert(encoder->setBitrate(12000));
  const auto start=std::chrono::steady_clock::now();const auto result=encoder->encode(frame.data(),frame.size(),1000+n*17,n%60==0,out);times.push_back(std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count());
  assert(result!=EncodeResult::failed);if(result==EncodeResult::skipped){++skipped;continue;}
  if(n%60==0)assert((std::to_integer<int>(out[4])&31)==7); // key frames start with parameter sets
  video.write(reinterpret_cast<const char*>(out.data()),static_cast<std::streamsize>(out.size()));source.write(reinterpret_cast<const char*>(frame.data()),static_cast<std::streamsize>(frame.size()));bytes+=out.size();
  std::this_thread::sleep_for(std::chrono::milliseconds(5));
 }
 std::sort(times.begin()+1,times.end());std::printf("%s %ux%u frames %u skipped %zu first %.1f ms median %.1f ms p95 %.1f ms average %zu bytes\n",encoder->name(),w,h,frames,skipped,times[0],times[times.size()/2],times[times.size()*95/100],bytes/frames);
}
}
int main(int argc,char** argv){
 std::signal(SIGPIPE,SIG_IGN);if(argc==6){real(argv);return 0;}
 std::vector<std::byte> out;
 assert(once("good",out)==EncodeResult::produced);
 assert(once("skip",out)==EncodeResult::skipped&&out.empty());
 for(const char* mode:{"error","garbage","huge","close","slow"})assert(once(mode,out)==EncodeResult::failed&&out.empty());
 bool refused=false;{FakeHelper helper("good",1);try{createBridgeEncoder({64,64,1000,30},helper.port);}catch(const std::runtime_error&){refused=true;}}assert(refused);
 refused=false;try{createBridgeEncoder({64,64,1000,30},1);}catch(const std::runtime_error&){refused=true;}assert(refused);
 std::puts("bridge encoder protocol checks passed");
}
