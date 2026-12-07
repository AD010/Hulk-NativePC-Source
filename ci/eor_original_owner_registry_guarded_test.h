#pragma once
#include "eor_original_owner_registry_guarded.h"
#include <map>
#include <vector>
#include <cstdlib>

inline void TestOriginalOwnerRegistryGuarded(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  struct Values{
    std::map<U,U> m,live;std::vector<U> requests;U next=0x10000u,fail=0u,calls=0u;
    U ReadWord(U a){return m.at(a);} U ReadByte(U a){return ReadWord(a)&255u;}
    void WriteWord(U a,U v){m.at(a)=v;} void WriteByte(U a,U v){WriteWord(a,v&255u);}
    U AllocateVmValue(U n,U b){if(n!=b||(n!=20u&&n!=28u))std::abort();requests.push_back(n);if(++calls==fail)return 0u;const auto p=next;next+=32u;live.emplace(p,n);for(U i=0;i<n;i+=4u)m.emplace(p+i,0xdeadbeefu);return p;}
    void ReleaseVmValue(U p,U n,U b){if(n!=b||live.at(p)!=n)std::abort();live.erase(p);for(U i=0;i<n;i+=4u)if(m.erase(p+i)!=1u)std::abort();}
  };
  const auto check=[](bool b){if(!b)std::abort();};
  auto observer=[](U,U,U,U){std::abort();};
  constexpr U a=0x1000u,b=0x1100u,c=0x1200u,slot=0x2000u,cursor=0x3000u;
  U successes=0,failures=0,rejections=0;
  // Each scenario varies owner/target association presence, existing reciprocal,
  // duplicates and mode. Replay every possible allocation failure boundary.
  for(unsigned scenario=0;scenario<64u;++scenario){
    Values original;
    for(U p:{a,b,c}){original.m[p]=0x9000u;original.m[p+4u]=0u;}
    original.m[slot]=0u;
    for(U i=0;i<16u;i+=4u)original.m[cursor+i]=0u;
    OriginalOwnerRegistry seed(original,observer);
    if(scenario&1u)RegisterOriginalOwner(a,0u,slot,seed);
    if(scenario&2u)RegisterOriginalOwner(b,1u,c,seed);
    if(scenario&4u)RegisterOriginalOwner(a,2u,b,seed);
    if(scenario&8u)RegisterOriginalOwner(b,1u,a,seed);
    const U mode=(scenario&16u)?0u:((scenario&32u)?1u:3u),target=mode?b:slot;
    original.calls=0;original.requests.clear();
    Values expected=original;OriginalOwnerRegistry reference(expected,observer);
    RegisterOriginalOwner(a,mode,target,reference);
    check(expected.calls>=2u&&expected.calls<=6u);
    for(U fail=1u;fail<=expected.calls;++fail){
      Values actual=original;actual.fail=fail;OriginalOwnerRegistry registry(actual,observer);
      check(!TryRegisterOriginalOwner(a,mode,target,registry));
      check(actual.calls==fail&&actual.m==original.m&&actual.live==original.live);
      ++failures;
    }
    Values actual=original;OriginalOwnerRegistry registry(actual,observer);
    check(TryRegisterOriginalOwner(a,mode,target,registry));
    check(actual.m==expected.m&&actual.live==expected.live&&actual.requests==expected.requests);
    ++successes;
    // A reciprocal self registration is outside the original safe lifetime.
    // Guard must reject before allocation or mutation, likewise null arguments.
    const auto before=actual.m;const auto live=actual.live;const auto calls=actual.calls;
    check(!TryRegisterOriginalOwner(a,2u,a,registry));
    check(!TryRegisterOriginalOwner(0u,2u,b,registry));
    check(!TryRegisterOriginalOwner(a,0u,0u,registry));
    check(actual.m==before&&actual.live==live&&actual.calls==calls);rejections+=3u;
  }
  check(successes==64u&&failures==154u&&rejections==192u);
  // Slot reassignment: null->owner, owner->null, same owner (sole vs
  // shared association), different owner (existing vs absent association).
  U assignments=0u,assignment_failures=0u;
  for(unsigned scenario=0;scenario<24u;++scenario){
    Values original;
    for(U p:{a,b,c}){original.m[p]=0x9000u;original.m[p+4u]=0u;}
    original.m[slot]=0u;original.m[slot+4u]=0u;
    OriginalOwnerRegistry seed(original,observer);
    if(scenario&1u)seed.SetOwnerReference(slot,a);
    if(scenario&2u)seed.SetOwnerReference(slot+4u,a);
    if(scenario&4u)RegisterOriginalOwner(b,1u,c,seed);
    const U owner=scenario<8u?0u:(scenario<16u?a:b);
    original.calls=0;original.requests.clear();
    Values expected=original;OriginalOwnerRegistry reference(expected,observer);
    reference.SetOwnerReference(slot,owner);
    for(U fail=1u;fail<=expected.calls;++fail){
      Values actual=original;actual.fail=fail;OriginalOwnerRegistry registry(actual,observer);
      check(!TrySetOriginalOwnerReference(slot,owner,registry));
      check(actual.calls==fail&&actual.m==original.m&&actual.live==original.live);
      ++assignment_failures;
    }
    Values actual=original;OriginalOwnerRegistry registry(actual,observer);
    check(TrySetOriginalOwnerReference(slot,owner,registry));
    check(actual.m==expected.m&&actual.live==expected.live&&actual.requests==expected.requests);
    ++assignments;
  }
  check(assignments==24u&&assignment_failures==40u);
  Values invalid;invalid.m={{a+4u,0u},{slot,a}};
  OriginalOwnerRegistry registry(invalid,observer);
  const auto before=invalid.m;
  check(!TrySetOriginalOwnerReference(slot,b,registry));
  check(!TrySetOriginalOwnerReference(0u,b,registry));
  check(invalid.m==before&&invalid.calls==0u&&invalid.live.empty());
}
