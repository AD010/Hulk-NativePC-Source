#pragma once
#include "eor_original_world_removal.h"
#include <cstdlib>
#include <map>
#include <vector>

inline void TestOriginalWorldRemoval(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  struct Ops{
    std::map<U,U> m,live;std::vector<U> events,spatial,freed;U physics=0;
    static void Check(bool b){if(!b)std::abort();}
    U ReadWord(U a){return m.at(a);}
    void WriteWord(U a,U v){m[a]=v;}
    void ReleaseVmValue(U p,U n,U b){Check(n==b&&live.at(p)==n);live.erase(p);freed.push_back(p);}
    void CallCivilianSwapBinary(U f,U p,U manager){Check(f==0x1111u&&manager==0x9000u&&(ReadWord(p+16u)&0x10000u));events.push_back(384u);}
    void NotifyCivilianObject(U p,U e){Check((p==0x2000u||p==0x2200u)&&e==5u);events.push_back(e);}
    void RemoveOriginalWorldPhysicsEntry(U a,U b){Check(a==0x9100u&&(b==0x2000u||b==0x2200u));++physics;}
    void RemoveOriginalWorldSpatialEntry(U a,U b){Check((a==0x906cu&&b==0x7100u)||(a==0x90d8u&&b==0x7200u));spatial.push_back(b);}
    void ClearOriginalObjectTree(U a){Check(a==0x7300u);}
    void CallOriginalWorldDeactivate(U f,U p,U a){Check(f==0x2222u&&a==0x9000u&&(ReadWord(p+96u)==0u||(ReadWord(p+16u)&0x40000000u)));events.push_back(388u);}
    void NotifyOriginalWorldObject(U p,U e){Check((p==0x2000u||p==0x2200u)&&e==4u);events.push_back(e);}
  };
  const auto check=Ops::Check;constexpr U p=0x2000u,other=0x2100u,child=0x2200u,mgr=0x9000u,props=0x6000u;
  for(U mode=0;mode<128u;++mode){
    Ops o;const bool pass=bool(mode&1u),suppressed=bool(mode&2u),deferred=bool(mode&4u),activation=bool(mode&8u),aux=bool(mode&16u),children=bool(mode&32u),direct=bool(mode&64u);
    const U flags=(suppressed?0x40000000u:0u)|(deferred?0x20000000u:0u)|(activation?0x80000000u:0u)|0x0a000000u;
    o.m={{mgr+508u,U(pass)},{mgr+492u,deferred?0u:p},{mgr+496u,deferred?0u:other},{mgr+500u,deferred?other:0u},{mgr+1808u,p},{mgr+1828u,0x9100u},{mgr+504u,activation?0xa000u:0u},{mgr+1824u,aux?0xb000u:0u},
      {p,0x5000u},{p+16u,flags},{p+96u,mgr},{p+100u,other},{p+104u,0u},{other+100u,p},{other+104u,p},{p+164u,0x7100u},{p+168u,0x7200u},{p+124u,props},{props,children?child:0u},{props+40u,aux?0x7300u:0u},{child+112u,0u},{child+16u,0x40000000u},
      {0x5000u+384u,0x1111u},{0x5000u+388u,0x2222u},{0xa000u,p},{0xa004u,0xa000u},{0xa008u,0u},{0xb000u,p},{0xb004u,0xb000u},{0xb008u,0u}};
    if(activation)o.live[0xa000u]=12u;
    if(aux){o.live[0xb000u]=12u;o.live[0x7300u]=8u;}
    const auto initial=o.m;const auto initial_live=o.live;
    if(direct)RemoveOriginalWorldObject(mgr,p,o);else RemoveOriginalDestroyedWorldObjectNative(mgr,p,o);
    if((!direct&&pass)||(suppressed&&(direct||!deferred))){check(o.m==initial&&o.live==initial_live&&o.events.empty());continue;}
    if(suppressed){check(o.ReadWord(p+16u)==(flags&~0x20000000u)&&o.ReadWord(other+100u)==other&&!o.ReadWord(other+104u)&&o.events.empty()&&o.live==initial_live);continue;}
    check(o.events==std::vector<U>{384u,5u,388u,4u}&&o.spatial==std::vector<U>{0x7100u,0x7200u}&&o.physics==1u);
    check(!o.ReadWord(mgr+1808u)&&o.ReadWord(other+100u)==other&&!o.ReadWord(other+104u)&&!o.ReadWord(mgr+492u));
    check(o.ReadWord(p+96u)==(pass?mgr:0u)&&o.ReadWord(p+16u)==(0x10000u|(pass?0x40000000u:0u)|(deferred?0x20000000u:0u)));
    check(o.live.empty()&&!o.ReadWord(mgr+504u)&&!o.ReadWord(mgr+1824u)&&!o.ReadWord(props+40u));
    check(o.freed.size()==U(activation)+2u*U(aux));
    if(children)check(!o.ReadWord(props+4u));
  }
  // Active child is also removed recursively, with no forced destruction.
  Ops o;o.m={{mgr+508u,0u},{mgr+492u,p},{mgr+496u,child},{mgr+1808u,p},{mgr+1828u,0u},{mgr+1824u,0u},{p,0x5000u},{child,0x5000u},{p+16u,0u},{child+16u,0u},{p+96u,mgr},{child+96u,mgr},{p+100u,child},{p+104u,0u},{child+100u,p},{child+104u,p},{p+124u,props},{props,child},{child+112u,0u},{child+124u,0u},{0x5000u+384u,0x1111u},{0x5000u+388u,0x2222u}};
  RemoveOriginalWorldObject(mgr,p,o);
  check(o.events==std::vector<U>{384u,5u,388u,4u,384u,5u,388u,4u}&&!o.ReadWord(mgr+492u)&&!o.ReadWord(mgr+496u)&&!o.ReadWord(p+96u)&&!o.ReadWord(child+96u)&&!o.ReadWord(props+4u));
}
