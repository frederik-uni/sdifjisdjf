#include "../src/WorldSignals.h"
#include <cassert>
#include <limits>
#include <string_view>
int main(){using namespace worldsignals;auto m=motion({5,0,0},{10,0,0},{5,0,0},{10,0,0},.5,0);assert(m.speed==10&&m.approach==10&&m.acceleration==20);assert(motion({},{},{},{},0,0).speed==0);auto p=motion({10,0,0},{10,0,0},{5,0,0},{10,0,0},.5,0);assert(p.speed==0&&p.approach==10);
 using std::string_view;
 assert(string_view(classifyWeather(true,false,true,false))=="rain");
 assert(string_view(classifyWeather(false,true,false,true))=="snow");
 assert(string_view(classifyWeather(true,true,false,false))=="rain-snow");
 assert(string_view(classifyWeather(false,false,true,true))=="cloudy");
 assert(string_view(classifyWeather(false,false,false,true))=="clear");
 assert(classifyWeather(false,false,false,false)==nullptr);
 assert(validGameHour(0)&&validGameHour(23.999));
 assert(!validGameHour(-1)&&!validGameHour(24));
 assert(!validGameHour(std::numeric_limits<double>::quiet_NaN()));
}
