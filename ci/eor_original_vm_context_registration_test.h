#pragma once
#include "eor_original_vm_context_registration.h"
#include "eor_original_vm_context_lookup.h"
#include "eor_original_vm_context_game_builders.h"
#include "eor_original_owner_registry.h"
#include <map>
#include <cstdlib>

inline void TestOriginalVmContextRegistration(){
  using namespace hulk::eor::source_fields;using U=std::uint32_t;
  const auto check=[](bool b){if(!b)std::abort();};
  struct Values{
    std::map<U,U> m,live;U next=0x10000u;
    U ReadWord(U p){return m.at(p);} U ReadByte(U p){return ReadWord(p)&255u;}
    void WriteWord(U p,U v){m[p]=v;} void WriteByte(U p,U v){m[p]=v&255u;}
    U AllocateVmValue(U n,U bucket){if(n!=bucket)std::abort();const auto p=next;next+=32u;live[p]=n;for(U i=0;i<n;i+=4u)m[p+i]=0u;return p;}
    void ReleaseVmValue(U p,U n,U bucket){if(n!=bucket||live.at(p)!=n)std::abort();live.erase(p);for(U i=0;i<n;i+=4u)m.erase(p+i);}
  } values;
  struct Observer{void operator()(U,U,U,U){std::abort();}} observer;
  using Registry=OriginalOwnerRegistry<Values,Observer>;
  Registry registry(values,observer);
  struct Ops{
    Values& v;Registry& registry;U factories=0u,builds=0u;
    U ReadWord(U a){return v.ReadWord(a);} U ReadByte(U a){return v.ReadByte(a);} void WriteWord(U a,U x){v.WriteWord(a,x);} void WriteByte(U a,U x){v.WriteByte(a,x);}
    U CreateContextAttribute(U method){if(method!=0x12345678u)std::abort();++factories;return 0x9000u;}
    void BindContextOwnerSlot(U slot,U owner){registry.SetOwnerReference(slot,owner);}
    void ResetContextOwnerSlot(U slot){registry.ResetOwnerReference(slot);}
    void InvokeContextAttributeBuilder(U method,U frame){if(method!=0x82187260u)std::abort();U p=0,n=0;if(!FindOriginalOwnerEntry(0x4000u,0u,frame+12u,p,n,registry))std::abort();++builds;BuildOriginalContextIsTargeting(frame,*this);}
  } ops{values,registry};
  for(U i=0;i<256u;++i){U v=i;for(unsigned j=0;j<8;++j)v=(v>>1)^((v&1u)?0xedb88320u:0u);values.m[0x82e30c68u+4u*i]=v;}
  InitializeOriginalVmTypeTablesStartup(ops);check(values.ReadWord(0x82ed2838u)==20u&&values.ReadWord(0x82ed21c0u)==0x82ed29ccu);
  values.WriteWord(0x82ed29ccu,0x12345678u);values.WriteWord(0x82e51e3cu,0u);
  const char group[]="BrucePickup",name[]="IsTargeting";for(U i=0;i<sizeof group;++i)values.m[0x1000u+i]=static_cast<unsigned char>(group[i]);for(U i=0;i<sizeof name;++i)values.m[0x1100u+i]=static_cast<unsigned char>(name[i]);
  values.m.insert({{0x1200u,122u},{0x1201u,0u},{0x1300u,98u},{0x2000u,0x1100u},{0x2004u,0x82187260u},{0x2008u,0x1200u},{0x200cu,0x1300u},{0x2010u,0u},{0x3000u,0u},{0x4000u,0x5000u},{0x4004u,0u},{0x6000u+72u,0x4000u},{0x6000u+180u,0u},{0x7000u+8u,0u},{0x7000u+12u,0u},{0x8000u,0u}});
  RegisterOriginalContextGroup(0x1000u,0x3000u,0x2000u,ops);
  values.WriteWord(0x7000u,HashOriginalContextAttributeName(0x1100u,ops));
  check(FindOriginalContextAttributeRecord(values.ReadWord(0x3000u),0x7000u,0x7100u,ops));
  check(values.ReadWord(0x7100u)==0x82187260u&&values.ReadWord(0x710cu)==0x82ed29ccu);
  registry.SetOwnerReference(0x8000u,0x4000u);
  const auto association=values.ReadWord(0x4004u);U primary=0,index=0;check(FindOriginalOwnerEntry(0x4000u,0u,0x8000u,primary,index,registry));
  for(U i=0;i<128u;++i){
    values.WriteWord(0x4000u+1408u,i%2u?0x87654321u:0u);
    check(MaterializeOriginalContextAttribute(0x6000u,0x7100u,0x7000u,0x7200u,ops)==0x9000u);
    check(values.ReadByte(0x900cu)==i%2u&&!values.ReadWord(0x720cu)&&values.ReadWord(0x4004u)==association);
    U p=0,n=0;check(!FindOriginalOwnerEntry(0x4000u,0u,0x720cu,p,n,registry));
    check(FindOriginalOwnerEntry(0x4000u,0u,0x8000u,p,n,registry)&&p==primary&&n==index&&values.live.size()==3u);
  }
  registry.ResetOwnerReference(0x8000u);check(!values.ReadWord(0x4004u)&&values.live.empty()&&ops.factories==128u&&ops.builds==128u);
}
