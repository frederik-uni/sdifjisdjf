#pragma once
#include <atomic>
#include <array>
#include <cstdint>
#include <string>
namespace phonevr {
enum class HealthEvent { captureBusy, surfaceUnavailable, incompatibleSurface, colorMapBusy, colorMapFailed, depthMapBusy, depthMapFailed, invalidMapping, stagingFailed, ringFull, encoderNotSent, encoderException, jpegFailed, listenerFailed, clientException, captureException, count };
class RuntimeHealth {
    static constexpr std::array names{"captureBusy","surfaceUnavailable","incompatibleSurface","colorMapBusy","colorMapFailed","depthMapBusy","depthMapFailed","invalidMapping","stagingFailed","ringFull","encoderNotSent","encoderException","jpegFailed","listenerFailed","clientException","captureException"};
    std::array<std::atomic<std::uint64_t>,static_cast<unsigned>(HealthEvent::count)> counters{};
public:
    void record(HealthEvent e) noexcept { counters[static_cast<unsigned>(e)].fetch_add(1,std::memory_order_relaxed); }
    std::string json() const { std::string out="{"; for(unsigned i=0;i<names.size();++i){if(i)out+=',';out+='"';out+=names[i];out+="\":";out+=std::to_string(counters[i].load(std::memory_order_relaxed));}return out+"}"; }
};
inline RuntimeHealth& runtimeHealth(){static auto* health=new RuntimeHealth;return *health;}
}
