#pragma once
#include "eor_original_world_registration.h"
#include <cstdlib>
#include <map>

inline void TestOriginalWorldRegistration(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  struct Ops{
    std::map<U,U> m,live;U next=0x60000u,category=0,spatial=0,activated=0,notified=0,attached=0,detached=0,removed=0;
    bool fail=false;
    static void Check(bool b){if(!b)std::abort();}
    U ReadWord(U a){return m.at(a);}
    U ReadByte(U a){return ReadWord(a)&255u;}
    void WriteWord(U a,U v){m[a]=v;}
    U AllocateVmValue(U n,U b){Check(n==12u&&b==12u);if(fail)return 0u;const auto p=next;next+=16u;live[p]=n;return p;}
    void InsertOriginalWorldCategory(U a,U b){Check(a==0x30000u&&b==0x20000u);++category;}
    void InsertOriginalWorldSpatial(U a,U b){Check(a==0x30000u&&(b==0x20000u||b==0x21000u));++spatial;}
    void RemoveOriginalWorldPrimary(U a,U b){Check(a==0x30000u&&b==0x21000u);++removed;}
    void DetachOriginalWorldParent(U p){Check(p==0x20000u);++detached;WriteWord(p+116u,0u);}
    void AttachOriginalWorldChild(U a,U b){Check(a==0x50000u&&b==0x20000u);++attached;WriteWord(b+116u,a);}
    void CallOriginalWorldActivate(U f,U p,U mgr){Check(f==0x1111u&&mgr==0x30000u&&ReadWord(p+96u)==mgr);++activated;}
    void NotifyOriginalWorldObject(U p,U event){Check(event==3u&&ReadWord(p+96u)==0x30000u);++notified;}
  };
  constexpr U p=0x20000u,child=0x21000u,mgr=0x30000u,children=0x40000u;
  const auto check=Ops::Check;
  for(U mode=0;mode<8u;++mode){
    Ops o;o.fail=bool(mode&1u);
    o.m={{0x82e68554u,0u},{0x82e67e70u,77u},{0x820005a0u,0u},{0x82000a44u,0x3f000000u},
       {mgr+1808u,0u},{mgr+492u,0u},{mgr+496u,0u},{mgr+504u,0u},{mgr+512u,1u},
       {mgr+460u,0u},{mgr+464u,0u},{mgr+468u,0u},
       {p,0x51000u},{child,0x51000u},{0x5117cu,0x1111u},
       {p+16u,0x40010000u},{p+20u,1u},{p+96u,0xdeadbeefu},{p+116u,0u},{p+124u,children},{p+152u,0x3f800000u},{p+156u,1u},
       {children,child},{child+112u,0u},{child+16u,0u},{child+20u,0u},{child+96u,0u},{child+116u,p},{child+124u,0u},{child+152u,0x3f800000u},{child+156u,2u}};
    for(U object:{p,child})for(U i=128u;i<152u;i+=4u)o.WriteWord(object+i,0u);
    if(mode&2u)o.WriteWord(child+156u,77u);
    if(mode&4u)o.WriteWord(p+128u,0x41000000u);
    RegisterOriginalWorldObject(mgr,p,o);
    check(o.category==1u&&o.spatial==2u&&o.activated==2u&&o.notified==2u);
    check(o.ReadWord(mgr+492u)==p&&o.ReadWord(mgr+496u)==p&&o.ReadWord(p+100u)==child&&o.ReadWord(child+100u)==p&&o.ReadWord(p+104u)==child&&!o.ReadWord(child+104u));
    check(o.ReadWord(p+96u)==mgr&&o.ReadWord(child+96u)==mgr&&!o.ReadWord(children+4u));
    const bool pa=!(mode&4u),ca=!(mode&2u);const U n=U(pa)+U(ca);
    check(o.ReadWord(p+16u)==(pa?0x80000000u:0u)&&o.ReadWord(child+16u)==(ca?0x80000000u:0u));
    check(o.live.size()==(o.fail?0u:n));
    if(!o.fail&&n){const auto tail=o.ReadWord(mgr+504u);check(o.ReadWord(tail)==(pa?p:child));if(n==2u){const auto head=o.ReadWord(tail+4u);check(o.ReadWord(head)==child&&o.ReadWord(head+4u)==tail&&o.ReadWord(tail+8u)==head);}}
    RegisterOriginalWorldObject(mgr,p,o);check(o.activated==2u&&o.notified==2u);
  }
  // Special path: designate primary, reparent and register once.
  Ops o;o.m={{0x82e68554u,0x50000u},{0x820005a0u,0u},{mgr+1808u,child},{mgr+492u,0u},{mgr+496u,0u},{mgr+512u,0u},
    {p,0x51000u},{0x5117cu,0x1111u},{p+16u,0u},{p+20u,0u},{p+96u,0u},{p+116u,child},{p+124u,0u},{p+152u,0u}};
  SetOriginalWorldPrimary(mgr,p,o);check(o.removed==1u&&o.detached==1u&&o.attached==1u&&o.activated==1u&&o.ReadWord(mgr+1808u)==p&&o.ReadWord(p+116u)==0x50000u);
  SetOriginalWorldPrimary(mgr,p,o);check(o.activated==1u&&o.attached==1u);
}
