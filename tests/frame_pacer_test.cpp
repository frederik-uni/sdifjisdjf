#include "../src/FramePacer.h"
#include <cassert>
using namespace std::chrono_literals;
int main(){
 phonevr::FramePacer p;
 auto t=phonevr::FramePacer::Clock::time_point{};
 assert(p.next(t)==t);
 assert(p.next(t+2ms)==t+phonevr::FramePacer::period);
 auto late=t+100ms;
 assert(p.next(late)==late);
 assert(p.next(late+1ms)==late+phonevr::FramePacer::period);
}
