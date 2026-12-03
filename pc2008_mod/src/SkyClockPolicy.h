#pragma once
#include <cmath>
namespace hulkpc::sky {
constexpr float DaySeconds=86400.0f;
struct State {
  float seconds, remaining, duration, target, start, delta;
  bool ready, dirty, mapFx, needsUpdate, scriptHold;
};
enum class Action { Original, RearmBlend, Advance };
struct Decision { Action action; float seconds; };
inline bool ValidTime(float t) noexcept {return std::isfinite(t)&&t>=0&&t<=DaySeconds;}
inline Decision Decide(const State& s,bool repair,float cycleMinutes) noexcept {
  const Decision original{Action::Original,s.seconds};
  // Only the engine's scheduled update may call this policy. Never interfere
  // with an already requested original refresh or an invalid transition.
  if(!s.ready||s.dirty||!ValidTime(s.seconds)||!std::isfinite(s.delta)||
     s.delta<=0||s.delta>1||!std::isfinite(s.remaining)||s.remaining<0)return original;
  if(s.remaining>0) {
    if(repair&&std::isfinite(s.duration)&&s.duration>=s.remaining&&
       ValidTime(s.target)&&ValidTime(s.start))return {Action::RearmBlend,s.seconds};
    return original;
  }
  // A free-running cycle is a separate explicit experiment. Native mission
  // time holds, map-FX override and pending updates always take precedence.
  if(s.mapFx||s.needsUpdate||s.scriptHold||!std::isfinite(cycleMinutes)||
     cycleMinutes<5||cycleMinutes>180)return original;
  const double next=std::fmod(double(s.seconds)+double(s.delta)*1440.0/cycleMinutes,
                              double(DaySeconds));
  const float seconds=static_cast<float>(next);
  return {Action::Advance,seconds>=DaySeconds?0.0f:seconds};
}
}
