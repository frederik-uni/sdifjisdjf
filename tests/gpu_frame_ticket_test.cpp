#include "../src/GpuFrameTicket.h"
#include <cassert>
int main(){phonevideo::GpuFrameTicket t;assert(t.begin(1));assert(!t.begin(2));assert(!t.ready(1));assert(!t.recycle());assert(!t.complete(2));assert(t.complete(1));assert(t.ready(1));assert(!t.recycle());assert(t.release(1));assert(!t.ready(1));assert(t.recycle());assert(!t.begin(1));assert(t.begin(2));assert(!t.release(1));assert(t.release(2));assert(!t.recycle());assert(t.complete(2));assert(t.recycle());}
