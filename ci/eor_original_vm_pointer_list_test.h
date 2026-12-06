#pragma once
#include "eor_original_vm_pointer_list.h"
#include <map>
#include <vector>
#include <cstdlib>

inline void TestOriginalVmPointerList(){
  using namespace hulk::eor::source_fields;using U=std::uint32_t;
  struct Ops{
    std::map<U,U> m;std::vector<U> events;U allocation=0;
    U ReadWord(U a){return m.at(a);} void WriteWord(U a,U v){m[a]=v;}
    U AllocateVmPointerListStorage(U n){events.insert(events.end(),{1u,n});return allocation;}
    void ReleaseVmPointerListStorage(U p){events.insert(events.end(),{2u,p});}
    void CallVmListDeletingDestructor(U f,U p,U flags){events.insert(events.end(),{3u,f,p,flags});}
  } ops;
  const auto check=[](bool b){if(!b)std::abort();};
  constexpr U list=0x1000u,source=0x6000u;
  InitializeOriginalVmPointerList(list,ops);ops.m[source]=0x7000u;ops.m[source+4u]=0x7100u;ops.m[source+8u]=0u;
  check(InsertOriginalVmPointerList(list,source,0u,0u,ops));
  const auto empty=ops.m;check(!InsertOriginalVmPointerList(list,source,0u,1u,ops)&&ops.m==empty);
  ops.allocation=0x2001u;ops.events.clear();check(InsertOriginalVmPointerList(list,source,0u,1u,ops));
  check((ops.events==std::vector<U>{1,4})&&ops.ReadWord(list+4u)==1u&&ops.ReadWord(list+8u)==1u&&ops.ReadWord(0x2000u)==0x7000u);
  ops.allocation=0x3000u;ops.m[0x3000u]=0x4000u;ops.events.clear();check(InsertOriginalVmPointerList(list,source+4u,0u,2u,ops));
  check((ops.events==std::vector<U>{1,16,2,0x2001u})&&ops.ReadWord(list+4u)==3u&&ops.ReadWord(list+8u)==4u);
  check(ops.ReadWord(0x4000u)==0x7100u&&!ops.ReadWord(0x4004u)&&ops.ReadWord(0x4008u)==0x7000u);
  const auto before=ops.m;ops.allocation=0;check(!InsertOriginalVmPointerList(list,source,1u,3u,ops)&&ops.m==before);
  check(!InsertOriginalVmPointerList(list,source,4u,1u,ops)&&ops.m==before);
  check(!ResizeOriginalVmPointerList(list,9u,8u,ops)&&ops.m==before);
  ops.m[0x7100u]=0x8000u;ops.m[0x7000u]=0x8100u;ops.m[0x8018u]=0x12345678u;ops.m[0x8118u]=0x87654321u;ops.events.clear();
  DestroyOriginalVmPolymorphicPointerList(list,ops);
  check((ops.events==std::vector<U>{3,0x12345678u,0x7100u,1,3,0x87654321u,0x7000u,1,2,0x3000u}));
  check(!ops.ReadWord(list)&&!ops.ReadWord(list+4u)&&!ops.ReadWord(list+8u));
}
