#pragma once
#include "eor_original_owner_registry_guarded.h"
#include <array>
#include <cstdlib>

// Caller owns an initialized nonmoving value pool and exclusive scratch.
// All references and owners are live for the entire test.
template<class Values,class Sweep>
void TestOriginalOwnerRegistryPool(Values& values,Sweep sweep,std::uint32_t base){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  const auto check=[](bool b){if(!b)std::abort();};
  constexpr U count=320u;
  const U a=base,b=base+8u,cursor=base+16u,slots=base+32u;
  U notifications=0;
  // Mode 2 observer is deliberately external; no invented game callback.
  auto observer=[&](U method,U target,U owner,U mode){check(method==0x12345678u&&target==b&&owner==a&&mode==2u);++notifications;};
  OriginalOwnerRegistry registry(values,observer);
  const U vtable=slots+4u*count;
  values.WriteWord(vtable+40u,0x12345678u);
  for(U cycle=0;cycle<8u;++cycle){
    for(U owner:{a,b}){values.WriteWord(owner,vtable);values.WriteWord(owner+4u,0u);}
    for(U i=0;i<count;++i){values.WriteWord(slots+4u*i,0u);check(TrySetOriginalOwnerReference(slots+4u*i,a,registry));}
    check(TryRegisterOriginalOwner(a,2u,b,registry));
    std::array<U,count> primary{},secondary{};
    for(U i=0;i<count;++i)check(FindOriginalOwnerEntry(a,0u,slots+4u*i,primary[i],secondary[i],registry));
    // Free alternating pairs, trim partially live slabs, verify surviving
    // addresses and keys before repopulating and performing owner teardown.
    for(U i=0;i<count;i+=2u)registry.ResetOwnerReference(slots+4u*i);
    sweep();
    for(U i=1;i<count;i+=2u){U p=0,n=0;check(FindOriginalOwnerEntry(a,0u,slots+4u*i,p,n,registry)&&p==primary[i]&&n==secondary[i]);check(values.ReadWord(p+24u)==slots+4u*i&&values.ReadWord(n+24u)==p);}
    for(U i=0;i<count;i+=2u)check(TrySetOriginalOwnerReference(slots+4u*i,b,registry));
    DestroyOriginalOwner(a,cursor,registry);
    for(U i=0;i<count;++i)check(values.ReadWord(slots+4u*i)==((i&1u)?0u:b));
    DestroyOriginalOwner(b,cursor,registry);
    for(U i=0;i<count;++i)check(!values.ReadWord(slots+4u*i));
    check(!values.ReadWord(a+4u)&&!values.ReadWord(b+4u));sweep();
  }
  check(notifications==8u);
}
