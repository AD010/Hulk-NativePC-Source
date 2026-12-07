#pragma once
#include "eor_original_vm_context_sprint_builders.h"
#include <cstdlib>
#include <map>
#include <vector>
#include <array>

inline void TestOriginalVmContextSprintBuilders(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  const auto check=[](bool b){if(!b)std::abort();};
  struct Ops{
    std::map<U,U> m;std::vector<std::array<U,2>> writes;U clocks=0;
    U ReadWord(U a){return m.at(a);}U ReadByte(U a){return ReadWord(a)&255u;}
    void WriteByte(U a,U v){m.at(a)=(m.at(a)&0xffffff00u)|(v&255u);writes.push_back({a,v&255u});}
    U CallContextMetadata(U f,U p){if(f!=0x1111u||p!=0x2000u)std::abort();return 0x82e4de64u;}
    U CallOriginalInputClock(U f,U p,U a){if(f!=0x2222u||p!=0x7000u||a!=0x23c0u)std::abort();++clocks;m.at(0x1004u)=0x4100u;return 0u;}
    U CallOriginalInputWord(U,U){std::abort();}U CallOriginalInputState(U,U,U,U){std::abort();}
  } ops;
  constexpr U frame=0x1000u,owner=0x2000u,id=0x1f789231u,attr=0x4000u,alt=0x4100u,status=0x82e5357cu;
  ops.m={{frame+12u,owner},{frame+4u,attr},{owner,0x2100u},{0x2108u,0x1111u},{owner+988u,0u},{owner+1624u,0x3000u},{0x300cu,0x3100u},{0x3114u,id-1u},{0x3104u,0x3200u},{0x3214u,id},{0x3218u,0x3300u},{0x330cu,1u},{0x3300u,7u},{0x3204u,0u},{0x3200u,0u},{status,0x99887766u},{0x82e5aa94u,0u},{0x82e4dea1u,0u},{0x82e525ecu,0x5000u},{0x50b4u,0x5100u},{0x50b8u,0x20u},{0x511cu,0x5201u},{0x5220u+204u,0x5400u},{0x53fcu,2u},{0x5400u,id+1u},{0x5404u,id},{0x82e71760u,0x7000u},{0x7000u,0x7100u},{0x7110u,0x2222u},{0x82001db0u,0x3e75c28fu},{attr+12u,0x12345678u},{alt+12u,0xabcdef99u}};
  U out=0x55u;ReadOriginalSprintPermission(0x3000u,id,out,ops);check(out==7u&&ops.m.at(status)==0x99887701u);
  ops.m[0x3214u]=id-2u;ops.writes.clear();out=0x55u;ReadOriginalSprintPermission(0x3000u,id,out,ops);check(out==0x55u&&ops.writes.empty());ops.m[0x3214u]=id;
  ops.writes.clear();check(CanOriginalBruceSprint(owner,id,ops));check(ops.writes==std::vector<std::array<U,2>>{{status,1u},{status,1u}});
  ops.m[0x330cu]=2u;ops.writes.clear();check(!CanOriginalBruceSprint(owner,id,ops));check(ops.writes==std::vector<std::array<U,2>>{{status,0u},{status,0u}});
  ops.m[0x82e4dea1u]=1u;check(CanOriginalBruceSprint(owner,id,ops));ops.m[0x82e4dea1u]=0u;
  ops.m[0x82e5aa94u]=1u;ops.writes.clear();check(CanOriginalBruceSprint(owner,id,ops));check(ops.writes==std::vector<std::array<U,2>>{{status,0u}});
  ops.m[0x53fcu]=0xffffffffu;check(!CanOriginalBruceSprint(owner,id,ops));ops.m[0x53fcu]=2u;
  ops.m[0x5404u]=id+2u;check(!CanOriginalBruceSprint(owner,id,ops));ops.m[0x5404u]=id;
  // Forced sprint bypasses both permission lookup and input clock.
  ops.m[owner+988u]=1u;ops.writes.clear();check(TryBuildOriginalContextSprint(0x8215acf0u,frame,ops)&&ops.clocks==0u&&ops.writes==std::vector<std::array<U,2>>{{attr+12u,1u}});
  ops.m[owner+988u]=0u;ops.writes.clear();check(TryBuildOriginalContextSprint(0x82209d00u,frame,ops)&&ops.clocks==1u&&ops.m.at(alt+12u)==0xabcdef00u&&ops.m.at(attr+12u)==0x12345601u);
  struct Restricted{} restricted;check(!TryBuildOriginalContextSprint(0x821295e0u,0u,restricted));
  ops.writes.clear();check(!TryBuildOriginalContextSprint(0xffffffffu,0u,ops)&&ops.writes.empty());
}
