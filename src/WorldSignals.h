#pragma once
#include <cmath>
#include <algorithm>
#include <array>
#include <string>
#include <cstdint>
#include "CameraMath.h"
namespace worldsignals {
inline const char* classifyWeather(bool raining,bool snowing,bool cloudy,bool pleasant){
 if(raining&&snowing)return "rain-snow";
 if(raining)return "rain";
 if(snowing)return "snow";
 if(cloudy)return "cloudy";
 if(pleasant)return "clear";
 return nullptr;
}
inline bool validGameHour(double hour){return std::isfinite(hour)&&hour>=0&&hour<24;}
struct Vec { double x{},y{},z{}; };
inline Vec sub(Vec a,Vec b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
inline double length(Vec a){return std::hypot(a.x,a.y,a.z);}
inline double resourceFraction(double current,double base){if(!std::isfinite(current)||!std::isfinite(base)||base<=0)return -1;return std::clamp(current/base,0.0,1.0);}
inline double encounterRisk(Vec relative,Vec velocity){
 double vv=velocity.x*velocity.x+velocity.y*velocity.y+velocity.z*velocity.z;
 double dot=relative.x*velocity.x+relative.y*velocity.y+relative.z*velocity.z;
 if(!std::isfinite(vv)||!std::isfinite(dot)||vv<1||dot>=0)return 0;
 double t=-dot/vv;if(t>2)return 0;
 double miss=length({relative.x+t*velocity.x,relative.y+t*velocity.y,relative.z+t*velocity.z});
 return std::isfinite(miss)?std::clamp(1-miss/180,0.0,1.0)*std::clamp(1-t/2,0.0,1.0):0;
}
inline double facingPlayer(Vec relative,double yaw){
 double d=std::hypot(relative.x,relative.y);
 if(!std::isfinite(d)||!std::isfinite(yaw)||d<1)return -1;
 return std::clamp((-relative.x*std::sin(yaw)-relative.y*std::cos(yaw))/d,-1.0,1.0);
}
struct Motion {double speed{}, approach{}, acceleration{};};
inline Motion motion(Vec now,Vec old,Vec relative,Vec oldRelative,double dt,double oldSpeed){
 if(dt<.05||dt>1.0)return {};
 double speed=length(sub(now,old))/dt;
 if(!std::isfinite(speed)||speed>10000)return {};
 return {speed,(length(oldRelative)-length(relative))/dt,(speed-oldSpeed)/dt};
}
// Ground material family from Havok material ids (RE::MATERIAL_ID); nullptr when unknown.
inline const char* materialFamily(std::uint32_t id){
 switch(id){
  case 398949039u:case 1560365355u:return "snow";
  case 873356572u:case 2431524493u:return "ice";
  case 131151687u:case 899511101u:case 1550912982u:case 1570821952u:case 1885326971u:case 1886078335u:case 2892392795u:case 3741512247u:case 4283869410u:return "stone";
  case 428587608u:return "gravel";
  case 1486385281u:case 3106094762u:return "dirt";
  case 1848600814u:return "grass";
  case 2168343821u:case 534864873u:return "sand";
  case 365420259u:case 500811281u:case 1461712277u:case 1803571212u:case 3070783559u:return "wood";
  case 346811165u:case 1288358971u:case 2229413539u:return "metal";
  case 1024582599u:case 3764646153u:return "water";
  default:return nullptr;
 }
}
// Vanilla trap meshes live under meshes\traps; mods commonly keep the convention.
inline bool trapModel(const char* path){
 if(!path)return false;
 std::string s(path);for(auto& c:s){if(c>='A'&&c<='Z')c=char(c+32);if(c=='/')c='\\';}
 return s.rfind("traps\\",0)==0||s.find("\\traps\\")!=s.npos;
}
// Cosine between a light's emission direction and the direction from the light to the player.
// 1 points straight at the player; -2 means unknown.
inline double emissionAim(Vec emission,Vec lightFromPlayer){
 const double a=length(emission),b=length(lightFromPlayer);
 if(!std::isfinite(a)||!std::isfinite(b)||a<.5||a>2||b<1)return -2;
 return std::clamp(-(emission.x*lightFromPlayer.x+emission.y*lightFromPlayer.y+emission.z*lightFromPlayer.z)/(a*b),-1.0,1.0);
}
// World vector in the player's frame: right, forward, up.
inline Vec playerFrame(Vec v,double yaw){return {v.x*std::cos(yaw)-v.y*std::sin(yaw),v.x*std::sin(yaw)+v.y*std::cos(yaw),v.z};}
void publishProjection(bool right, const std::array<float,16>& matrix, float nearPlane, float farPlane, const cameramath::Camera& camera);
cameramath::Camera captureCamera(bool right);
// Subscribe to engine action events once game data is loaded.
void install();
// Request the costlier signals (detection, traps, materials) for the next second.
void requestDetail(bool enabled);
std::array<float,2> capturePlanes(bool right);
std::string projectionPlanes();
std::string projectionSnapshot();
struct Approach {double time{-1}, miss{-1}, risk{};};
inline Approach projectileApproach(Vec r,Vec v){
 double vv=v.x*v.x+v.y*v.y+v.z*v.z,dot=r.x*v.x+r.y*v.y+r.z*v.z;
 if(!std::isfinite(vv)||!std::isfinite(dot)||vv<1||dot>=0)return {};
 double t=-dot/vv;if(t>2)return {};
 double miss=length({r.x+t*v.x,r.y+t*v.y,r.z+t*v.z});
 if(!std::isfinite(miss))return {};
 return {t,miss,std::clamp(1-miss/180,0.0,1.0)*std::clamp(1-t/2,0.0,1.0)};
}
void request(bool lights=false,bool projectiles=false);
std::string snapshot();
}
