#pragma once
#include "StreamLimits.h"
namespace phonevideo {
inline bool validGpuNv12(unsigned w,unsigned h,unsigned samples,unsigned arraySize,unsigned mipLevels) noexcept {
 return validStream(w,h,500,10)&&samples==1&&arraySize==1&&mipLevels==1;
}
}
