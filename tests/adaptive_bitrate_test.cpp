#include "../src/AdaptiveBitrate.h"
#include <cassert>
#include <limits>
int main(){phonevideo::AdaptiveBitrate a;a.reset(4000);unsigned n=0;for(int i=0;i<60;++i)n=a.observe(40,30);assert(n==3200);a.applied(n);for(int i=0;i<60;++i)n=a.observe(1,30);assert(n==3360);a.applied(n);for(int j=0;j<30;++j){for(int i=0;i<60;++i)n=a.observe(50,30);a.applied(n);}assert(n==500);assert(a.observe(std::numeric_limits<double>::quiet_NaN(),30)==500);a.reset(600);for(int i=0;i<60;++i)n=a.observe(1,30);assert(n==600);}
