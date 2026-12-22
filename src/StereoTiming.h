#pragma once
#include <chrono>
namespace stereotiming {
// Return the older eye to discard, or -1 when the pair is acceptable.
template<class Time> int discard(Time left, Time right, Time now) {
    constexpr auto limit=std::chrono::milliseconds(100);
    if(left>now || now-left>limit) return 0;
    if(right>now || now-right>limit) return 1;
    if(left<right && right-left>limit) return 0;
    if(right<left && left-right>limit) return 1;
    return -1;
}
}
