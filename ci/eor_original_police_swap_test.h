#pragma once
#include "eor_original_police_swap.h"
#include <cstdlib>
#include <map>

inline void TestOriginalPoliceSwap(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  struct Ops{
    std::map<U,U> m,live,refs;U next=0x60000u,notifications=0u,destructors=0u,deactivations=0u,resources=0u,registrations=0u;
    bool fail_node=false;
    static void Check(bool b){if(!b)std::abort();}
    U ReadWord(U a){return m.at(a);}
    U ReadHalf(U a){return ReadWord(a)>>16u;}
    U ReadByte(U a){return ReadWord(a)&255u;}
    void WriteWord(U a,U v){m[a]=v;}
    void WriteByte(U a,U v){m[a]=v&255u;}
    U AllocateVmValue(U n,U b){Check((n==1104u&&b==44u)||(n==56u&&b==3u)||(n==4u&&b==4u)||(n==12u&&b==12u));if(n==12u&&fail_node)return 0u;const auto p=next;next+=2048u;live[p]=n;return p;}
    void ReleaseVmValue(U p,U n,U b){Check(n==b&&live.at(p)==n&&!refs.contains(p));live.erase(p);}
    void SetOwnerReference(U a,U b){if(ReadWord(a))Check(refs.at(a)==ReadWord(a));refs.erase(a);if(b)refs[a]=b;WriteWord(a,b);}
    void ResetOwnerReference(U a){SetOwnerReference(a,0u);}
    U CallCivilianComponentGate(U){return 1u;}
    U ResolveCivilianComponentService(U){std::abort();}
    void CallCivilianComponentVirtual(U,U,U){std::abort();}
    U CallCivilianSwapWord(U f,U p){Check(f==0x2222u&&live.at(p)==1104u);return 0u;}
    void CallCivilianSwapVoid(U f,U p){Check(f==0x4444u&&p==0x20000u);++destructors;}
    void CallCivilianSwapBinary(U f,U p,U mgr){Check(f==0x5555u&&p==0x20000u&&mgr==0x30000u&&ReadWord(p+16u)&0x10000u);++deactivations;}
    void NotifyCivilianObject(U p,U id){Check((id==5u&&p==0x20000u)||(id==7u&&live.at(p)==1104u));++notifications;}
    void InitializeCivilianSwapResource(U p,U id){Check(id==0x1234u&&live.at(p)==1104u&&ReadWord(p+32u)==0x3f800000u);++resources;}
    void RegisterCivilianSwapWorld(U mgr,U p){Check(mgr==0x30000u&&live.at(p)==1104u&&resources==1u);++registrations;}
  } o;
  const auto check=Ops::Check;
  constexpr U owner=0x20000u,mgr=0x30000u,other=0x21000u,tracker=0x500ccu;
  o.m={{0x820005a0u,0u},{0x82000428u,0x3f800000u},{0x82001538u,0x3ecccccdu},{0x8204aa44u,0x38000000u},{0x82e67b50u,0u},{0x82e31088u,1u},{0x82e680c0u,0x8000u},{0x82076e44u,0x82715810u},{0x82075538u,0x827086a8u},{0x82008cc0u+304u,0x8217b310u},{0x82008cc0u+176u,0x2222u},
       {owner,0x42000u},{0x42000u,0x4444u},{0x42180u,0x5555u},{owner+96u,mgr},{owner+16u,0u},{owner+1460u,0u},{owner+1464u,0x1234u},{owner+436u,0x4242u},{0x82e4fe1cu,0x50000u},{tracker,0u},{tracker+4u,0u},
       {mgr+508u,1u},{mgr+492u,owner},{mgr+496u,other},{mgr+500u,0u},{owner+100u,other},{owner+104u,0u},{other+100u,owner},{other+104u,owner},{owner+124u,0u}};
  for(U i=0;i<64u;i+=4u)o.WriteWord(owner+32u+i,i%20u==0u?0x3f800000u:0u);
  for(U base:{0x82e4fce0u,0x82e4fcd8u,0x82e4fcd0u})for(U i=0;i<5u;++i)o.WriteByte(base+i,0u);
  SwapOriginalPoliceToCivilian(owner,1u,o);check(o.live.empty()&&!o.resources);
  o.WriteByte(owner+1460u,1u);SwapOriginalPoliceToCivilian(owner,1u,o);
  const U p=0x60000u,proxy=0x60800u,slot=0x61000u,node=0x61800u;
  check(o.live.size()==4u&&o.live.at(p)==1104u&&o.live.at(proxy)==56u&&o.live.at(slot)==4u&&o.live.at(node)==12u);
  check(o.ReadWord(tracker)==node&&o.ReadWord(tracker+4u)==1u&&o.ReadWord(node)==slot&&o.refs.at(slot)==p&&o.refs.at(p+772u)==0x4242u);
  check(o.ReadByte(owner+1461u)==1u&&o.ReadWord(owner+16u)==0x20010000u&&o.ReadWord(mgr+500u)==owner&&o.ReadWord(mgr+492u)==0u&&o.ReadWord(other+100u)==other&&!o.ReadWord(other+104u));
  check(o.deactivations==1u&&o.notifications==2u&&o.resources==1u&&o.registrations==1u&&!o.destructors);
  ReleaseOriginalSwapObject(owner,o);check(o.notifications==2u&&!o.destructors&&o.ReadWord(mgr+500u)==owner);
  o.fail_node=true;check(!TrackOriginalCivilianSwap(tracker,p,o)&&o.live.size()==4u&&o.refs.size()==2u&&o.ReadWord(tracker+4u)==1u);
  // Stand-in drain of the tracked list; actual world ownership remains external.
  o.ResetOwnerReference(slot);o.ReleaseVmValue(slot,4u,4u);o.ReleaseVmValue(node,12u,12u);o.ResetOwnerReference(p+772u);
  o.live.erase(proxy);o.live.erase(p);check(o.live.empty()&&o.refs.empty());
  o.WriteWord(owner+96u,0u);ReleaseOriginalSwapObject(owner,o);check(o.destructors==1u);
}
