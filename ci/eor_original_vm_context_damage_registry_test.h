#pragma once
#include "eor_original_vm_context_damage_builders.h"
#include "eor_original_owner_registry.h"
#include <cstdlib>
#include <functional>
#include <map>
#include <vector>

// Native manager + real recovered dual-index registry, with a modeled
// source-address arena and explicit game notification/destructor boundary.
inline void TestOriginalVmContextDamageRegistry(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  const auto check=[](bool b){if(!b)std::abort();};
  struct Values{
    std::map<U,U> m,live;U next=0x10000u;
    U ReadWord(U p){return m.at(p);} U ReadByte(U p){return ReadWord(p)&255u;}
    void WriteWord(U p,U v){m[p]=v;}void WriteByte(U p,U v){m[p]=v&255u;}
    U AllocateVmValue(U n,U bucket){if(n!=bucket)std::abort();const auto p=next;next+=32u;live[p]=n;for(U i=0;i<n;i+=4u)m[p+i]=0u;return p;}
    void ReleaseVmValue(U p,U n,U bucket){if(n!=bucket||live.at(p)!=n)std::abort();live.erase(p);for(U i=0;i<n;i+=4u)m.erase(p+i);}
  } values;
  using Observer=std::function<void(U,U,U,U)>;Observer observer;
  using Registry=OriginalOwnerRegistry<Values,Observer>;Registry registry(values,observer);
  struct Ops{
    Values& v;Registry& registry;std::vector<U> prepared;
    U ReadWord(U p){return v.ReadWord(p);}void WriteWord(U p,U x){v.WriteWord(p,x);}
    void CallDamagePrepare(U f,U p,U m){if(f!=0x1234u||m!=0x3000u||!(ReadWord(p+16u)&0x10000u))std::abort();prepared.push_back(p);}
    void NotifyDamageOwner(U p,U mode){NotifyOriginalOwnerEntries(p,mode,0x8000u,registry);}
    void CallDamageDestroy(U,U){std::abort();}
    void ResetDamageOwnerSlot(U p){registry.ResetOwnerReference(p);}
  } ops{values,registry,{}};
  constexpr U frame=0x1000u,owner=0x2000u,manager=0x3000u,a=0x4000u,b=0x4400u,watch_a=0x5000u,watch_b=0x5400u,keep=0x6000u,child=0x6400u,vt=0x7000u,watch_vt=0x7400u,slot=owner+1420u;
  for(U p:{a,b,watch_a,watch_b}){values.WriteWord(p+4u,0u);values.WriteWord(p,vt);}
  values.m.insert({{frame+12u,owner},{slot,0u},{keep,0u},{manager+492u,a},{manager+496u,a},{manager+500u,0u},{manager+508u,1u},{a+16u,0u},{a+96u,manager},{a+100u,b},{a+104u,b},{a+124u,child},{b+16u,0u},{b+96u,manager},{b+100u,a},{b+104u,0u},{b+112u,0u},{b+124u,0u},{child,b},{child+4u,0u},{vt+384u,0x1234u},{watch_vt+40u,0x5678u}});
  values.WriteWord(watch_a,watch_vt);values.WriteWord(watch_b,watch_vt);
  registry.SetOwnerReference(slot,a);registry.SetOwnerReference(keep,a);
  RegisterOriginalOwner(a,5u,watch_a,registry);RegisterOriginalOwner(b,5u,watch_b,registry);
  U primary=0,index=0;check(FindOriginalOwnerEntry(a,0u,keep,primary,index,registry));
  std::vector<U> notified;
  observer=[&](U method,U target,U source,U mode){
    check(method==0x5678u&&mode==5u&&((target==watch_a&&source==a)||(target==watch_b&&source==b)));
    notified.push_back(source);
    // Original cursor repair must tolerate unregistering the current
    // pair, freeing its reciprocal association, and clearing the slot.
    UnregisterOriginalOwner(source,mode,target,registry);
    if(source==a)registry.ResetOwnerReference(slot);
  };
  check(TryBuildOriginalContextDamage(0x82164720u,frame,ops));
  check(ops.prepared==std::vector<U>{a,b}&&notified==ops.prepared);
  check(!values.ReadWord(slot)&&!values.ReadWord(manager+492u)&&!values.ReadWord(manager+496u));
  check(values.ReadWord(manager+500u)==a&&values.ReadWord(a+100u)==b&&values.ReadWord(a+104u)==b&&values.ReadWord(b+100u)==a&&!values.ReadWord(b+104u));
  check(!values.ReadWord(b+4u)&&!values.ReadWord(watch_a+4u)&&!values.ReadWord(watch_b+4u));
  U p=0,n=0;check(FindOriginalOwnerEntry(a,0u,keep,p,n,registry)&&p==primary&&n==index&&values.live.size()==3u);
  check(!values.ReadWord(values.ReadWord(a+4u)+16u)&&!values.ReadWord(child+4u));
  ReleaseOriginalDamageAttachment(a,ops);check(ops.prepared.size()==2u&&notified.size()==2u);
  registry.ResetOwnerReference(keep);check(!values.ReadWord(a+4u)&&values.live.empty());
}
