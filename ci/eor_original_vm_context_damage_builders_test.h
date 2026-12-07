#pragma once
#include "eor_original_vm_context_damage_builders.h"
#include <array>
#include <cstdlib>
#include <vector>

inline void TestOriginalVmContextDamageBuilders(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  const auto check=[](bool b){if(!b)std::abort();};
  struct Ops{
    std::array<U,8192> mem{};std::vector<std::array<U,3>> events;
    U prepare_flag=0;bool disable_queue=false;
    U ReadWord(U a){if(a&3u)std::abort();return mem.at(a/4u);}
    void WriteWord(U a,U v){if(a&3u)std::abort();mem.at(a/4u)=v;}
    void CallDamagePrepare(U f,U p,U manager){if(f!=0x1234u||manager!=0x3000u||!(ReadWord(p+16u)&0x10000u))std::abort();events.push_back({1u,p,manager});WriteWord(p+16u,ReadWord(p+16u)|prepare_flag);}
    void NotifyDamageOwner(U p,U mode){if(mode!=5u)std::abort();events.push_back({2u,p,mode});if(disable_queue)WriteWord(0x3000u+508u,0u);}
    void CallDamageDestroy(U f,U p){if(f!=0x5678u)std::abort();events.push_back({3u,p,0u});}
    void ResetDamageOwnerSlot(U slot){events.push_back({4u,slot,ReadWord(slot)});WriteWord(slot,0u);}
  } ops;
  constexpr U frame=0x1000u,owner=0x2000u,manager=0x3000u,a=0x4000u,b=0x4400u,c=0x4800u,pending=0x5000u,childlist=0x6000u,vt=0x7000u,slot=owner+1420u;
  const auto setup=[&](U selected,bool queued){
    ops=Ops{};ops.WriteWord(frame+12u,owner);ops.WriteWord(slot,selected);ops.WriteWord(vt,0x5678u);ops.WriteWord(vt+384u,0x1234u);
    const U nodes[]={a,b,c};for(U i=0;i<3u;++i){const U n=nodes[i];ops.WriteWord(n,vt);ops.WriteWord(n+96u,manager);ops.WriteWord(n+100u,nodes[(i+2u)%3u]);ops.WriteWord(n+104u,i==2u?0u:nodes[i+1u]);}
    ops.WriteWord(manager+492u,a);ops.WriteWord(manager+496u,a);ops.WriteWord(manager+508u,1u);
    if(queued){ops.WriteWord(manager+500u,pending);ops.WriteWord(pending+100u,pending);}
  };
  const auto list=[&](U first,const std::vector<U>& expected){
    if(expected.empty()){check(!first);return;}
    check(first==expected.front()&&ops.ReadWord(first+100u)==expected.back());
    for(std::size_t i=0;i<expected.size();++i){const auto p=expected[i];check(ops.ReadWord(p+104u)==(i+1u==expected.size()?0u:expected[i+1u]));if(i)check(ops.ReadWord(p+100u)==expected[i-1u]);}
  };
  for(U selected:{a,b,c})for(bool queued:{false,true}){
    setup(selected,queued);check(TryBuildOriginalContextDamage(0x82164720u,frame,ops));check(!ops.ReadWord(slot));
    std::vector<U> active;for(U p:{a,b,c})if(p!=selected)active.push_back(p);
    list(ops.ReadWord(manager+496u),active);check(ops.ReadWord(manager+492u)==active.front());
    std::vector<U> deferred;if(queued)deferred.push_back(pending);deferred.push_back(selected);list(ops.ReadWord(manager+500u),deferred);
    check(ops.ReadWord(selected+16u)==0x20010000u&&ops.events==std::vector<std::array<U,3>>{{1u,selected,manager},{2u,selected,5u},{4u,slot,selected}});
    ops.events.clear();ReleaseOriginalDamageAttachment(selected,ops);check(ops.events.empty());list(ops.ReadWord(manager+500u),deferred);
  }
  setup(b,true);ops.WriteWord(b+124u,childlist);ops.WriteWord(childlist,a);ops.WriteWord(a+112u,c);
  ops.WriteWord(c+124u,childlist+16u);ops.WriteWord(childlist+16u,b); // already marked parent stops recursion
  check(TryBuildOriginalContextDamage(0x8244b190u,frame,ops));check(!ops.ReadWord(manager+492u)&&!ops.ReadWord(manager+496u));
  list(ops.ReadWord(manager+500u),{pending,b,a,c});check(!ops.ReadWord(childlist+4u)&&!ops.ReadWord(childlist+20u));
  check(ops.events.size()==7u&&ops.events.back()==std::array<U,3>{4u,slot,b});
  setup(a,false);ops.WriteWord(a+96u,0u);check(TryBuildOriginalContextDamage(0x82162ca0u,frame,ops));check(ops.events==std::vector<std::array<U,3>>{{3u,a,0u},{4u,slot,a}});
  setup(a,false);ops.disable_queue=true;check(TryBuildOriginalContextDamage(0x82162ca0u,frame,ops));check(ops.events==std::vector<std::array<U,3>>{{1u,a,manager},{2u,a,5u},{3u,a,0u},{4u,slot,a}});
  setup(a,false);ops.prepare_flag=0x20000000u;check(TryBuildOriginalContextDamage(0x82162ca0u,frame,ops));check(!ops.ReadWord(manager+500u)&&ops.events.size()==3u);
  setup(0u,false);check(TryBuildOriginalContextDamage(0x82162ca0u,frame,ops));check(ops.events==std::vector<std::array<U,3>>{{4u,slot,0u}});
  struct Restricted{} restricted;check(!TryBuildOriginalContextDamage(0x82162ca0u,0u,restricted));
  check(!TryBuildOriginalContextDamage(0xffffffffu,0u,ops));
}
