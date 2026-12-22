#include "../src/VideoEncoder.h"
#include <cassert>
#include <stdexcept>
int main(){
 using namespace phonevideo;
 bool rejected=false;try{createSoftwareEncoder({63,64,1000,30});}catch(const std::invalid_argument&){rejected=true;}assert(rejected);
 auto encoder=createSoftwareEncoder({64,64,1000,30});
 std::vector<unsigned char> frame(64*64*3/2,128);std::vector<std::byte> output{std::byte{1}};
 assert(encoder->encode(nullptr,0,0,true,output)==EncodeResult::failed&&output.empty());
 assert(!encoder->setBitrate(0));assert(encoder->setBitrate(1500));
 assert(encoder->encode(frame.data(),frame.size(),0,true,output)==EncodeResult::produced);
 assert(output.size()>4);assert(output[0]==std::byte{0}&&output[1]==std::byte{0});
}
