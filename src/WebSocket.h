#pragma once
// Minimal RFC 6455 server framing: single-frame messages only, bounded input.
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
namespace websocket {
inline std::array<std::uint8_t,20> sha1(std::string_view in){
 std::uint32_t h[5]={0x67452301,0xEFCDAB89,0x98BADCFE,0x10325476,0xC3D2E1F0};
 std::string m(in);const std::uint64_t bits=std::uint64_t(in.size())*8;
 m+='\x80';while(m.size()%64!=56)m+='\0';
 for(int i=7;i>=0;--i)m+=static_cast<char>(bits>>(i*8)&255);
 auto rol=[](std::uint32_t v,int n){return v<<n|v>>(32-n);};
 for(std::size_t o=0;o<m.size();o+=64){
  std::uint32_t w[80];
  for(int i=0;i<16;++i){w[i]=0;for(int j=0;j<4;++j)w[i]=w[i]<<8|static_cast<std::uint8_t>(m[o+i*4+j]);}
  for(int i=16;i<80;++i)w[i]=rol(w[i-3]^w[i-8]^w[i-14]^w[i-16],1);
  auto a=h[0],b=h[1],c=h[2],d=h[3],e=h[4];
  for(int i=0;i<80;++i){
   std::uint32_t f,k;
   if(i<20){f=(b&c)|(~b&d);k=0x5A827999;}else if(i<40){f=b^c^d;k=0x6ED9EBA1;}
   else if(i<60){f=(b&c)|(b&d)|(c&d);k=0x8F1BBCDC;}else{f=b^c^d;k=0xCA62C1D6;}
   const auto t=rol(a,5)+f+e+k+w[i];e=d;d=c;c=rol(b,30);b=a;a=t;
  }
  h[0]+=a;h[1]+=b;h[2]+=c;h[3]+=d;h[4]+=e;
 }
 std::array<std::uint8_t,20> out{};
 for(int i=0;i<20;++i)out[i]=static_cast<std::uint8_t>(h[i/4]>>(24-8*(i%4)));
 return out;
}
inline std::string acceptKey(std::string_view key){
 const auto d=sha1(std::string(key)+"258EAFA5-E914-47DA-95CA-C5AB0DC85B11");
 constexpr char t[]="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
 std::string out;
 for(int i=0;i<20;i+=3){
  const std::uint32_t v=d[i]<<16|(i+1<20?d[i+1]<<8:0)|(i+2<20?d[i+2]:0);
  out+=t[v>>18&63];out+=t[v>>12&63];out+=i+1<20?t[v>>6&63]:'=';out+=i+2<20?t[v&63]:'=';
 }
 return out;
}
// Case-insensitive header lookup within a complete HTTP request head.
inline std::string header(std::string_view request,std::string_view name){
 auto low=[](char c){return c>='A'&&c<='Z'?char(c+32):c;};
 for(auto p=request.find("\r\n");p!=request.npos;p=request.find("\r\n",p+2)){
  auto line=request.substr(p+2);line=line.substr(0,line.find("\r\n"));
  if(line.size()<=name.size()||line[name.size()]!=':')continue;
  bool same=true;for(std::size_t i=0;i<name.size();++i)same=same&&low(line[i])==low(name[i]);
  if(!same)continue;
  line.remove_prefix(name.size()+1);
  while(!line.empty()&&line.front()==' ')line.remove_prefix(1);
  while(!line.empty()&&line.back()==' ')line.remove_suffix(1);
  return std::string(line);
 }
 return {};
}
enum class Opcode:std::uint8_t {text=1,binary=2,close=8,ping=9,pong=10};
inline std::string frame(Opcode op,std::string_view payload){
 std::string out;out+=static_cast<char>(0x80|static_cast<unsigned>(op));
 const auto n=payload.size();
 if(n<126)out+=static_cast<char>(n);
 else if(n<65536){out+=char(126);out+=static_cast<char>(n>>8);out+=static_cast<char>(n&255);}
 else{out+=char(127);for(int i=7;i>=0;--i)out+=static_cast<char>(std::uint64_t(n)>>(i*8)&255);}
 out+=payload;return out;
}
enum class Parse {incomplete,message,invalid};
struct Message {Opcode opcode{};std::string payload;};
// Consume one client frame. Unmasked, fragmented, reserved or oversized frames are invalid.
inline Parse parse(std::string& buffer,Message& out,std::size_t limit=1024){
 if(buffer.size()<2)return Parse::incomplete;
 const auto b0=static_cast<std::uint8_t>(buffer[0]),b1=static_cast<std::uint8_t>(buffer[1]);
 const unsigned op=b0&15;
 if((b0&0xF0)!=0x80||!(b1&0x80)||(op!=1&&op!=2&&op!=8&&op!=9&&op!=10))return Parse::invalid;
 std::size_t n=b1&127,head=2;
 if(n==127||(op>=8&&n>125))return Parse::invalid;
 if(n==126){if(buffer.size()<4)return Parse::incomplete;n=static_cast<std::uint8_t>(buffer[2])<<8|static_cast<std::uint8_t>(buffer[3]);head=4;}
 if(n>limit)return Parse::invalid;
 if(buffer.size()<head+4+n)return Parse::incomplete;
 out.opcode=static_cast<Opcode>(op);out.payload.resize(n);
 for(std::size_t i=0;i<n;++i)out.payload[i]=static_cast<char>(buffer[head+4+i]^buffer[head+(i&3)]);
 buffer.erase(0,head+4+n);return Parse::message;
}
}
