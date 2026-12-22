#pragma once
#include <string>
#include <vector>
namespace phonevideo {
std::string offer(unsigned w,unsigned h,unsigned bitrate,unsigned fps);
bool answer(const std::string& sdp);
struct FrameResult { bool sent=false; unsigned rtpTimestamp=0; double processingMs=0; };
FrameResult frame(const std::vector<unsigned char>& bgra,unsigned w,unsigned h);
FrameResult frameI420(const std::vector<unsigned char>& i420,unsigned w,unsigned h);
void sendMetadata(const std::string& json) noexcept;
bool setFPS(unsigned fps);
bool setBitrate(unsigned kbps);
// Applies to sessions started afterwards; environment variables still enable these too.
void configure(bool hardware,bool adaptive) noexcept;
// Call with the same external serialization as frame() and stop().
std::string activeEncoder();
unsigned activeBitrate();
void stop();
}
