#pragma once
#include "eor_original_owner_registry.h"
#include <map>
#include <array>
#include <cstdlib>

inline void TestOriginalOwnerRegistry(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  struct Values{
    std::map<U,U> m,live;U next=0x10000u,allocated=0,released=0;
    U ReadWord(U a){return m.at(a);} U ReadByte(U a){return ReadWord(a)&255u;}
    void WriteWord(U a,U v){m.at(a)=v;} void WriteByte(U a,U v){WriteWord(a,v&255u);}
    U AllocateVmValue(U n,U b){if(n!=b||(n!=20u&&n!=28u))std::abort();const auto p=next;next+=32u;live.emplace(p,n);for(U i=0;i<n;i+=4u)m.emplace(p+i,0xdeadbeefu);++allocated;return p;}
    void ReleaseVmValue(U p,U n,U b){if(n!=b||live.at(p)!=n)std::abort();live.erase(p);for(U i=0;i<n;i+=4u)m.erase(p+i);++released;}
  } values;
  const auto check=[](bool b){if(!b)std::abort();};
  constexpr U a=0x1000u,b=0x1100u,cursor=0x3000u;
  const std::array<U,3> slots{0x2000u,0x2004u,0x2008u};
  for(U p:{a,b}){values.m[p]=0x9000u;values.m[p+4u]=0u;}
  values.m[0x9028u]=0x12345678u;
  for(U p:slots)values.m[p]=0u;
  for(U i=0;i<16u;i+=4u)values.m[cursor+i]=0u;
  U notifications=0u;
  auto observer=[&](U method,U target,U owner,U mode){check(method==0x12345678u&&target==b&&owner==a&&mode==2u);++notifications;};
  OriginalOwnerRegistry registry(values,observer);
  auto found=[&](U owner,U mode,U target){U p=0u,n=0u;return FindOriginalOwnerEntry(owner,mode,target,p,n,registry);};
  for(unsigned repeat=0;repeat<128u;++repeat){
    for(U p:slots){registry.SetOwnerReference(p,a);check(found(a,0u,p)&&values.ReadWord(p)==a);}
    registry.SetOwnerReference(slots[0],a);check(found(a,0u,slots[0]));
    registry.SetOwnerReference(slots[1],b);check(!found(a,0u,slots[1])&&found(b,0u,slots[1]));
    registry.ResetOwnerReference(slots[2]);registry.ResetOwnerReference(slots[2]);check(!found(a,0u,slots[2]));
    RegisterOriginalOwner(a,2u,b,registry);RegisterOriginalOwner(a,2u,b,registry);
    check(found(a,2u,b)&&found(b,1u,a));UnregisterOriginalOwner(a,2u,b,registry);check(found(a,2u,b)&&found(b,1u,a));
    DestroyOriginalOwner(a,cursor,registry);check(values.ReadWord(a+4u)==0u&&values.ReadWord(slots[0])==0u&&!found(b,1u,a));
    check(values.ReadWord(slots[1])==b&&found(b,0u,slots[1]));
    DestroyOriginalOwner(b,cursor,registry);check(values.ReadWord(b+4u)==0u&&values.ReadWord(slots[1])==0u);
    check(values.live.empty()&&values.allocated==values.released);
    values.WriteWord(a,0x9000u);values.WriteWord(b,0x9000u);
  }
  check(notifications==128u);
}
