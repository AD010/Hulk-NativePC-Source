#pragma once
#include "eor_original_vm_context_police_swap.h"
#include <cstdlib>
#include <map>
#include <vector>

inline void TestOriginalVmContextPoliceSwap(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  struct Ops{
   std::map<U,U> m;std::vector<U> t;U mode=0,next=0x61000u,acquired=0,released=0;bool available=true;
   static bool priv(U a){return a>=0x70000000u&&a<0x80000000u;}
   void ev(U a,U b,U c=0,U d=0){t.insert(t.end(),{a,b,c,d});}
   U ReadWord(U a){auto v=m.at(a);if(!priv(a))ev(1,a,v);return v;}
   U ReadByte(U a){auto v=m.at(a)&255u;if(!priv(a))ev(2,a,v);return v;}
   U ReadHalf(U a){auto v=m.at(a)>>16u;ev(11,a,v);return v;}
   void WriteWord(U a,U v){m[a]=v;if(!priv(a))ev(3,a,v);}
   void WriteByte(U a,U v){m[a]=v&255u;if(!priv(a))ev(4,a,v&255u);}
   U AllocateVmValue(U n,U b){U p=n==1104u?0x3000u:n==56u?0x10000u:n==4u?0x60000u:n==52u?0x60800u:mode&32u?0u:next; if(n==12u)next+=16u;ev(5,n,b,p);return p;}
   void CallOriginalCivilianResourceReady(U f,U p){ev(8,f,p);}
   U CallCivilianComponentGate(U p){ev(8,0x8212b100u,p);return mode&1u?1u:0u;}
   U CallOriginalCivilianResourceClock(U f,U p,U context){ev(8,f,p,context);return 0x3fa00000u;}
   void PrepareOriginalCivilianObject(U p){ev(8,0x825bc038u,p);}
   void ReleaseOriginalCivilianResource(U p){ev(8,0x825cbfd0u,p);}
   void RetainOriginalCivilianResource(U p){ev(8,0x825cc048u,p);}
   void RemoveOriginalCivilianParentIndex(U g,U n){ev(8,0x826dc9c8u,g,n);}
   U InsertOriginalCivilianParentIndex(U g,U parent,U id,U p,U flag){ev(8,0x826dcb80u,g,parent);ev(9,id,p,flag);return 0x7777u;}
   U LoadOriginalCivilianResource(U g,U id,U a,U b){ev(8,0x825b7318u,g,id);ev(9,a,b);return id==0x12345678u?0x80000u:0x80100u;}
   void BuildOriginalCivilianResourceView(U view,U resource){ev(8,0x825b3e20u,view,resource);bool second=resource==0x80100u; m[view]=0x40u;m[view+4u]=second?0x83100u:0x83000u;m[view+8u]=0xffffffffu;m[view+12u]=second?0xa1000u:0xa0000u;}
   void CallOriginalCivilianAnimationCommand(U f,U p,U a){ev(8,f,p,a);for(U i=0;i<20u;i+=4u)ev(10,i,m.at(a+i));}
   void CallOriginalCivilianAnimationWord(U f,U p,U a){ev(8,f,p,a);}
   U TrackOriginalCivilianResource(U t,U p){ev(8,0x82138290u,t,p);return 0x5555u;}
   void SelectOriginalCivilianAnimation(U p,U id){ev(8,0x8270a3f8u,p,id);}
   void UpdateOriginalCivilianCategory(U g,U p,U flags){ev(8,0x825e39a0u,g,p);ev(9,flags);m[p+20u]=flags;}
   U ResolveCivilianComponentService(U a){ev(8,0x8214ff80,a);return mode&2u?0x5000u:0u;}
   void CallCivilianComponentVirtual(U f,U a,U b){ev(8,f,a,b);}
   U CallCivilianSwapWord(U f,U a){ev(8,f,a);return mode&8u?0x40000u:0u;}
   void CallCivilianSwapVoid(U f,U a){ev(8,f,a);}
   void CallCivilianSwapBinary(U f,U a,U b){ev(8,f,a,b);}
   void NotifyCivilianObject(U a,U b){ev(8,0x826c9458,a,b);}
   void ResetOwnerReference(U a){ev(8,0x826b3960,a);m[a]=0;}
   void ReleaseVmValue(U a,U b,U c){ev(6,a,b,c);}
   void SetOwnerReference(U a,U b){ev(8,0x826b39b8,a,b);m[a]=b;}
   void InsertOriginalWorldCategory(U a,U b){ev(8,0x825e3820,a,b);}
   void InsertOriginalWorldSpatial(U a,U b){ev(8,0x825e4030,a,b);}
   void RemoveOriginalWorldPrimary(U a,U b){ev(8,0x825e5b88,a,b);}
   void DetachOriginalWorldParent(U a){ev(8,0x825b8950,a);m[a+116u]=0u;}
   void AttachOriginalWorldChild(U a,U b){ev(8,0x825bc430,a,b);m[b+116u]=a;}
   void CallOriginalWorldActivate(U f,U a,U b){ev(8,f,a,b);}
   void NotifyOriginalWorldObject(U a,U b){ev(8,0x826c9458,a,b);}
   std::optional<OriginalCivilianSwapScratch> AcquireOriginalCivilianSwapScratch(){if(!available)return std::nullopt;++acquired;return OriginalCivilianSwapScratch{0x7000ff40u,0x7000ff20u};}
   void ReleaseOriginalCivilianSwapScratch(OriginalCivilianSwapScratch s){if(s.view!=0x7000ff40u||s.animation!=0x7000ff20u)std::abort();++released;}
  };
  const auto check=[](bool b){if(!b)std::abort();};
  constexpr U owner=0x20000u,mgr=0x30000u,other=0x21000u,p=0x3000u;
  // Two real handler identities, zero/nonzero resource ID, gate, and
  // node allocation failure. All concrete external services are modeled.
  for(U mode=0;mode<8u;++mode){
    Ops o;o.mode=(mode&1u)|((mode&2u)?32u:0u);
    const U id=(mode&4u)?0u:0x12345678u;
    o.m={{0x100cu,owner},{0x820005a0u,0u},{0x82000428u,0x3f800000u},{0x82001538u,0x3ecccccdu},{0x8204aa44u,0x38000000u},{0x82000a44u,0x3f000000u},{0x820006e4u,0x7f7fffffu},{0x82e31118u,1u},{0x82e3111cu,2u},{0x82e31120u,0u},
      {0x82e67b50u,0u},{0x82e31088u,0u},{0x82e680c0u,0x8000u},{0x82e5aa94u,0x9000u},{0x9004u,0u},{0x82076e44u,0x82715810u},{0x82075538u,0x827086a8u},
      {0x82008cc0u+304u,0x8217b310u},{0x82008cc0u+176u,0x2222u},{0x82008cc0u+124u,0x6666u},{0x82008cc0u+380u,0xaaaau},{0x82075508u+44u,0x8888u},{0x82075508u+52u,0x9999u},
      {owner,0x42000u},{0x42000u,0x4444u},{0x42180u,0x5555u},{owner+96u,mgr},{owner+16u,0u},{owner+1460u,0u},{owner+1464u,id},{owner+436u,0x4242u},{0x82e4fe1cu,0x50000u},{0x500ccu,0u},{0x500d0u,0u},
      {mgr+508u,1u},{mgr+492u,owner},{mgr+496u,other},{mgr+500u,0u},{owner+100u,other},{owner+104u,0u},{other+100u,owner},{other+104u,owner},{owner+124u,0u},{mgr+512u,0u},{0x82e68554u,0u},
      {0x82e71760u,0x80000u},{0x80000u,0x81000u},{0x81010u,0x7777u},{0x82e4fd14u,255u},{0x8301cu,0x90001u},{0x8311cu,0x91001u},{0x90044u,0x7654u},{0x90048u,0x2345u},{0x90058u,0x4567u},{0x90070u,0u},
      {0xa0000u,0xa2001u},{0xa2000u,0xa3000u},{0xa3000u,0xa4000u},{0xa300cu,0u},{0xa1000u,0xa2101u},{0xa2100u,0xa3100u},{0xa3100u,0xa4100u},{0xa310cu,0u}};
    for(U i=0;i<64u;i+=4u)o.WriteWord(owner+32u+i,i%20u==0u?0x3f800000u:0u);
    for(U base:{0x82e4fce0u,0x82e4fcd8u,0x82e4fcd0u})for(U i=0;i<5u;++i)o.WriteByte(base+i,0u);
    const auto name=[&](U a,const char* s){for(;;++a,++s){o.WriteByte(a,static_cast<U>(*s));if(!*s)break;}};
    name(0x82008ed8u,"bruceclasslib::CivilianInfo");name(0x82008eb0u,"bruceclasslib::CivilianAnimations");name(0xa4000u,"bruceclasslib::CivilianInfo");name(0xa4100u,"bruceclasslib::CivilianAnimations");
    o.t.clear();o.available=false;
    check(!TryBuildOriginalContextPoliceSwap(0x821220d0u,0x1000u,o)&&o.t.empty()&&!o.acquired);
    o.available=true;
    check(!TryBuildOriginalContextPoliceSwap(0x82463860u,0x1000u,o)&&o.t.empty()&&!o.acquired);
    check(TryBuildOriginalContextPoliceSwap(0x82463858u,0x1000u,o)&&o.acquired==1u&&o.released==1u&&o.t.size()==8u);
    o.WriteByte(owner+1460u,1u);
    check(TryBuildOriginalContextPoliceSwap(0x821220d0u,0x1000u,o)&&o.acquired==2u&&o.released==2u);
    check(o.ReadWord(p)==0x82008cc0u&&o.ReadWord(p+96u)==mgr&&o.ReadWord(p+772u)==0x4242u&&o.ReadWord(p+32u)==0x3f800000u);
    check(o.ReadWord(owner+16u)==0x20010000u&&o.ReadByte(owner+1461u)==1u&&o.ReadWord(mgr+500u)==owner);
    check(o.ReadWord(mgr+492u)==p&&o.ReadWord(mgr+496u)==other&&o.ReadWord(other+100u)==p&&o.ReadWord(p+100u)==other&&o.ReadWord(p+104u)==0u&&o.ReadWord(other+104u)==p);
    if(id)check(o.ReadWord(p+228u)==0x83000u&&o.ReadWord(p+236u)==0x83100u&&o.ReadWord(p+244u)==0x80000u&&o.ReadWord(p+836u)==0x5555u&&o.ReadWord(p+20u)==0x00840000u);
    else check(!o.ReadWord(p+228u)&&!o.ReadWord(p+244u)&&!o.ReadWord(p+20u));
    if(!(mode&1u))check(o.ReadWord(0x60800u)==0x820050e0u&&o.ReadWord(0x60810u)==id&&o.ReadWord(0x6082cu)==0x3f800000u);
    if(mode&2u)check(!o.ReadWord(0x500ccu)&&!o.ReadWord(0x500d0u)&&!o.ReadWord(0x60000u)&&!o.ReadWord(0x9004u));
    else check(o.ReadWord(0x500d0u)==1u&&o.ReadWord(0x60000u)==p&&o.ReadWord(o.ReadWord(0x500ccu))==0x60000u);
  }
  struct Missing{U ReadWord(U){std::abort();}}missing;
  check(!TryBuildOriginalContextPoliceSwap(0x82463858u,0x1000u,missing));
}
