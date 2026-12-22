#include "BridgeEncoder.h"
#include "StreamLimits.h"
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#endif
#include <array>
#include <cstring>
#include <stdexcept>
namespace phonevideo {
namespace {
#ifdef _WIN32
using Handle=SOCKET;
constexpr Handle noSocket=INVALID_SOCKET;
void closeHandle(Handle s){closesocket(s);}
void setBlocking(Handle s,bool blocking){u_long mode=blocking?0ul:1ul;ioctlsocket(s,FIONBIO,&mode);}
void setTimeout(Handle s,int ms){const DWORD t=static_cast<DWORD>(ms);for(int o:{SO_RCVTIMEO,SO_SNDTIMEO})setsockopt(s,SOL_SOCKET,o,reinterpret_cast<const char*>(&t),sizeof(t));}
struct Library {Library(){WSADATA d{};if(WSAStartup(MAKEWORD(2,2),&d)!=0)throw std::runtime_error("Winsock unavailable");}~Library(){WSACleanup();}Library(const Library&)=delete;Library& operator=(const Library&)=delete;};
#else
using Handle=int;
constexpr Handle noSocket=-1;
void closeHandle(Handle s){close(s);}
void setBlocking(Handle s,bool blocking){const int f=fcntl(s,F_GETFL,0);fcntl(s,F_SETFL,blocking?f&~O_NONBLOCK:f|O_NONBLOCK);}
void setTimeout(Handle s,int ms){timeval t{};t.tv_sec=ms/1000;t.tv_usec=(ms%1000)*1000;for(int o:{SO_RCVTIMEO,SO_SNDTIMEO})setsockopt(s,SOL_SOCKET,o,&t,sizeof(t));}
struct Library {};
#endif
class BridgeEncoder final:public VideoEncoder {
 [[maybe_unused]] Library library;
 Handle socket_=noSocket;
 EncoderConfig config;
 std::vector<char> message;
 void put(std::uint32_t v){for(int i=0;i<4;++i)message.push_back(static_cast<char>((v>>(8*i))&255));}
 bool sendAll(const char* data,std::size_t size){
  while(size){const auto part=static_cast<int>(size<1048576?size:1048576);const auto n=send(socket_,data,part,0);if(n<=0)return false;data+=n;size-=static_cast<std::size_t>(n);}
  return true;
 }
 bool receiveAll(char* data,std::size_t size){
  while(size){const auto part=static_cast<int>(size<1048576?size:1048576);const auto n=recv(socket_,data,part,0);if(n<=0)return false;data+=n;size-=static_cast<std::size_t>(n);}
  return true;
 }
 template<std::size_t N> bool receive(std::array<std::uint32_t,N>& out){
  std::array<unsigned char,N*4> raw{};if(!receiveAll(reinterpret_cast<char*>(raw.data()),raw.size()))return false;
  for(std::size_t i=0;i<N;++i)out[i]=raw[4*i]|std::uint32_t(raw[4*i+1])<<8|std::uint32_t(raw[4*i+2])<<16|std::uint32_t(raw[4*i+3])<<24;
  return true;
 }
 // After a lost or late answer the byte stream is no longer aligned, so it cannot be reused.
 void disconnect(){if(socket_!=noSocket){closeHandle(socket_);socket_=noSocket;}}
 bool connectTo(unsigned short port){
  socket_=::socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);if(socket_==noSocket)return false;
  sockaddr_in a{};a.sin_family=AF_INET;a.sin_port=htons(port);a.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
  setBlocking(socket_,false);
  if(connect(socket_,reinterpret_cast<sockaddr*>(&a),static_cast<int>(sizeof(a)))!=0){
   fd_set ready;FD_ZERO(&ready);FD_SET(socket_,&ready);timeval limit{0,500000};
   if(select(static_cast<int>(socket_)+1,nullptr,&ready,nullptr,&limit)<=0)return false;
   int error=0;socklen_t size=sizeof(error);if(getsockopt(socket_,SOL_SOCKET,SO_ERROR,reinterpret_cast<char*>(&error),&size)!=0||error!=0)return false;
  }
  setBlocking(socket_,true);const int on=1;setsockopt(socket_,IPPROTO_TCP,TCP_NODELAY,reinterpret_cast<const char*>(&on),sizeof(on));return true;
 }
public:
 BridgeEncoder(EncoderConfig c,unsigned short port):config(c){
  std::array<std::uint32_t,1> status{};
  if(!connectTo(port)){disconnect();throw std::runtime_error("VideoToolbox helper is not running");}
  setTimeout(socket_,3000); // creating the hardware session takes longer than a frame
  for(std::uint32_t v:{0x45525650u,1u,c.width,c.height,c.kbps,c.fps})put(v);
  if(!sendAll(message.data(),message.size())||!receive(status)||status[0]!=0){disconnect();throw std::runtime_error("VideoToolbox helper refused the stream");}
  setTimeout(socket_,250);
 }
 ~BridgeEncoder() override{disconnect();}
 const char* name() const noexcept override{return "VideoToolbox hardware";}
 bool setBitrate(unsigned kbps) override{
  std::array<std::uint32_t,2> answer{};if(!validBitrate(kbps)||socket_==noSocket)return false;
  message.clear();put(2);put(kbps);
  if(!sendAll(message.data(),message.size())||!receive(answer)){disconnect();return false;}
  if(answer[0]!=0)return false;
  config.kbps=kbps;return true;
 }
 EncodeResult encode(const unsigned char* data,std::size_t size,std::int64_t timestamp,bool key,std::vector<std::byte>& out) override{
  out.clear();const auto pixels=static_cast<std::size_t>(config.width)*config.height;
  if(!data||size!=pixels*3/2||socket_==noSocket)return EncodeResult::failed;
  message.clear();const auto stamp=static_cast<std::uint64_t>(timestamp);
  put(1);put(key?1u:0u);put(static_cast<std::uint32_t>(stamp));put(static_cast<std::uint32_t>(stamp>>32));put(static_cast<std::uint32_t>(size));
  std::array<std::uint32_t,2> answer{};
  if(!sendAll(message.data(),message.size())||!sendAll(reinterpret_cast<const char*>(data),size)||!receive(answer)||answer[1]>size*2){disconnect();return EncodeResult::failed;}
  out.resize(answer[1]);
  if(!out.empty()&&!receiveAll(reinterpret_cast<char*>(out.data()),out.size())){disconnect();out.clear();return EncodeResult::failed;}
  if(answer[0]==1&&out.empty())return EncodeResult::skipped;
  if(answer[0]==0&&out.size()>4&&std::memcmp(out.data(),"\0\0\0\1",4)==0)return EncodeResult::produced;
  out.clear();return EncodeResult::failed;
 }
};
}
std::unique_ptr<VideoEncoder> createBridgeEncoder(EncoderConfig c,unsigned short port){
 if(!validStream(c.width,c.height,c.kbps,c.fps))throw std::invalid_argument("Invalid encoder configuration");
 return std::make_unique<BridgeEncoder>(c,port);
}
}
