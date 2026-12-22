#pragma once
#include "Color420.h"
namespace phonevideo {
inline bool validFPS(unsigned fps) noexcept { return fps>=10 && fps<=60; }
inline bool validBitrate(unsigned kbps) noexcept { return kbps>=500 && kbps<=20000; }
inline bool validStream(unsigned w,unsigned h,unsigned kbps,unsigned fps) noexcept {
 return valid420(w,h) && w<=4096 && h<=2048 && validFPS(fps) && validBitrate(kbps);
}
}
