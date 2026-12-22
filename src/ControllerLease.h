#pragma once
#include <chrono>
#include <string>
#include <string_view>
namespace controllerlease {
// One controller page writes at a time. An absent or expired lease blocks nobody.
class Lease {
public:
 using Clock=std::chrono::steady_clock;
 static constexpr auto duration=std::chrono::seconds(6);
 static bool validId(std::string_view id){return id.size()==16&&id.find_first_not_of("0123456789abcdef")==id.npos;}
 bool active(Clock::time_point now)const{return !owner.empty()&&now<expires;}
 // Renew or claim; takeover replaces a live owner deliberately.
 bool claim(std::string_view id,bool takeover,Clock::time_point now){
  if(!validId(id)||(active(now)&&owner!=id&&!takeover))return false;
  owner=id;expires=now+duration;return true;
 }
 bool permits(std::string_view id,Clock::time_point now)const{return !active(now)||owner==id;}
 void release(std::string_view id){if(owner==id){owner.clear();expires={};}}
private:
 std::string owner;
 Clock::time_point expires{};
};
}
