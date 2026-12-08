#pragma once
#include "eor_original_flight_state.h"
#include <cstdlib>
#include <map>
#include <vector>
#include <array>

inline void TestOriginalFlightState(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  const auto check=[](bool b){if(!b)std::abort();};
  struct Ops{
    std::map<U,U> m;std::vector<std::array<U,3>> events;
    U ReadWord(U a){return m.at(a);}
    void WriteByte(U a,U v){m.at(a)=(m.at(a)&0xffffff00u)|(v&255u);events.push_back({0u,a,v});}
    void CallOriginalFlightState(U f,U p,U e){if(f!=0x1111u||p!=0x3000u)std::abort();events.push_back({1u,p,e});}
  } ops;
  constexpr U o=0x2000u,p=0x4000u,body=0x3000u;
  ops.m={{o+324u,p},{o+332u,body},{body,0x3100u},{0x3100u+68u,0x1111u},{p+138u,0x12345677u},{o+4u,0u}};
  SetOriginalFlightPhysicsState(o,0x12345680u,ops);
  check(ops.events==std::vector<std::array<U,3>>{{0u,p+138u,0x80u},{1u,body,0x12345680u}}&&ops.m.at(p+138u)==0x12345680u);
  ops.events.clear();ops.m.at(o+324u)=0u;SetOriginalFlightPhysicsState(o,1u,ops);check(ops.events==std::vector<std::array<U,3>>{{1u,body,1u}});
  ops.events.clear();ops.m.at(o+324u)=0xffffff90u;SetOriginalFlightPhysicsState(o,0u,ops);check(ops.events==std::vector<std::array<U,3>>{{1u,body,0u}});
  ops.events.clear();ops.m.at(o+324u)=p;ops.m.at(o+332u)=0u;SetOriginalFlightPhysicsState(o,0u,ops);check(ops.events==std::vector<std::array<U,3>>{{0u,p+138u,0u}});
  ops.events.clear();ops.m.at(o+324u)=0u;SetOriginalFlightPhysicsState(o,1u,ops);check(ops.events.empty());
  check(!HasOriginalFlightHandle(o,ops));ops.m.at(o+4u)=0x80000000u;check(HasOriginalFlightHandle(o,ops));
}
