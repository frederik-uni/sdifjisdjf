#pragma once
#include <cstdint>
namespace phonevideo {
// A slot cannot be recycled until both GPU completion and consumer release.
class GpuFrameTicket {
 std::uint64_t generation_=0;
 bool busy_=false, gpu_=false, released_=false;
public:
 bool begin(std::uint64_t generation) noexcept { if(busy_ || generation<=generation_) return false; generation_=generation; busy_=true; gpu_=released_=false; return true; }
 bool complete(std::uint64_t generation) noexcept { if(!busy_||generation!=generation_)return false; gpu_=true; return true; }
 bool release(std::uint64_t generation) noexcept { if(!busy_||generation!=generation_)return false; released_=true; return true; }
 bool ready(std::uint64_t generation) const noexcept {return busy_&&generation==generation_&&gpu_&&!released_;}
 bool recycle() noexcept {if(!busy_||!gpu_||!released_)return false;busy_=false;return true;}
};
}
