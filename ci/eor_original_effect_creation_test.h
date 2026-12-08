#pragma once
#include "eor_original_effect_creation.h"
#include <cstdlib>
#include <map>

inline void TestOriginalEffectCreation(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  struct Ops{
    std::map<U,U> m,live;U probes=0,notifications=0,loads=0,hotpoints=0,indices=0,matrices=0,activations=0,world_events=0,spatial=0,virtuals=0;
    bool available=true,fail_list=false,fail_component=false;
    static void Check(bool b){if(!b)std::abort();}
    U ReadByte(U a){return m.at(a);}
    U ReadWord(U a){U v=0;for(U i=0;i<4u;++i)v=(v<<8u)|ReadByte(a+i);return v;}
    void WriteByte(U a,U v){m[a]=v&255u;}
    void WriteWord(U a,U v){for(U i=0;i<4u;++i)WriteByte(a+i,v>>(24u-8u*i));}
    U AllocateVmValue(U n,U b){Check((n==448u&&b==24u)||(n==4u&&b==4u)||(n==160u&&b==1u));if((n==4u&&fail_list)||(n==160u&&fail_component))return 0u;const U p=n==448u?0x20000u:n==4u?0x30000u:0x31000u;Check(!live.contains(p));live[p]=n;for(U i=0;i<n;++i)WriteByte(p+i,0xabu);return p;}
    void NotifyOriginalEffectObject(U p,U e){Check(p==0x20000u&&e==6u);++notifications;}
    void SetOriginalEffectCategory(U,U,U){std::abort();}
    U CallOriginalEffectResourceProbe(U f,U service,U table,U id,U a,U b,U c,U d){Check(f==0x1111u&&service==0x50000u&&table==0x82e7ba00u&&id==0x1234u&&a==0x700cu&&b==0x7008u&&c==0x7004u&&d==0x7000u);++probes;for(U x:{a,b,c,d})WriteWord(x,0u);return available?0x101u:0x100u;}
    void CallOriginalEffectVirtualWord(U f,U p,U a){Check(p==0x20000u);if(f==0x2222u)Check(a==128u);else {Check(f==0x3333u&&(a==0x7100u||a==0x7200u));
      Check(ReadWord(a+48u)==0x40000000u&&ReadWord(a+52u)==0xc0400000u&&ReadWord(a+56u)==0x40800000u&&ReadWord(a+60u)==0x3f800000u);
      Check(ReadWord(a+12u)==0x3e800000u&&ReadWord(a+28u)==0x3e800000u&&ReadWord(a+44u)==0x3e800000u);
      Check(!ReadWord(a+16u)&&ReadWord(a+20u)==0x3f800000u&&!ReadWord(a+24u));++matrices;}++virtuals;}
    void LoadOriginalEffectResource(U p,U id){Check(p==0x20000u&&id==0x1234u&&virtuals==1u);++loads;}
    void AttachOriginalEffectHotpoint(U p,U owner,U id,U flag){Check(p==0x20000u&&owner==0x60000u&&id==0x5678u&&flag==3u);++hotpoints;}
    void AttachOriginalEffectIndex(U p,U owner,U index,U flag){Check(p==0x20000u&&owner==0x60000u&&index==0xffffffffu&&flag==3u);++indices;}
    void InsertOriginalWorldCategory(U,U){std::abort();}
    void InsertOriginalWorldSpatial(U manager,U p){Check(manager==0x40000u&&p==0x20000u);++spatial;}
    void RemoveOriginalWorldPrimary(U,U){std::abort();}
    void DetachOriginalWorldParent(U){std::abort();}
    void AttachOriginalWorldChild(U,U){std::abort();}
    void CallOriginalWorldActivate(U f,U p,U manager){Check(f==0x4444u&&p==0x20000u&&manager==0x40000u&&ReadWord(p+96u)==manager);++activations;}
    void NotifyOriginalWorldObject(U p,U event){Check(p==0x20000u&&event==3u&&activations==1u);++world_events;}
  };
  const auto check=Ops::Check;
  constexpr U p=0x20000u,req=0x1000u,mgr=0x40000u;
  const auto seed=[=](Ops& o){
    for(auto [a,v]:std::initializer_list<std::pair<U,U>>{{0x820005a0u,0u},{0x82000428u,0x3f800000u},{0x820006e4u,0x7f7fffffu},{0x82e67ee0u,0u},{0x82e67ee4u,0u},{0x82e67ee8u,0u},{0x82e67b50u,0xffffffffu},{0x82e77c2cu,0xffffffffu},{0x82e77c38u,99u},{0x82e72ddcu,0x50000u},{0x50000u,0x51000u},{0x51050u,0x1111u},{0x820692e8u+188u,0x2222u},{0x820692e8u+304u,0x3333u},{0x820692e8u+380u,0x4444u},{req,0x1234u},{req+4u,mgr},{req+44u,0x3f400000u},{0x60010u,0u},{0x60060u,mgr},{0x82e68554u,0u},{mgr+492u,0u},{mgr+496u,0u},{mgr+512u,0u}})o.WriteWord(a,v);
    o.WriteWord(0x820037f0u,0x3a83126fu);o.WriteWord(0x820064b0u,0x3f7fbe77u);
    for(U i=0;i<16u;++i)o.WriteWord(0x82e67e90u+4u*i,0x3e800000u);
    for(U i=0;i<6u;++i)o.WriteWord(0x82e3109cu+4u*i,(i==1u||i==5u)?0x3f800000u:0u);
    o.WriteWord(req+8u,0x40000000u);o.WriteWord(req+12u,0xc0400000u);o.WriteWord(req+16u,0x40800000u);
    o.WriteWord(req+20u,0u);o.WriteWord(req+24u,0x3f800000u);o.WriteWord(req+28u,0u);
    o.WriteByte(req+50u,3u);
  };
  for(U path=0;path<4u;++path)for(U mode=0;mode<8u;++mode){
    Ops o;seed(o);o.available=(mode&1u)==0u;const U count=mode&2u?100u:99u,flag=mode&4u?2u:0u;
    o.WriteWord(0x82e77c38u,count);o.WriteByte(req+48u,flag);o.WriteByte(req+49u,3u);
    o.WriteWord(req+32u,path?0x60000u:0u);o.WriteWord(req+36u,path==1u?0x5678u:0u);o.WriteWord(req+40u,path==2u?0xffffffffu:0xfffffffeu);
    const U r=CreateOriginalEffectNative(req,{0x7000u,0x7100u,0x7200u},o);
    check(o.probes==1u);
    if(!o.available||(flag&&count>=100u)){check(!r&&o.live.empty()&&!o.loads&&!o.activations);continue;}
    check(r==p&&o.live.size()==3u&&o.live.at(p)==448u&&o.live.at(0x30000u)==4u&&o.live.at(0x31000u)==160u);
    check(o.ReadWord(p)==0x820692e8u&&o.ReadWord(p+176u)==0x31000u&&o.ReadWord(p+224u)==0x30000u&&!o.ReadWord(0x30000u));
    check(o.ReadWord(p+408u)==p&&o.ReadWord(p+420u)==p&&o.ReadByte(p+192u)==0x90u&&o.ReadWord(p+216u)==0x3f400000u);
    check(!o.ReadWord(0x82e67b50u)&&!o.ReadWord(0x82e77c2cu)&&o.ReadWord(0x82e77c38u)==count+1u&&o.notifications==1u);
    check(o.ReadWord(0x31000u)==0x82069294u&&o.ReadWord(0x31000u+144u)==mgr&&o.ReadWord(0x31000u+12u)==0xababababu&&o.ReadByte(p+193u)==0xabu);
    check(o.ReadWord(mgr+492u)==p&&o.ReadWord(mgr+496u)==p&&o.ReadWord(p+100u)==p&&o.ReadWord(p+96u)==mgr&&o.activations==1u&&o.world_events==1u&&o.spatial==1u);
    check(o.loads==1u&&o.hotpoints==U(path==1u)&&o.indices==U(path==2u)&&o.matrices==U(path==0u||path==3u)&&o.virtuals==1u+o.matrices);
  }
  // Constructor alone tolerates either optional allocation failing; the
  // complete creation path must NOT be invoked with missing inner blocks.
  for(U mode=0;mode<4u;++mode){Ops o;seed(o);o.fail_list=bool(mode&1u);o.fail_component=bool(mode&2u);o.AllocateVmValue(448u,24u);check(InitializeOriginalEffectInstance(p,o)==p);check(o.ReadWord(p+224u)==(o.fail_list?0u:0x30000u)&&o.ReadWord(p+176u)==(o.fail_component?0u:0x31000u));check(o.live.size()==1u+U(!o.fail_list)+U(!o.fail_component));}
}
