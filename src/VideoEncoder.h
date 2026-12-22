#pragma once
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>
namespace phonevideo {
struct EncoderConfig { unsigned width,height,kbps,fps; };
enum class EncodeResult { produced, skipped, failed };
class VideoEncoder {
public:
 virtual ~VideoEncoder()=default;
 virtual bool setBitrate(unsigned kbps)=0;
 virtual const char* name() const noexcept {return "unknown";}
 virtual EncodeResult encode(const unsigned char* i420, std::size_t size, std::int64_t timestampMs, bool key, std::vector<std::byte>& output)=0;
};
std::unique_ptr<VideoEncoder> createSoftwareEncoder(EncoderConfig config);
// Experimental: create, use and destroy on the same MTA thread.
std::unique_ptr<VideoEncoder> createHardwareEncoder(EncoderConfig config);
}
