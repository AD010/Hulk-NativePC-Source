#pragma once
#include "eor_anim_source_state.h"
#include <cstdlib>
#include <vector>

inline void TestOriginalAnimationSourceState() {
  using namespace hulk::eor::shared_anim;
  using Event=std::array<std::uintptr_t,3>;
  struct Ops {
    std::vector<Event> events;
    std::uint32_t units=0;
    std::uintptr_t incoming=100,next=200;
    void ReleaseResource(std::uintptr_t h){events.push_back({1,h,0});}
    void ReleaseAuxiliary(std::uintptr_t h){events.push_back({2,h,0});}
    void ReleaseScratch(std::uintptr_t h){events.push_back({3,h,0});}
    void ClearTrackTables(){events.push_back({4,0,0});}
    std::uintptr_t AcquireResource(std::uint32_t key){events.push_back({5,key,0});return incoming;}
    std::uint32_t ResourceWord24(std::uintptr_t h){events.push_back({6,h,0});return units;}
    std::uintptr_t AllocateScratch(std::uint32_t size,unsigned align){events.push_back({7,size,align});return next++;}
  } ops;
  const auto check=[](bool ok){if(!ok)std::abort();};
  AnimationSourceState state{11,{0,13},14,15};
  ops.units=65;
  check(ReplaceAnimationSource(state,42,ops));
  check((ops.events==std::vector<Event>{{4,0,0},{2,11,0},{3,0,0},{3,13,0},{1,14,0},{3,15,0},
      {5,42,0},{6,100,0},{7,4160,16},{7,4160,16}}));
  check(state.auxiliary==0 && state.resource==100 && state.extra==0 && state.scratch[0]==200 && state.scratch[1]==201);
  ops.events.clear();ops.units=64;
  check(ReplaceAnimationSource(state,43,ops));
  check((ops.events==std::vector<Event>{{4,0,0},{3,200,0},{3,201,0},{1,100,0},{3,0,0},{5,43,0},{6,100,0}}));
  check(state.scratch[0]==0 && state.scratch[1]==0);
  ops.events.clear();AssignOwnedResource(state.resource,100,ops);
  check((ops.events==std::vector<Event>{{1,100,0}}) && state.resource==100);
  ops.events.clear();ops.incoming=0;
  check(!ReplaceAnimationSource(state,44,ops) && state.resource==0);
  check((ops.events==std::vector<Event>{{4,0,0},{1,100,0},{3,0,0},{5,44,0}}));
  ops.events.clear();ops.incoming=100;ops.units=0x02000000u;
  check(ReplaceAnimationSource(state,45,ops));
  check((ops.events==std::vector<Event>{{4,0,0},{3,0,0},{5,45,0},{6,100,0}}));
}
