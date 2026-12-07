#pragma once
#include "eor_original_vm_context_native_builders.h"
#include <map>
#include <cstdlib>
#include <vector>
inline void TestOriginalVmContextCombatBuilders(){
using U=std::uint32_t;
using namespace hulk::eor::source_fields;
struct Base {
  std::map<U,U> m;
  unsigned accesses=0;
  U ReadWord(U p){++accesses;return m.at(p);}
  U ReadByte(U p){return ReadWord(p)&255u;}
  void WriteWord(U p,U v){++accesses;m[p]=v;}
  void WriteByte(U p,U v){WriteWord(p,v&255u);}
  U CallContextWeaponObject(U,U){std::abort();}
  U CallContextWeaponKind(U,U){std::abort();}
};
struct Full:Base{
  unsigned radius_calls=0, constraint_calls=0;
  U CallContextMeleeObject(U f,U p){if(f==0x1234u&&p==0x2000u)return 0x3000u;if(f==0x1238u&&p==0x3000u)return 0x3100u;std::abort();}
  U CallContextMeleeRadiusBits(U f,U p){if(f!=0x123cu||p!=0x3100u)std::abort();++radius_calls;return std::bit_cast<U>(radius_calls%2?2.f:4.f);}
  U CallContextAttackWord(U f,U p){if(f==0x1239u&&p==0x3100u)return 0u;if(f==0x123au&&p==0x3100u)return 0u;return CallContextMeleeObject(f,p);}
  U CallContextAttackConstraint(U f,U p,U& delay,U kind){if(f!=0x1248u||p!=0x3100u||kind!=17u||delay!=0u)std::abort();++constraint_calls;delay=0x40600000u;return constraint_calls%2?0x100u:0x102u;}
};
  constexpr U methods[]={0x8211da20u,0x82178030u,0x82156a10u,0x8211dda0u,0x82132b30u,0x82119ff0u,0x82165850u,0x8217aa10u,0x821382b0u};
  const auto check=[](bool v){if(!v)std::abort();};
  Base old;
  for(U method:methods)check(!TryBuildOriginalContextNative(method,0u,old)&&!old.accesses);
  for(unsigned repeat=0;repeat<128u;++repeat){
    Full o;
    o.m={{0x1000u,0x6000u},{0x1004u,0x4000u},{0x100cu,0x2000u},{0x2000u,0x5000u},{0x5198u,0x1234u},{0x3000u,0x5200u},{0x5260u,0x1238u},{0x3100u,0x5300u},{0x530cu,0x123cu},{0x5304u,0x1239u},{0x5308u,0x123au},{0x5318u,0x1248u},{0x2000u+216u,2u},{0x2000u+388u,0x3000u},{0x2000u+736u,1u},{0x2000u+756u,0x41500000u},{0x2000u+760u,0u},{0x2000u+764u,0u},{0x2000u+80u,0u},{0x2000u+84u,0u},{0x2000u+88u,0u},{0x2000u+64u,0x3f800000u},{0x2000u+68u,0u},{0x2000u+72u,0u},{0x2000u+1360u,0x41200000u},{0x2000u+1372u,0u},{0x2000u+1408u,0u},{0x6000u,0x6100u},{0x610cu,17u},{0x820005a0u,0u},{0x82000428u,0x3f800000u},{0x400cu,99u}};
    // 13 squared =169; the product 12*14=168, so 13 is rejected.
    for(unsigned i=0;i<5u;++i){check(TryBuildOriginalContextNative(methods[i],0x1000u,o));check(!o.m.at(0x400cu));}
    check(o.radius_calls==10u);
    o.m[0x2000u+756u]=0x41400000u;
    for(unsigned i=0;i<5u;++i){check(TryBuildOriginalContextNative(methods[i],0x1000u,o));check(o.m.at(0x400cu)==1u);}
    check(o.radius_calls==20u);
    for(unsigned i=5;i<9;++i){o.m[0x2000u+1408u]=0u;check(TryBuildOriginalContextNative(methods[i],0x1000u,o));check(o.m.at(0x400cu)==(i%2u?0u:2u));check(o.m.at(0x2000u+1408u)==(i%2u?0x40600000u:0u));}
    check(o.constraint_calls==4u);
    const auto before=o.accesses;check(!TryBuildOriginalContextNative(0xffffffffu,0u,o)&&o.accesses==before);
  }
}
