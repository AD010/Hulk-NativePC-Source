#pragma once
#include "eor_anim_heap_dispatch.h"
#include <cstdlib>
#include <map>
#include <vector>

inline void TestOriginalAnimationHeapDispatch() {
  using namespace hulk::eor::shared_anim;
  using U=std::uint32_t;
  const auto check=[](bool ok){if(!ok)std::abort();};
  struct Ops {
    std::map<U,U> m;std::vector<U> trace;U attempts=0;
    U ReadWord(U a){return m.at(a);} U ReadByte(U a){return m.at(a);}
    void WriteWord(U a,U x){m.at(a)=x;trace.insert(trace.end(),{1u,a,x});}
    void LockPool(U a,U b){trace.insert(trace.end(),{2u,a,b});}
    void UnlockPool(U a){trace.insert(trace.end(),{3u,a});}
    U InitializeHeapPageRange(U h,U n){trace.insert(trace.end(),{4u,h,n});return 0u;}
    U CarveHeapPage(U h,U b,U n){trace.insert(trace.end(),{5u,h,b,n});return m.at(0xa000u);}
    U ReleaseGeneralHeap(U h,U b){trace.insert(trace.end(),{6u,h,b});return 28u;}
    U AllocateGeneralHeap(U h,U s,U a,U x,U y){trace.insert(trace.end(),{7u,h,s,a,x,y});++attempts;return 0u;}
    void ReclaimHeap(U h,U a,U b){trace.insert(trace.end(),{8u,h,a,b});m.at(h+112u)=0x11000u;}
  } ops;
  constexpr U h=0x2000u,page=0x10000u;
  ops.m={{h+112u,page},{h+116u,page},{page,0u},{page+4u,0xdeadbeefu},{0x11000u,0u},{OriginalHeapLockFlag,1u},{0xa000u,0u},{h+100u,4096u},{h+104u,1u}};
  check(AllocateOriginalHeapDispatch(h,4096u,16u,0u,0u,ops)==page);
  check((ops.trace==std::vector<U>{2,h+72u,0xffffffffu,1,h+112u,0,3,h+72u}));
  ops.trace.clear();check(ReleaseOriginalHeapDispatch(h,page,ops)==4096u);
  check((ops.trace==std::vector<U>{2,h+72u,0xffffffffu,1,page,0,1,h+112u,page,3,h+72u}));
  check(ops.m.at(page+4u)==0xdeadbeefu);
  ops.trace.clear();check(ReleaseOriginalHeapDispatch(h,0u,ops)==0u && ops.trace.empty());
  check(ReleaseOriginalHeapDispatch(h,0x5000u,ops)==28u);
  check((ops.trace==std::vector<U>{2,h+44u,0xffffffffu,6,h+4u,0x5000u,3,h+44u}));
  ops.m[h+112u]=0u;ops.m[OriginalHeapLockFlag]=0u;ops.trace.clear();
  // The first general allocation fails. Reclamation makes a page available.
  // Retry must use the page path and must NOT call the general heap again.
  check(AllocateOriginalHeapDispatch(h,4096u,16u,0u,0u,ops)==0x11000u);
  check(ops.attempts==1u && (ops.trace==std::vector<U>{5,h+4u,page,4096,7,h+4u,4096,16,0,0,8,h,1,1,1,h+112u,0}));
  ops.m[OriginalHeapLockFlag]=1u;ops.trace.clear();
  // Empty locked route acquires both sections before attempting growth.
  check(TakeOriginalHeapPage(h,ops)==0u);
  check((ops.trace==std::vector<U>{2,h+72u,0xffffffffu,3,h+72u,2,h+72u,0xffffffffu,2,h+44u,0,5,h+4u,page,4096,3,h+44u,3,h+72u}));
  ops.trace.clear();ops.m[0xa000u]=0x11000u;
  check(GrowOriginalHeapPage(h,ops)==1u);
  check(ops.m.at(h+116u)==0x11000u && ops.m.at(h+100u)==8192u && ops.m.at(h+104u)==2u);
  check((ops.trace==std::vector<U>{5,h+4u,page,4096,1,0x11000u,0,1,h+112u,0x11000u,
      1,h+116u,0x11000u,1,h+100u,8192u,1,h+104u,2u}));
  ops.trace.clear();ops.m[h+116u]=0u;
  check(GrowOriginalHeapPage(h,ops)==0u && (ops.trace==std::vector<U>{4,h,1}));
}
