#include "../src/RuntimeHealth.h"
#include "../src/DeviceAccess.h"
#include <cassert>
#include <thread>
int main(){using namespace phonevr;RuntimeHealth h;assert(h.json().find("\"colorMapFailed\":0")!=std::string::npos);auto work=[&]{for(int i=0;i<10000;++i)h.record(HealthEvent::colorMapFailed);};std::thread a(work),b(work);a.join();b.join();assert(h.json().find("\"colorMapFailed\":20000")!=std::string::npos);using namespace deviceaccess;assert(allowed(Role::controller,"/runtime-health",false));assert(!allowed(Role::headset,"/runtime-health",false));assert(!allowed(Role::none,"/runtime-health",false));assert(!allowed(Role::controller,"/runtime-health",true));}
