#include "WorldSignals.h"
#include <atomic>
#include <chrono>
#include <mutex>
#include <unordered_map>
#include <sstream>
#include <locale>
#include <algorithm>
#include <array>
#include <utility>
#include <vector>
namespace worldsignals {
namespace {
using Clock=std::chrono::steady_clock;
std::atomic<bool> pending=false;
std::mutex lock;
constexpr auto emptySnapshot="{\"actors\":[],\"weather\":null,\"gameHour\":null}";
std::atomic<long long> detailUntil{0};
long long clockMs(){return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count();}
bool detailed(){return clockMs()<detailUntil.load();}
std::string data=emptySnapshot;
Clock::time_point published{};
struct Previous {Vec position,relative;double speed;Clock::time_point time; Vec velocity{}; bool tracked=false;};
std::unordered_map<unsigned,Previous> previous;
unsigned sequence=0;
struct Projection {std::array<float,16> matrix{}; Clock::time_point time{}; float nearPlane{},farPlane{}; cameramath::Camera camera{};};
std::mutex projectionLock;
Projection projections[2];
// Unknown or invalid actor values are encoded as -1, never as depleted.
double resource(RE::Actor& actor, RE::ActorValue value){
 double current=actor.GetActorValue(value), base=actor.GetPermanentActorValue(value);
 return resourceFraction(current,base);
}
const char* weatherKind(RE::PlayerCharacter* player){
 const auto* cell=player?player->GetParentCell():nullptr;
 if(!cell||cell->IsInteriorCell())return nullptr;
 const auto* sky=RE::Sky::GetSingleton();
 if(!sky||!sky->currentWeather||!std::isfinite(sky->currentWeatherPct)||sky->currentWeatherPct<0||sky->currentWeatherPct>1)return nullptr;
 using Flag=RE::TESWeather::WeatherDataFlag;
 const auto* dominant=sky->lastWeather&&sky->currentWeatherPct<.5f?sky->lastWeather:sky->currentWeather;
 const auto flags=dominant->data.flags;
 return classifyWeather(sky->IsRaining(),sky->IsSnowing(),flags.any(Flag::kCloudy),flags.any(Flag::kPleasant));
}
std::unordered_map<unsigned,Previous> previousProjectiles;
const char* creatureKind(RE::Actor& actor){
 constexpr std::array<std::pair<const char*,const char*>,7> kinds{{{"ActorTypeDragon","dragon"},{"ActorTypeUndead","undead"},{"ActorTypeDwarven","construct"},{"ActorTypeDaedra","daedra"},{"ActorTypeAnimal","animal"},{"ActorTypeCreature","creature"},{"ActorTypeNPC","person"}}};
 for(const auto& [keyword,kind]:kinds)if(actor.HasKeywordString(keyword))return kind;
 return "unknown";
}
const char* locomotionState(RE::Actor& actor){
 const auto* state=actor.AsActorState();if(!state)return "unknown";
 const auto& bits=state->actorState1;
 if(bits.flyState!=RE::FLY_STATE::kNone)return "fly";
 if(bits.sitSleepState==RE::SIT_SLEEP_STATE::kIsSleeping)return "sleep";
 if(bits.sitSleepState!=RE::SIT_SLEEP_STATE::kNormal)return "sit";
 if(bits.swimming)return "swim";
 if(bits.sprinting)return "sprint";
 if(bits.sneaking)return "sneak";
 if(!(bits.movingBack||bits.movingForward||bits.movingLeft||bits.movingRight))return "still";
 return bits.running?"run":"walk";
}
struct SoundEvent {Vec position;const char* kind;unsigned actor;Clock::time_point at;};
std::mutex soundLock;
std::vector<SoundEvent> sounds;
const char* soundKind(SKSE::ActionEvent::Type type){
 using Type=SKSE::ActionEvent::Type;
 switch(type){
  case Type::kWeaponSwing:return "swing";
  case Type::kSpellCast:case Type::kSpellFire:return "spell";
  case Type::kVoiceCast:case Type::kVoiceFire:return "voice";
  case Type::kBowDraw:case Type::kBowRelease:return "bow";
  default:return "gear";
 }
}
class ActionSink final:public RE::BSTEventSink<SKSE::ActionEvent>{
public:
 RE::BSEventNotifyControl ProcessEvent(const SKSE::ActionEvent* event,RE::BSTEventSource<SKSE::ActionEvent>*) override{
  if(event&&event->actor&&!event->actor->IsPlayerRef()&&detailed())try{
   const auto pos=event->actor->GetPosition();std::lock_guard guard(soundLock);
   if(sounds.size()>=32)sounds.erase(sounds.begin());
   sounds.push_back({{pos.x,pos.y,pos.z},soundKind(event->type.get()),event->actor->GetFormID(),Clock::now()});
  }catch(...){}
  return RE::BSEventNotifyControl::kContinue;
 }
};
// Emission direction of a placed spotlight: the first column of its world rotation, as for
// NiDirectionalLight. The axis for spotlights still needs checking in the game.
Vec spotDirection(const RE::TESObjectREFR& ref){
 const auto* extra=ref.extraList.GetByType<RE::ExtraLight>();
 const auto* light=extra&&extra->lightData?extra->lightData->light.get():nullptr;
 if(!light)return {};
 const auto& m=light->world.rotate.entry;return {m[0][0],m[1][0],m[2][0]};
}
// Unit vector toward the sun in the player's frame; zero when there is none.
Vec sunDirection(RE::PlayerCharacter& player){
 const auto* cell=player.GetParentCell();const auto* sky=RE::Sky::GetSingleton();
 if(!cell||cell->IsInteriorCell()||!sky||!sky->sun||!sky->sun->light)return {};
 const auto& d=sky->sun->light->GetWorldDirection();const double n=length({d.x,d.y,d.z});
 if(!std::isfinite(n)||n<.5)return {};
 return playerFrame({-d.x/n,-d.y/n,-d.z/n},player.GetAngleZ());
}
// Shared player-relative placement fields for non-actor signals.
void place(std::ostream& out,Vec v,Vec r,double yaw){
 out<<"\"x\":"<<v.x<<",\"y\":"<<v.y<<",\"z\":"<<v.z<<",\"right\":"<<r.x*std::cos(yaw)-r.y*std::sin(yaw)<<",\"forward\":"<<r.x*std::sin(yaw)+r.y*std::cos(yaw)<<",\"distance\":"<<length(r)<<",\"speed\":0,\"approach\":0,\"acceleration\":0";
}
void sampleDetail(std::ostream& out,RE::PlayerCharacter* player){
 out<<",\"sounds\":[";
 const bool ready=player&&player->GetParentCell()&&detailed();
 const auto now=Clock::now();
 Vec origin{};double yaw=0;
 if(ready){const auto p=player->GetPosition();origin={p.x,p.y,p.z};yaw=player->GetAngleZ();}
 if(ready&&std::isfinite(yaw)){
  std::lock_guard guard(soundLock);unsigned count=0;
  std::erase_if(sounds,[&](const auto& s){return now-s.at>std::chrono::milliseconds(2500);});
  for(const auto& s:sounds){auto r=sub(s.position,origin);if(!std::isfinite(length(r))||length(r)>4096)continue;
   if(count++)out<<',';out<<"{\"sound\":\""<<s.kind<<"\",\"id\":"<<s.actor<<",\"ageMs\":"<<std::chrono::duration_cast<std::chrono::milliseconds>(now-s.at).count()<<',';place(out,s.position,r,yaw);out<<'}';}
 }
 out<<"],\"traps\":[";
 if(auto* tes=RE::TES::GetSingleton();ready&&tes&&std::isfinite(yaw)){
  unsigned count=0,visited=0;
  tes->ForEachReferenceInRange(player,2048.f,[&](RE::TESObjectREFR* ref){
   using Result=RE::BSContainer::ForEachResult;
   if(++visited>8192||count>=64)return Result::kStop;
   if(!ref||!ref->Get3D())return Result::kContinue;
   const bool hazard=ref->Is(RE::FormType::PlacedHazard);
   auto* base=ref->GetBaseObject();
   if(!hazard){
    if(!base||!(base->Is(RE::FormType::Activator)||base->Is(RE::FormType::MovableStatic)))return Result::kContinue;
    const auto* model=skyrim_cast<RE::TESModel*>(base);
    if(!model||!trapModel(model->GetModel()))return Result::kContinue;
   }
   const auto pos=ref->GetPosition();Vec v{pos.x,pos.y,pos.z},r=sub(v,origin);
   if(!std::isfinite(length(r)))return Result::kContinue;
   if(count++)out<<',';
   out<<"{\"trap\":\""<<(hazard?"hazard":"trap")<<"\",\"id\":"<<ref->GetFormID()<<',';place(out,v,r,yaw);out<<'}';
   return Result::kContinue;
  });
 }
 out<<"],\"material\":";
 const char* material=nullptr;
 if(ready&&!player->GetParentCell()->IsInteriorCell()){
  if(player->IsInWater())material="water";
  else if(const auto* tes=RE::TES::GetSingleton())material=materialFamily(static_cast<std::uint32_t>(tes->GetLandMaterialType(player->GetPosition())));
 }
 if(material)out<<'"'<<material<<'"';else out<<"null";
 out<<",\"sun\":";
 const Vec sun=ready&&std::isfinite(yaw)?sunDirection(*player):Vec{};
 if(length(sun)>.5)out<<'['<<sun.x<<','<<sun.y<<','<<sun.z<<']';else out<<"null";
 if(ready&&std::isfinite(yaw))out<<",\"player\":["<<origin.x<<','<<origin.y<<','<<origin.z<<','<<yaw<<']';
 out<<",\"interior\":";
 if(player&&player->GetParentCell())out<<(player->GetParentCell()->IsInteriorCell()?"true":"false");else out<<"null";
 out<<",\"playerCombat\":"<<(player&&player->IsInCombat()?"true":"false");
}
void sample(bool lights,bool projectiles){
 auto now=Clock::now(); auto player=RE::PlayerCharacter::GetSingleton(); auto lists=RE::ProcessLists::GetSingleton();
 std::ostringstream out;out.imbue(std::locale::classic());out<<"{\"sequence\":"<<++sequence<<",\"actors\":[";
 std::unordered_map<unsigned,Previous> next;
 if(player&&lists&&player->GetParentCell()){
  auto p=player->GetPosition(); Vec origin{p.x,p.y,p.z}; double yaw=player->GetAngleZ();
  unsigned count=0;
  for(auto& handle:lists->highActorHandles){
   auto actor=handle.get(); if(!actor||actor.get()==player||actor->IsDead()||!actor->GetParentCell()||actor->GetParentCell()->IsInteriorCell()!=player->GetParentCell()->IsInteriorCell()|| (player->GetParentCell()->IsInteriorCell() && actor->GetParentCell()!=player->GetParentCell())||actor->GetWorldspace()!=player->GetWorldspace())continue;
   auto pos=actor->GetPosition();Vec v{pos.x,pos.y,pos.z},r=sub(v,origin);double distance=length(r);
   if(!std::isfinite(distance)||distance>4096||!std::isfinite(yaw))continue;
   auto id=actor->GetFormID(); Motion m{};Vec velocity{},relativeVelocity{};bool tracked=false;
   if(auto it=previous.find(id);it!=previous.end()) {double dt=std::chrono::duration<double>(now-it->second.time).count();tracked=dt>=.05&&dt<=1&&length(sub(v,it->second.position))/dt<=10000;if(tracked){m=motion(v,it->second.position,r,it->second.relative,dt,it->second.speed);auto delta=sub(v,it->second.position);velocity={delta.x/dt,delta.y/dt,delta.z/dt};auto rd=sub(r,it->second.relative);relativeVelocity={rd.x/dt,rd.y/dt,rd.z/dt};}}
   double turn=-1; bool gaitKnown=false;
   if(auto it=previous.find(id);tracked&&it!=previous.end()&&it->second.tracked){
    auto old=it->second.velocity; double a=std::hypot(old.x,old.y),b=std::hypot(velocity.x,velocity.y);
    if(a>20&&b>20){turn=std::acos(std::clamp((old.x*velocity.x+old.y*velocity.y)/(a*b),-1.0,1.0));gaitKnown=true;}
   }
   next[id]={v,r,m.speed,now,velocity,tracked};
   double facing=facingPlayer(r,actor->GetAngleZ());
   auto race=actor->GetRace(); unsigned raceId=race?race->GetFormID():0;
   bool attacking=false;bool attackKnown=actor->GetGraphVariableBool(RE::BSFixedString("IsAttacking"),attacking);
   bool casting=false;bool castKnown=actor->GetGraphVariableBool(RE::BSFixedString("IsCasting"),casting);
   if(count++)out<<',';
   out<<"{\"x\":"<<v.x<<",\"y\":"<<v.y<<",\"z\":"<<v.z<<",\"vx\":"<<velocity.x<<",\"vy\":"<<velocity.y<<",\"vz\":"<<velocity.z<<",\"id\":"<<id<<",\"facing\":"<<facing<<",\"raceId\":"<<raceId<<",\"turn\":"<<(gaitKnown?turn:-1)<<",\"right\":"<<r.x*std::cos(yaw)-r.y*std::sin(yaw)<<",\"forward\":"<<r.x*std::sin(yaw)+r.y*std::cos(yaw)<<",\"distance\":"<<distance<<",\"speed\":"<<m.speed<<",\"approach\":"<<m.approach<<",\"acceleration\":"<<m.acceleration<<",\"tracked\":"<<(tracked?"true":"false")<<",\"combat\":"<<(actor->IsInCombat()?"true":"false")<<",\"hostile\":"<<(actor->IsHostileToActor(player)?"true":"false")<<",\"attack\":"<<(attackKnown?(attacking?1:0):-1)<<",\"casting\":"<<(castKnown?(casting?1:0):-1)<<",\"encounter\":"<<(tracked?encounterRisk(r,relativeVelocity):0)<<",\"health\":"<<resource(*actor,RE::ActorValue::kHealth)<<",\"stamina\":"<<resource(*actor,RE::ActorValue::kStamina)<<",\"magicka\":"<<resource(*actor,RE::ActorValue::kMagicka);
   if(detailed()){
    const auto target=actor->GetActorRuntimeData().currentCombatTarget.get();
    out<<",\"state\":\""<<locomotionState(*actor)<<"\",\"kind\":\""<<creatureKind(*actor)<<"\",\"targetsPlayer\":"<<(target.get()==player?"true":"false");
    const auto low=actor->GetBoundMin(),high=actor->GetBoundMax();const double radius=std::max({std::abs(low.x),std::abs(high.x),std::abs(low.y),std::abs(high.y)}),height=actor->GetHeight();
    if(std::isfinite(radius)&&radius>0&&radius<2000&&std::isfinite(height)&&height>0&&height<4000)out<<",\"radius\":"<<radius<<",\"height\":"<<height;
    // Detection may trace line of sight; bound it to the first sixteen actors.
    if(count<=16)out<<",\"detection\":"<<actor->RequestDetectionLevel(player);
   }
   out<<'}';
   if(count>=64)break;
  }
 }
 previous=std::move(next);out<<"],\"lights\":[";
 if(lights&&player&&player->GetParentCell()){
  auto p=player->GetPosition();Vec origin{p.x,p.y,p.z};double yaw=player->GetAngleZ();unsigned count=0,visited=0;
  player->GetParentCell()->ForEachReference([&](RE::TESObjectREFR* ref){
   using Result=RE::BSContainer::ForEachResult;
   if(++visited>4096||count>=64)return Result::kStop;
   if(!ref||!ref->Get3D()||!ref->GetBaseObject())return Result::kContinue;
   const auto* light=ref->GetBaseObject()->As<RE::TESObjectLIGH>();if(!light)return Result::kContinue;
   auto pos=ref->GetPosition();Vec v{pos.x,pos.y,pos.z},r=sub(v,origin);double distance=length(r);
   if(!std::isfinite(distance)||distance>4096||!std::isfinite(yaw))return Result::kContinue;
   if(count++)out<<',';
   out<<"{\"x\":"<<v.x<<",\"y\":"<<v.y<<",\"z\":"<<v.z<<",\"right\":"<<r.x*std::cos(yaw)-r.y*std::sin(yaw)<<",\"forward\":"<<r.x*std::sin(yaw)+r.y*std::cos(yaw)<<",\"distance\":"<<distance<<",\"speed\":0,\"approach\":0,\"acceleration\":0,\"light\":true";
   if(light->data.radius>0&&std::isfinite(light->fade))out<<",\"radius\":"<<light->data.radius<<",\"fade\":"<<light->fade<<",\"rgb\":["<<unsigned(light->data.color.red)<<','<<unsigned(light->data.color.green)<<','<<unsigned(light->data.color.blue)<<']';
   using Flag=RE::TES_LIGHT_FLAGS;
   if(light->data.flags.any(Flag::kSpotlight,Flag::kSpotShadow)){
    const double aim=emissionAim(spotDirection(*ref),r);
    if(aim>=-1&&std::isfinite(light->data.fov)&&light->data.fov>0&&light->data.fov<=360)out<<",\"aim\":"<<aim<<",\"fov\":"<<light->data.fov;
   }
   out<<'}';
   return Result::kContinue;
  });
 }
 out<<"],\"projectiles\":[";
 std::unordered_map<unsigned,Previous> nextProjectiles;
 if(projectiles&&player&&player->GetParentCell()){
  auto p=player->GetPosition();Vec origin{p.x,p.y,p.z};double yaw=player->GetAngleZ();unsigned count=0,visited=0;
  player->GetParentCell()->ForEachReference([&](RE::TESObjectREFR* ref){
   using Result=RE::BSContainer::ForEachResult;
   if(++visited>4096||count>=64)return Result::kStop;
   if(!ref||!ref->Get3D()||!ref->As<RE::Projectile>())return Result::kContinue;
   auto pos=ref->GetPosition();Vec v{pos.x,pos.y,pos.z},r=sub(v,origin);double distance=length(r);
   if(!std::isfinite(distance)||distance>4096||!std::isfinite(yaw))return Result::kContinue;
   auto id=ref->GetFormID();Vec velocity{},relativeVelocity{};Motion m{};bool tracked=false;Approach threat{};
   if(auto it=previousProjectiles.find(id);it!=previousProjectiles.end()){
    double dt=std::chrono::duration<double>(now-it->second.time).count();
    if(dt>=.05&&dt<=.75){auto d=sub(v,it->second.position),rd=sub(r,it->second.relative);double speed=length(d)/dt;
     if(std::isfinite(speed)&&speed<=20000&&std::isfinite(length(rd))){tracked=true;velocity={d.x/dt,d.y/dt,d.z/dt};relativeVelocity={rd.x/dt,rd.y/dt,rd.z/dt};m={speed,(length(it->second.relative)-distance)/dt,0};if(speed>1)threat=projectileApproach(r,relativeVelocity);}
    }
   }
   nextProjectiles[id]={v,r,m.speed,now};if(count++)out<<',';
   out<<"{\"id\":"<<id<<",\"projectile\":true,\"tracked\":"<<(tracked?"true":"false")<<",\"x\":"<<v.x<<",\"y\":"<<v.y<<",\"z\":"<<v.z<<",\"vx\":"<<velocity.x<<",\"vy\":"<<velocity.y<<",\"vz\":"<<velocity.z<<",\"right\":"<<r.x*std::cos(yaw)-r.y*std::sin(yaw)<<",\"forward\":"<<r.x*std::sin(yaw)+r.y*std::cos(yaw)<<",\"distance\":"<<distance<<",\"speed\":"<<m.speed<<",\"approach\":"<<m.approach<<",\"acceleration\":0,\"risk\":"<<threat.risk<<",\"closestTime\":"<<threat.time<<",\"miss\":"<<threat.miss<<'}';
   return Result::kContinue;
  });
 }
 previousProjectiles=std::move(nextProjectiles);
 out<<"],\"weather\":";
 if(const auto* weather=weatherKind(player))out<<'"'<<weather<<'"';else out<<"null";
 const auto* calendar=player&&player->GetParentCell()?RE::Calendar::GetSingleton():nullptr;
 const double hour=calendar&&calendar->gameHour?calendar->GetHour():-1;
 out<<",\"gameHour\":";
 if(validGameHour(hour))out<<hour;else out<<"null";
 sampleDetail(out,player);
 out<<'}';std::lock_guard guard(lock);data=out.str();published=now;
}
}
void publishProjection(bool right,const std::array<float,16>& matrix,float nearPlane,float farPlane,const cameramath::Camera& camera){
 if(!std::all_of(matrix.begin(),matrix.end(),[](float v){return std::isfinite(v);}))return;
 std::unique_lock guard(projectionLock,std::try_to_lock);if(!guard)return;
 projections[right?1:0]={matrix,Clock::now(),nearPlane,farPlane,camera};
}
cameramath::Camera captureCamera(bool right){
 std::unique_lock guard(projectionLock,std::try_to_lock);if(!guard)return {};
 const auto& p=projections[right?1:0];return Clock::now()-p.time>std::chrono::milliseconds(100)?cameramath::Camera{}:p.camera;
}
void install(){
 static ActionSink sink;static bool installed=false;
 if(auto* source=SKSE::GetActionEventSource();source&&!installed){source->AddEventSink(&sink);installed=true;}
}
void requestDetail(bool enabled){if(enabled)detailUntil=clockMs()+1000;}
std::array<float,2> capturePlanes(bool right){
 std::unique_lock guard(projectionLock,std::try_to_lock);if(!guard)return {};
 auto& p=projections[right?1:0];if(Clock::now()-p.time>std::chrono::milliseconds(100)||!std::isfinite(p.nearPlane)||!std::isfinite(p.farPlane)||p.nearPlane<=0||p.farPlane<=p.nearPlane)return {};
 return {p.nearPlane,p.farPlane};
}
std::string projectionPlanes(){std::lock_guard guard(projectionLock);std::ostringstream out;out.imbue(std::locale::classic());out<<"[";for(int e=0;e<2;++e){if(e)out<<",";auto& p=projections[e];if(Clock::now()-p.time>std::chrono::milliseconds(250)||!std::isfinite(p.nearPlane)||!std::isfinite(p.farPlane)||p.nearPlane<=0||p.farPlane<=p.nearPlane){out<<"null";continue;}out<<"["<<p.nearPlane<<","<<p.farPlane<<"]";}out<<"]";return out.str();}
std::string projectionSnapshot(){std::lock_guard guard(projectionLock);std::ostringstream out;out.imbue(std::locale::classic());out<<"[";for(int e=0;e<2;++e){if(e)out<<",";auto& p=projections[e];if(Clock::now()-p.time>std::chrono::milliseconds(250)){out<<"null";continue;}out<<"[";for(int i=0;i<16;++i){if(i)out<<",";out<<p.matrix[i];}out<<"]";}out<<"]";return out.str();}
void request(bool lights,bool projectiles){if(pending.exchange(true))return;auto tasks=SKSE::GetTaskInterface();if(!tasks){pending=false;return;}try{tasks->AddTask([lights,projectiles]{try{sample(lights,projectiles);}catch(...){std::lock_guard guard(lock);published={};}pending=false;});}catch(...){pending=false;}}
std::string snapshot(){std::lock_guard guard(lock);if(Clock::now()-published>std::chrono::milliseconds(750))return emptySnapshot;return data;}
}
