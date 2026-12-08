#pragma once
#include "eor_original_vm_context_ground_builders.h"
#include <cstdlib>
#include <map>
#include <vector>

inline void TestOriginalVmContextGroundBuilders(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  const auto check=[](bool v){if(!v)std::abort();};
  struct Ops{
    std::map<U,U> m;std::vector<U> calls;OriginalContextGroundRay ray{};
    U state=1u,hit=0x142u;bool mutate=true;
    U ReadWord(U a){return m.at(a);}U ReadByte(U a){return m.at(a)&255u;}
    void WriteWord(U a,U v){m.at(a)=v;}void WriteByte(U a,U v){m.at(a)=(m.at(a)&0xffffff00u)|(v&255u);}
    U CallOriginalGroundWord(U f,U p){calls.push_back(f);if(f==0x1111u){if(p!=0x3000u)std::abort();if(mutate)m.at(0x214cu)=0x3200u;return state;}if(f!=0x2222u||p!=0x20d0u)std::abort();if(mutate)m.at(0x2008u)=0x5200u;return 0x6000u;}
    U CallOriginalGroundRay(U f,U p,OriginalContextGroundRay& q){if(f!=(mutate?0x5555u:0x4444u)||p!=0x2008u)std::abort();calls.push_back(f);ray=q;if(mutate)m.at(0x1004u)=0x4100u;return hit;}
  } ops;
  constexpr U frame=0x1000u,o=0x2000u,a=0x4000u,b=0x4100u;
  ops.m={{frame+4u,a},{frame+12u,o},{o+332u,0x3000u},{0x3000u,0x3100u},{0x3108u,0x1111u},{0x3000u+73u,0u},{0x3200u+73u,0x80u},{o+208u,0x5000u},{0x5010u,0x2222u},{o+8u,0x5100u},{0x5104u,0x4444u},{0x5204u,0x5555u},{o+80u,0x3f800000u},{o+84u,0x41200000u},{o+88u,0xc0000000u},{0x820005a0u,0u},{0x82001228u,0x40000000u},{0x82000ce8u,0x40a00000u},{0x82000428u,0x3f800000u},{0x6000u,0xffffffffu},{0x6004u,0x12345678u},{0x6008u,0x99u},{0x600cu,0xdeadbeefu},{0x6010u,0xaabbccddu},{a+12u,0x12345677u},{b+12u,0xabcdef88u},{o+1603u,0x11223380u},{o+1604u,0x3f800000u}};
  // The state callback can replace owner+332; high bit is true.
  check(TryBuildOriginalContextGround(0x82171ff0u,frame,ops)&&ops.calls==std::vector<U>{0x1111u}&&ops.m.at(a+12u)==0x12345601u);
  ops.m.at(o+332u)=0x3000u;ops.state=0x101u;ops.calls.clear();
  check(TryBuildOriginalContextGround(0x824314e8u,frame,ops)&&ops.calls==std::vector<U>{0x1111u,0x2222u,0x5555u});
  check(ops.ray.descriptor==std::array<U,5>{0xffffffffu,0x12345678u,0x99u,0x01adbeefu,0xaabbccddu});
  check(ops.ray.from==std::array<U,3>{0x3f800000u,0x41400000u,0xc0000000u});
  check(ops.ray.to==std::array<U,3>{0x3f800000u,0x41000000u,0xc0000000u}&&ops.m.at(b+12u)==0xabcdef01u);
  ops.calls.clear();ops.m.at(frame+4u)=a;
  check(TryBuildOriginalContextGround(0x8217fa10u,frame,ops)&&ops.calls==std::vector<U>{0x2222u,0x5555u});
  check(ops.ray.descriptor[0]==0xffe7ffffu&&ops.ray.from[1]==0x41200000u&&ops.ray.to[1]==0x40a00000u&&ops.m.at(b+12u)==0xabcdef42u);
  check(ops.ray.result_float_bits==std::array<U,14>{}&&!ops.ray.result_word56&&!ops.ray.result_word60&&ops.ray.result_word64==0xffffffffu&&!ops.ray.result_byte68&&!ops.ray.result_word72);
  // Cached variant captures result before query and preserves full byte.
  ops.m.at(frame+4u)=a;ops.calls.clear();check(TryBuildOriginalContextGround(0x82140840u,frame,ops)&&ops.calls.empty()&&ops.m.at(a+12u)==0x12345680u);
  ops.m.at(o+1604u)=0u;ops.hit=0x1ffu;check(TryBuildOriginalContextGround(0x8244b318u,frame,ops)&&ops.m.at(a+12u)==0x123456ffu&&ops.m.at(o+1603u)==0x112233ffu&&ops.m.at(o+1604u)==0x3f800000u);
  struct Restricted{} restricted;check(!TryBuildOriginalContextGround(0x82140840u,0u,restricted));
  check(!TryBuildOriginalContextGround(0xffffffffu,0u,ops));
}
