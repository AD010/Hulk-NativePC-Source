#pragma once
#include "eor_original_event_lookup.h"
#include "eor_original_event_dispatch.h"
#include <cstdlib>
#include <map>
#include <vector>

inline void TestOriginalEventLookupLifetime() {
  using namespace hulk::eor::source_fields;
  using U=std::uint32_t;
  const auto check=[](bool ok){if(!ok)std::abort();};
  struct Ops {
    std::map<U,U> m;std::vector<U> trace;
    U ReadWord(U a){return m.at(a);} U ReadHalf(U a){return m.at(a);}
    void WriteWord(U a,U x){m.at(a)=x;}
    U FindResourceMethod(U a,U k){return FindOriginalResourceEventMethod(a,k,*this);}
    U CallEventClassVirtual(U,U){return 0x6000u;}
    U FindClassMethod(U a,U k){return FindOriginalEventTableMethod(a,k,*this);}
    U GetEventInterpreter(U){return 0x9000u;}
    U ExecuteEventMethod(U a,U b,U c){trace.insert(trace.end(),{1,a,b,c});return 0xa000u;}
    void DestroyVmValue(U f,U a){trace.insert(trace.end(),{2,f,a});}
    void ReleaseEventResult(U a){ReleaseOriginalVmValue(a,*this);}
  } ops;
  constexpr U owner=0x2000u,event=0x3000u,res=0x5000u,def=0x7000u,key=0xffffffffu;
  ops.m={{owner,0x4000u},{owner+16u,0u},{owner+124u,res},{event,key},{event+20u,0u},
    {0x4008u,0xb000u},{res+24u,0u},{res+8u,def},{res+76u,0x10000u},{res+80u,1u},
    {0x10000u,0x10100u},{0x10100u,key},{0x10104u,1u},{0x10108u,0xdeadbeefu},{0x1010cu,0x10110u},
    {0x10110u,5u},{0x10114u,0u},{0x10118u,0xdeadcafeu},{0x1011cu,0x10120u},
    {0x10120u,key},{0x10124u,0u},{0x10128u,0x8000u},{0x1012cu,0u},
    {def+44u,0x20000u},{def+48u,1u},{0x20000u,0x20100u},{0x20100u,key},
    {0x20104u,0u},{0x20108u,0x8100u},{0x2010cu,0u},{0x6028u,0x8800u},
    {0x880cu,0u},{0xa000u,0xa100u},{0xa004u,1u},{0xa100u,0xb004u}};
  check(FindOriginalEventHashEntry(res+76u,key,ops)==0x10100u);
  check(FindOriginalResourceEventMethod(res,key,ops)==0x8000u);
  check(FindOriginalEventMethod(owner,event,ops)==0x800cu);
  check(QueryOriginalEvent(owner,event,ops)==0xa000u && ops.m.at(0xa004u)==1u);
  ops.trace.clear();check(NotifyOriginalEvent(owner,event,ops)==1u);
  check(ops.m.at(event+20u)==owner && ops.m.at(0xa004u)==0u);
  check((ops.trace==std::vector<U>{1,0x9000u,0x800cu,event,2,0xb004u,0xa000u}));
  ops.m[0x10128u]=0u;check(FindOriginalResourceEventMethod(res,key,ops)==0x8100u);
  ops.m[res+8u]=0u;check(FindOriginalEventMethod(owner,event,ops)==0u);
  ops.m[0xa004u]=0u;ops.trace.clear();ReleaseOriginalVmValue(0xa000u,ops);
  check(ops.m.at(0xa004u)==0xffffffffu && ops.trace.empty());
}
