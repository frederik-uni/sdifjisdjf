#pragma once
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>
namespace phonevideo {
struct EncoderConfig { unsigned width,height,kbps,fps; };
enum class EncodeResult { produced, skipped, failed };
// GPU texture shared between two Direct3D devices on one adapter. id is unique per texture,
// because Windows may reuse handle values.
struct SharedFrame { void* handle=nullptr; std::uint32_t adapterLow=0; std::int32_t adapterHigh=0; std::uint64_t id=0; };
class VideoEncoder {
public:
 virtual ~VideoEncoder()=default;
 virtual bool setBitrate(unsigned kbps)=0;
 virtual const char* name() const noexcept {return "unknown";}
 // The texture must be complete and stay unchanged until this returns.
 virtual EncodeResult encodeShared(const SharedFrame&, std::int64_t, bool, std::vector<std::byte>& output){output.clear();return EncodeResult::failed;}
 virtual EncodeResult encode(const unsigned char* i420, std::size_t size, std::int64_t timestampMs, bool key, std::vector<std::byte>& output)=0;
};
std::unique_ptr<VideoEncoder> createSoftwareEncoder(EncoderConfig config);
// Experimental: create, use and destroy on the same MTA thread.
std::unique_ptr<VideoEncoder> createHardwareEncoder(EncoderConfig config);
// Same, but reads shared textures from the frame's adapter instead of system memory.
std::unique_ptr<VideoEncoder> createSharedEncoder(EncoderConfig config,const SharedFrame& first);
}
