#include "../src/StreamLimits.h"
#include <cassert>
#include <limits>
int main(){using namespace phonevideo;
 assert(validStream(4096,2048,20000,60)); assert(validStream(128,64,500,10));
 for(unsigned v:{0u,1u,9u,61u,std::numeric_limits<unsigned>::max()}) assert(!validFPS(v));
 for(unsigned v:{0u,499u,20001u,std::numeric_limits<unsigned>::max()}) assert(!validBitrate(v));
 assert(!validStream(4098,2048,500,30)); assert(!validStream(128,2050,500,30)); assert(!validStream(127,64,500,30));
}
