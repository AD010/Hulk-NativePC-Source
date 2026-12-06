#pragma once
#include "eor_anim_pool_imports.h"
#include <cstdlib>
#include <vector>

inline void TestOriginalAnimationPoolImports() {
  using namespace hulk::eor::shared_anim;
  using U=std::uint32_t;
  const auto check=[](bool ok){if(!ok)std::abort();};
  struct Ops {
    std::vector<U> trace;
    void InitializeCriticalSection(U a){trace.insert(trace.end(),{0x12eu,a});}
    void EnterCriticalSection(U a){trace.insert(trace.end(),{0x125u,a});}
    void LeaveCriticalSection(U a){trace.insert(trace.end(),{0x130u,a});}
    U AllocateHeapBlock(U h,U s,U a,U b,U c,U d){trace.insert(trace.end(),{1u,h,s,a,b,c,d});return 0x10000u;}
    U ReleaseHeapBlock(U h,U p){trace.insert(trace.end(),{2u,h,p});return 4096u;}
  } ops;
  check(InitializeOriginalCriticalSection(0x1234u,ops)==0x1234u);
  check(EnterOriginalCriticalSection(0x1234u,0u,ops)==1u);
  check(EnterOriginalCriticalSection(0x1234u,0xffffffffu,ops)==1u);
  check(LeaveOriginalCriticalSection(0x1234u,ops)==1u);
  DestroyOriginalCriticalSection(0x1234u);
  check((ops.trace==std::vector<U>{0x12eu,0x1234u,0x125u,0x1234u,0x125u,0x1234u,0x130u,0x1234u}));
  ops.trace.clear();
  check(AllocateOriginalBackingBlock(4096u,16u,ops)==0x10000u);
  check(ReleaseOriginalBackingBlock(0x10000u,ops)==4096u);
  check((ops.trace==std::vector<U>{1u,0x82ed2cc8u,4096u,16u,0u,0u,1u,2u,0x82ed2cc8u,0x10000u}));
}
