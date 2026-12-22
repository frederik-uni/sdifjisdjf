#undef NDEBUG
#include "../src/CameraMath.h"
#include "../src/ControllerLease.h"
#include "../src/WebSocket.h"
#include "../src/StereoI420.h"
#include <cassert>
#include <iostream>
using namespace std::chrono_literals;
static std::string masked(unsigned op,const std::string& s){
 std::string f;f+=char(0x80|op);if(s.size()<126)f+=char(0x80|s.size());else{f+=char(0x80|126);f+=char(s.size()>>8);f+=char(s.size()&255);}
 const char m[4]={1,2,3,4};f.append(m,4);for(std::size_t i=0;i<s.size();++i)f+=char(s[i]^m[i&3]);return f;
}
int main(){
 using namespace cameramath;
 // Camera at (100,200,300) turned 90 degrees: world +X is forward.
 Matrix v{0,0,1,0, 0,1,0,0, -1,0,0,0, 0,0,0,1};
 assert(cameraRelative(v));
 auto m=anchored(v,{100,200,300});
 auto apply=[&](float x,float y,float z){std::array<float,3> o{};for(int j=0;j<3;++j)o[j]=x*m[j]+y*m[4+j]+z*m[8+j]+m[12+j];return o;};
 assert((apply(100,200,300)==std::array<float,3>{0,0,0}));
 assert((apply(110,200,300)==std::array<float,3>{0,0,10}));
 v[12]=-3; // eye offset: camera moved +3 along view X
 auto c=fromView(v,{100,200,300},{-1,1,-1,1});assert(c.valid);
 m=anchored(v,{100,200,300});assert((apply(c.origin[0],c.origin[1],c.origin[2])==std::array<float,3>{0,0,0}));
 assert(!fromView(v,{0,0,0},{1,-1,-1,1}).valid);v[0]=5;assert(!fromView(v,{0,0,0},{-1,1,-1,1}).valid);

 controllerlease::Lease lease;controllerlease::Lease::Clock::time_point t{100s};
 const std::string a="0123456789abcdef",b="fedcba9876543210";
 assert(lease.permits("",t)&&!lease.claim("bad",false,t)&&lease.claim(a,false,t));
 assert(lease.permits(a,t)&&!lease.permits(b,t)&&!lease.permits("",t)&&!lease.claim(b,false,t));
 assert(lease.claim(b,true,t)&&!lease.permits(a,t));assert(lease.permits(a,t+6s));
 lease.release(a);assert(!lease.permits(a,t));lease.release(b);assert(lease.permits(a,t));

 using namespace websocket;
 assert(acceptKey("dGhlIHNhbXBsZSBub25jZQ==")=="s3pPLMBiTxaQ9kYGzzhZRbK+xOo="); // RFC 6455 example
 assert(header("GET / HTTP/1.1\r\nHost: x\r\nsec-websocket-KEY:  abc \r\n\r\n","Sec-WebSocket-Key")=="abc");
 assert(header("GET / HTTP/1.1\r\nHost: x\r\n\r\n","Upgrade").empty());
 Message msg;std::string buf=masked(1,"P 1 2 3")+masked(9,"");
 std::string part=buf.substr(0,5);assert(parse(part,msg)==Parse::incomplete);
 assert(parse(buf,msg)==Parse::message&&msg.payload=="P 1 2 3"&&msg.opcode==Opcode::text);
 assert(parse(buf,msg)==Parse::message&&msg.opcode==Opcode::ping&&buf.empty());
 buf=masked(1,std::string(500,'x'));assert(parse(buf,msg)==Parse::message&&msg.payload.size()==500);
 buf=masked(1,std::string(1025,'x'));assert(parse(buf,msg)==Parse::invalid);
 buf="\x81\x01x";assert(parse(buf,msg)==Parse::invalid); // unmasked
 buf=masked(1,"x");buf[0]=0x01;assert(parse(buf,msg)==Parse::invalid); // fragmented
 assert(frame(Opcode::text,"hi")=="\x81\x02hi");
 assert(frame(Opcode::binary,std::string(300,'a')).size()==304&&frame(Opcode::binary,std::string(70000,'a')).size()==70010);

 using namespace phonevideo;
 // 4x2 eyes: distinct luma and chroma per eye.
 std::vector<unsigned char> l{1,2,3,4,5,6,7,8,20,30,21,31},r{11,12,13,14,15,16,17,18,40,50,41,51},out,bgra;
 assert(stereoI420(l,r,4,2,out));
 assert((out==std::vector<unsigned char>{1,2,3,4,11,12,13,14,5,6,7,8,15,16,17,18,20,21,40,41,30,31,50,51}));
 l.pop_back();assert(!stereoI420(l,r,4,2,out));
 std::vector<unsigned char> src;for(int i=0;i<8;++i)src.insert(src.end(),{200,100,50,255});
 assert(convert420(src,4,2,out)&&i420ToBgra(out,4,2,bgra));
 for(int i=0;i<4;++i)assert(std::abs(int(bgra[i])-int(src[i]))<=3);
 std::cout<<"v126 portable tests passed\n";
}
