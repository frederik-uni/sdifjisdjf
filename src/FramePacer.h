#pragma once
#include <chrono>
namespace phonevr {
// Pace outer draw cycles, not individual eyes. Never catch up in bursts.
class FramePacer {
public:
    using Clock = std::chrono::steady_clock;
    static constexpr auto period = std::chrono::microseconds(16667);
    Clock::time_point next(Clock::time_point now) noexcept {
        if (!initialized || deadline < now) deadline = now;
        auto result = deadline;
        deadline += period;
        initialized = true;
        return result;
    }
    void reset() noexcept { initialized = false; deadline = {}; }
private:
    bool initialized = false;
    Clock::time_point deadline{};
};
}
