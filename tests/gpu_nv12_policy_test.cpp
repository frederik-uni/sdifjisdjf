#include "../src/GpuNv12Policy.h"
#include <cassert>
int main(){using phonevideo::validGpuNv12;assert(validGpuNv12(1920,1080,1,1,1));assert(validGpuNv12(4096,2048,1,1,1));assert(!validGpuNv12(0,1080,1,1,1));assert(!validGpuNv12(1921,1080,1,1,1));assert(!validGpuNv12(4098,2048,1,1,1));assert(!validGpuNv12(1920,1080,4,1,1));assert(!validGpuNv12(1920,1080,1,2,1));assert(!validGpuNv12(1920,1080,1,1,2));}
