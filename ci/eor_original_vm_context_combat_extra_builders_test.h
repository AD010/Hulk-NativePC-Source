#pragma once
#include "eor_original_vm_context_combat_extra_builders.h"
#include <cstdlib>
#include <map>
#include <vector>

inline void TestOriginalVmContextCombatExtraBuilders(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  const auto check=[](bool b){if(!b)std::abort();};
  struct Ops{
    std::map<U,U> m;std::vector<U> calls;U target=0x3000u,linked=0u,dead=0u;
    U ReadWord(U a){return m.at(a);}U ReadByte(U a){return m.at(a)&255u;}
    U ReadHalf(U a){return ReadWord(a)>>16u;}
    void WriteWord(U a,U v){m.at(a)=v;}void WriteByte(U a,U v){m.at(a)=(m.at(a)&0xffffff00u)|(v&255u);}
    U CallContextAttackWord(U f,U p){calls.push_back(f);if(f==0x1111u||f==0x1112u){if(p!=0x2000u)std::abort();m.at(p)=0x5100u;m.at(0x1004u)=0x4100u;return target;}if(f==0x2222u||f==0x3333u){if(p!=0x3000u)std::abort();return linked;}if(f!=0x4444u||p!=0x3400u)std::abort();return dead;}
  } ops;
  constexpr U f=0x1000u,o=0x2000u,a=0x4000u,b=0x4100u,seed=0x82e31088u;
  ops.m={{f+12u,o},{f+4u,a},{o,0x5000u},{0x5000u+408u,0x1111u},{0x5100u+408u,0x1112u},{0x3000u,0x5200u},{0x5200u+92u,0x2222u},{0x5200u+96u,0x3333u},{0x3400u,0x5300u},{0x5304u,0x4444u},{o+216u,2u},{o+756u,0x3f800000u},{o+760u,0u},{o+764u,0u},{o+64u,0x3f800000u},{o+68u,0u},{o+72u,0u},{o+80u,0u},{o+84u,0u},{o+88u,0u},{o+1368u,0u},{o+1408u,0u},{o+1372u,0x3f800000u},{o+1384u,0x3f800000u},{o+1568u,0x6000u},{o+1572u,0x20u},{0x601cu,0x6101u},{0x6120u+140u,0u},{seed,0x12345678u},{0x820005a0u,0u},{0x82000428u,0x3f800000u},{0x8204aa44u,0x38000000u},{a+12u,0x11223344u},{b+12u,0xaabbcc55u}};
  // Exact angular threshold equality rejects, a smaller threshold passes.
  check(TryBuildOriginalContextCombatExtra(0x8211a8d0u,f,ops)&&ops.m.at(a+12u)==0x11223300u);
  ops.m.at(o+1384u)=0x3f000000u;check(TryBuildOriginalContextCombatExtra(0x82459be0u,f,ops)&&ops.m.at(a+12u)==0x11223301u);
  ops.m.at(o+1368u)=0x3f800000u;check(TryBuildOriginalContextCombatExtra(0x82459be0u,f,ops)&&ops.m.at(a+12u)==0x11223300u);
  // The soldier wrapper captures attr before probing a target, while Vapor reloads it.
  ops.m.at(o+1372u)=0u;ops.linked=0x3400u;ops.dead=0x100u;
  check(TryBuildOriginalContextCombatExtra(0x8214ab80u,f,ops)&&ops.m.at(a+12u)==0x11223301u&&ops.m.at(b+12u)==0xaabbcc55u);
  check(ops.calls==std::vector<U>{0x1111u,0x1112u,0x3333u,0x1112u,0x3333u,0x4444u});
  ops.calls.clear();ops.dead=1u;ops.m.at(f+4u)=a;check(TryBuildOriginalContextCombatExtra(0x8245eb48u,f,ops)&&ops.m.at(a+12u)==0x11223300u);
  ops.calls.clear();ops.linked=0u;ops.m.at(f+4u)=a;const U initial=ops.m.at(seed);
  check(TryBuildOriginalContextCombatExtra(0x82144a40u,f,ops)&&ops.m.at(seed)==initial&&ops.m.at(b+12u)==0xaabbcc01u&&ops.calls==std::vector<U>{0x1112u,0x1112u,0x2222u});
  ops.target=0u;ops.m.at(f+4u)=a;check(TryBuildOriginalContextCombatExtra(0x824859f0u,f,ops)&&ops.m.at(seed)==initial*0x41c64e6fu+0x303bu&&ops.m.at(b+12u)==0xaabbcc00u);
  ops.m.at(0x6120u+140u)=0x3f800000u;check(TryBuildOriginalContextCombatExtra(0x824859f0u,f,ops)&&ops.m.at(b+12u)==0xaabbcc01u);
  check(!TryBuildOriginalContextCombatExtra(0xffffffffu,0u,ops));
}
