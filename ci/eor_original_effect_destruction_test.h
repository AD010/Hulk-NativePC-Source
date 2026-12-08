#pragma once
#include "eor_original_effect_event_composition.h"
#include <cstdlib>
#include <map>
#include <vector>

template<bool Composed=false,bool Integrated=false,bool Events=false,bool Descriptors=false> inline void TestOriginalEffectDestruction(){
  static_assert(!Integrated||Composed);static_assert(!Events||Integrated);static_assert(!Descriptors||Events);
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  struct Ops{
    std::map<U,U> m,live,refs;std::vector<U> queued;U destroyed=0,erased=0,notified=0,descriptor=0,events=0,world=0;
    static void Check(bool b){if(!b)std::abort();}
    U ReadWord(U a){if constexpr(Events)if(a>=0x7300u&&a<0x7400u)return m[a];return m.at(a);}
    U ReadByte(U a){return ReadWord(a)&255u;}
    void WriteWord(U a,U v){m[a]=v;}
    void WriteByte(U a,U v){m[a]=v&255u;}
    void WriteHalf(U a,U v){m[a]=(ReadWord(a)&65535u)|((v&65535u)<<16u);}
    U heap_locks=0,heap_unlocks=0,heap_lock=0;
    void LockVmHeap(U a,U timeout){Check(Descriptors&&!heap_lock&&timeout==0xffffffffu&&(a==0x82ed2cc8u+44u||a==0x82ed2cc8u+72u));heap_lock=a;++heap_locks;}
    void UnlockVmHeap(U a){Check(heap_lock==a);heap_lock=0u;++heap_unlocks;}
    U next=0xc000u,locks=0,event_next=0x10000u;bool locked=false;
    U AllocateVmValue(U n,U b){if constexpr(!Composed)std::abort();Check(n==b&&(n==8u||n==12u||(Events&&(n==20u||n==28u))));const auto a=n<=12u?next:event_next;if(n<=12u)next+=16u;else event_next+=32u;live[a]=n;return a;}
    void LockOriginalDisposal(U a,U b){Check(a==0x76c8u&&b==0xffffffffu&&!locked);locked=true;++locks;}
    void UnlockOriginalDisposal(U a){Check(a==0x76c8u&&locked);locked=false;}
    U QueryOriginalDisposalClass(U f,U p){Check(locked&&((f==0x8216d450u&&p==0x7200u)||(f==0x5555u&&p==0x6000u)));return 0u;}
    void GrowOriginalDisposalCommands(U,U){std::abort();}
    void CallOriginalDisposalDelete(U f,U p){Check(f==0x6666u&&p==0x6000u&&live.at(p)==256u);live.erase(p);}
    void CallOriginalDisposalDestructor(U,U,U){std::abort();}
    void CallOriginalDisposalTicketRelease(U,U,U){std::abort();}
    U CallOriginalDisposalTicketSubmit(U,U,U){std::abort();}
    void ReleaseVmValue(U a,U n,U b){Check(live.at(a)==n&&((n==4u&&b==4u)||(n==164u&&b==5u)||(n==448u&&b==24u)||(Integrated&&n==352u&&b==34u)||(Events&&n==b&&(n==20u||n==28u))||(Composed&&((n==8u&&b==8u)||(n==12u&&b==12u)||(n==160u&&b==1u)))));live.erase(a);}
    void SetOwnerReference(U a,U v){if(ReadWord(a))Check(refs.at(a)==ReadWord(a));refs.erase(a);if(v)refs[a]=v;WriteWord(a,v);}
    void ResetOwnerReference(U a){if constexpr(Events)if(a==0x8100u){Check(ReadWord(a)==0x2000u);UnregisterOriginalObjectEventWithRegistry(0x2000u,0u,a,0x73e0u,*this);}SetOwnerReference(a,0u);}
    void CallOriginalObjectEvent(U method,U listener,U owner,U kind){Check(Events&&method==0x1111u&&listener==0x8200u&&owner==0x2000u&&kind==2u);++events;}
    void InsertEvent(U p,U kind,U target){auto table=ReadWord(p+4u);if(!table){table=AllocateVmValue(20u,20u);for(U i=0;i<20u;i+=4u)WriteWord(table+i,0u);WriteWord(p+4u,table);}OriginalOwnerRegistryStorage<Ops> tree(*this);const auto n=tree.InsertRegistryEntry(table,kind,target,1u);Check(n&&tree.InsertRegistryEntry(table+8u,target,n,1u));}
    void ReleaseOriginalEffectDescriptor(U a){Check(a==(descriptor?0u:0xabcdu));++descriptor;}
    void CallOriginalEmitterDestroy(U f,U p){Check((f==0x1111u&&p==0x6000u)||(f==0x8261c000u&&p==0x7200u));++destroyed;}
    void QueueOriginalEmitterDestruction(U s,U p){Check(s==0x7500u&&ReadByte(p+4u)==1u);queued.push_back(p);}
    void ReleaseOriginalEmitterHandle(U){std::abort();}
    void CallOriginalEffectAnimationDestroy(U f,U a,U b){Check(f==0x2222u&&a==0x7100u&&!b);}
    void ReleaseOriginalEffectResource(U a){Check(a==0x7800u);}
    U LoadOriginalEffectResourceFromManager(U,U,U,U){std::abort();}
    void LoadOriginalEffectAnimation(U,U){std::abort();}
    void ConfigureOriginalEffectAnimation(U,U,U,U){std::abort();}
    void SetOriginalEffectAnimationSpeed(U,U,U){std::abort();}
    void EraseOriginalAttachmentEntry(U t,U k){Check(t==0x82e7900cu&&k==0x2000u&&ReadWord(0x7000u)==k);WriteWord(t+4u,0u);++erased;}
    void CallOriginalEffectVirtualWord(U f,U p,U a){if(f==0x3333u)Check(p==0x2000u&&a==32u);else {Check(f==0x4444u&&p==0xb100u&&a==1u&&erased==1u);Check(!ReadWord(0x82e79010u));}}
    U CallOriginalAttachmentQuery(U,U){std::abort();}
    void UnregisterOriginalEffectEvent(U a,U e){Check(a==0x2000u&&!e&&erased==1u);}
    void CallOriginalAttachmentVirtual(U f,U p,U a){Check(f==0x8888u&&p==0x4000u&&a==0xb100u);}
    void CallOriginalAttachmentDetached(U,U){std::abort();}
    void CallCivilianSwapBinary(U f,U p,U manager){Check(f==0x9999u&&p==0x2000u&&manager==0x9000u);}
    void NotifyCivilianObject(U p,U e){Check(p==0x2000u&&e==5u);}
    void RemoveOriginalWorldPhysicsEntry(U,U){std::abort();}
    void RemoveOriginalWorldSpatialEntry(U,U){std::abort();}
    void CallOriginalWorldDeactivate(U f,U p,U manager){Check(f==0xaaaau&&p==0x2000u&&manager==0x9000u&&!ReadWord(p+96u));++world;}
    void NotifyOriginalWorldObject(U p,U e){Check(p==0x2000u&&e==4u);}
    void UpdateOriginalEffectRadius(U a,U b,U c){Check(a==0x9000u&&b==0x2000u&&c==0x7f7fffffu);WriteWord(b+152u,c);}
    void NotifyOriginalEffectObject(U p,U e){Check(p==0x2000u&&e==6u);++notified;}
    void RemoveOriginalDestroyedChild(U,U){std::abort();}
    void DestroyOriginalObjectChildren(U){std::abort();}
    void UnlinkOriginalObjectResource(U,U){std::abort();}
    void DestroyOriginalObjectProperties(U){std::abort();}
    void RemoveOriginalObjectSound(U,U){std::abort();}
    void RemoveOriginalDestroyedWorldObject(U a,U b){Check(a==0x9000u&&b==0x2000u);++world;WriteWord(b+96u,0u);}
    void ClearOriginalObjectTree(U a){Check(a==0x82e67b5cu);}
    void DestroyOriginalObjectEvents(U p){Check((p==0x2000u||(Integrated&&p==0xb100u))&&ReadWord(p)==0x82063538u&&ReadWord(p+8u)==0x8206350cu&&!ReadWord(p+160u));++events;}
  };
  constexpr U p=0x2000u;
  const auto check=Ops::Check;
  for(U mode=0;mode<64u;++mode){
    Ops o;const bool active=bool(mode&1u),component=bool(mode&2u),attached=bool(mode&4u),anim=bool(mode&8u),linked=bool(mode&16u),free=bool(mode&32u);
    o.m={{p+192u,(active?128u:0u)|(attached?64u:0u)|16u},{p+176u,component?0x7200u:0u},{p+424u,0xabcdu},{p+152u,0u},{p+16u,0u},{p+96u,linked?0x9000u:0u},{p+160u,0x4000u},{p+116u,0u},{p+124u,0u},{p+164u,0u},{p+168u,0u},{p+224u,0x5000u},{p+220u,0x7800u},{p+228u,anim?0x7100u:0u},{0x5000u,0x6000u},{0x6000u,0x7600u},{0x760cu,0x1111u},{0x6020u,0xffffffffu},{0x6040u,0u},{0x600cu,0u},{0x6008u,0x6000u},{0x7200u,0x82069294u},{0x820692a0u,0x8261c000u},{0x7100u,0x7300u},{0x7300u,0x2222u},{0x820693a0u,0x3333u},{0x82e79010u,attached?0xb000u:0u},{0xb014u,p},{0xb018u,0xb100u},{0xb100u,0xb200u},{0xb218u,0x4444u},{0x82e67fb8u,0u},{0x82e77c2cu,1u},{0x82e77c38u,U(active)},{0x82e67b50u,1u},{0x82e7a360u,0x7400u},{0x82e680c0u,0x7500u},{0x820005a0u,0u},{0x82000428u,0x3f800000u},{0x820006e4u,0x7f7fffffu}};
    o.live={{p,448u},{0x5000u,4u},{0x6000u,256u}};if(component)o.live[0x7200u]=160u;if(anim)o.live[0x7100u]=164u;
    o.refs[p+160u]=0x4000u;
    if constexpr(Composed){
      for(auto [a,v]:std::initializer_list<std::pair<U,U>>{{0x76c0u,0u},{0x76c4u,0u},{0x82069294u,0x8261ee60u},{0x82069298u,0x8261bfe0u},{0x8206929cu,0x8216d450u},{0x7604u,0x6666u},{0x7608u,0x5555u},{0x82e68480u+180u,0xd000u},{0x82e68480u+184u,0xd00cu},{0x82e78710u,0xe000u},{0xe3b4u,0u}})o.WriteWord(a,v);
      if constexpr(Integrated){
        for(auto [a,v]:std::initializer_list<std::pair<U,U>>{{0x9000u+508u,0u},{0x9000u+492u,p},{0x9000u+496u,p},{0x9000u+1808u,p},{0x9000u+1828u,0u},{0x9000u+1824u,0u},{p+100u,p},{p+104u,0u},{0x82063538u+384u,0x9999u},{0x82063538u+388u,0xaaaau}})o.WriteWord(a,v);
        if(attached){
          constexpr U a=0xb100u;
          for(auto [addr,v]:std::initializer_list<std::pair<U,U>>{{a,0x8206b770u},{0x8206b770u+24u,0x82645678u},{0x8206b770u+432u,0x82130840u},{0x82068480u+408u,0x825ee5f0u},{a+176u,0x4000u},{a+192u,p},{a+184u,0x40000000u},{a+116u,0u},{a+124u,0u},{a+96u,0u},{a+160u,0u},{a+164u,0u},{a+168u,0u},{0x4000u,0xb300u},{0xb300u+228u,0x8888u},{0x82e67b50u,2u}})o.WriteWord(addr,v);
          o.live[a]=352u;o.refs[a+176u]=0x4000u;o.refs[a+192u]=p;
        }
        if constexpr(Events){
          o.WriteWord(p+4u,0u);o.WriteWord(0x8100u,p);o.refs[0x8100u]=p;o.WriteWord(0x8200u,0x8300u);o.WriteWord(0x8204u,0u);o.WriteWord(0x8328u,0x1111u);
          o.InsertEvent(p,0u,0x8100u);o.InsertEvent(p,2u,0x8200u);o.InsertEvent(0x8200u,1u,p);
          if(attached){o.WriteWord(0xb104u,0u);o.InsertEvent(p,2u,0xb100u);o.InsertEvent(0xb100u,1u,p);}
          if constexpr(Descriptors){
            constexpr U heap=0x82ed2cc8u,arena=heap+4u,first=0x40000u,used=0x40040u,last=0x40080u,token=0x60000u,page=0x51000u;
            const U type=mode&3u;const bool locking=bool(mode&16u);
            for(auto [addr,v]:std::initializer_list<std::pair<U,U>>{{0x82ed2ac0u,U(locking)},{arena,first},{arena+4u,last},{arena+8u,first},{arena+12u,last+64u},{arena+16u,65u},{heap+112u,0x52000u},{heap+116u,0x50000u},{heap+196u,0x60020u},{heap+228u,7u},
              {first,0u},{first+4u,0x80000040u},{first+8u,0u},{first+12u,last},{used,first},{used+4u,64u},{last,used},{last+4u,0x80000040u},{last+8u,first},{last+12u,0u},{token,used+8u},{token+4u,0xabcdef01u},{token+8u,0xa5a51234u},{page,0xababababu}})o.WriteWord(addr,v);
            const U descriptor_token=type==0u?0u:type==1u?token:type==2u?(used+8u)|1u:page|1u;
            o.WriteWord(p+424u,descriptor_token);
            check(DestroyOriginalEffectInstanceWithManagedDescriptors(p,free?3u:2u,{{0x7000u,0x7010u},{0x7300u,0x7310u,0x7320u},0x7340u},o)==p);
            check(!o.heap_lock&&o.heap_locks==U(locking&&type!=0u)&&o.heap_unlocks==o.heap_locks);
            check(o.ReadWord(heap+196u)==(type==1u?token:0x60020u)&&o.ReadWord(heap+228u)==(type==1u?6u:7u));
            check(o.ReadWord(token)==(type==1u?0x60020u:used+8u)&&o.ReadWord(token+4u)==0xabcdef01u&&o.ReadWord(token+8u)==(type==1u?0x1234u:0xa5a51234u));
            check(o.ReadWord(heap+112u)==(type==3u?page:0x52000u)&&o.ReadWord(page)==(type==3u?0x52000u:0xababababu));
            const bool merged=type==1u||type==2u;
            check(o.ReadWord(arena)==first&&o.ReadWord(arena+4u)==(merged?first:last)&&o.ReadWord(first+4u)==(merged?0x800000c0u:0x80000040u)&&o.ReadWord(first+12u)==(merged?0u:last)&&o.ReadWord(arena+16u)==(merged?193u:65u));
          }else check(DestroyOriginalEffectInstanceWithEventRegistry(p,free?3u:2u,{{0x7000u,0x7010u},{0x7300u,0x7310u,0x7320u},0x7340u},o)==p);
          check(!o.ReadWord(p+4u)&&!o.ReadWord(0x8204u)&&!o.ReadWord(0x8100u)&&o.ReadWord(p)==0x82001288u);
          if(attached)check(o.ReadWord(0xb100u)==0x82001288u&&!o.ReadWord(0xb104u));
        }else check(DestroyOriginalEffectInstanceWithWorldAndAttachment(p,free?3u:2u,{0x7000u,0x7010u},o)==p);
        if(linked)check(!o.ReadWord(0x9000u+492u)&&!o.ReadWord(0x9000u+496u)&&!o.ReadWord(0x9000u+1808u)&&!o.ReadWord(p+96u));
        if(attached)check(!o.live.contains(0xb100u)&&!o.ReadWord(0xb100u+176u)&&!o.ReadWord(0xb100u+192u));
      }else check(DestroyOriginalEffectInstanceComposed(p,free?3u:2u,{0x7000u,0x7010u},o)==p);
      check(o.queued.empty()&&o.destroyed==1u+U(component)&&o.locks==1u+U(component));
      check(o.live.contains(0x6000u)&&o.live.contains(0x7200u)==component);
      FlushOriginalDeferredDisposals(0x7500u,false,o);
      check(o.ReadWord(0x82e68480u+180u)==0xd00cu&&!o.ReadWord(0x76c0u)&&!o.ReadWord(0x76c4u));
      check(ExecuteOriginalDeferredDisposalCommand(o.ReadWord(0xd000u),0xd000u,o));
      ConsumeOriginalEffectDisposalsComposed(0xe000u,o);
      check(!o.ReadWord(0xe3b4u)&&!o.ReadByte(0xe3c0u)&&o.live.size()==U(!free)&&o.live.contains(p)==!free);
      if(component)check(o.ReadWord(0x7200u)==0x82063d70u);
    }else check(DestroyOriginalEffectInstance(p,free?3u:2u,{0x7000u,0x7010u},o)==p);
    check(o.refs.empty()&&!o.ReadWord(0x7000u)&&!o.ReadWord(p+160u)&&o.erased==U(attached)*(Integrated?2u:1u));
    if constexpr(!Composed){
      check(o.queued.size()==1u+U(component)&&o.queued.back()==0x6000u&&o.destroyed==o.queued.size());
      if(component)check(o.queued.front()==0x7200u);
      check(o.live.size()==1u+U(component)+U(!free)&&!o.live.contains(0x5000u)&&!o.live.contains(0x7100u)&&o.live.contains(p)==!free);
    }
    check(!o.ReadWord(p+176u)&&!o.ReadWord(p+220u)&&!o.ReadWord(p+228u)&&!o.ReadWord(p+424u)&&!o.ReadWord(p+432u)&&!o.ReadWord(p+428u));
    check(o.ReadByte(p+192u)==48u&&!o.ReadWord(0x82e77c2cu)&&!o.ReadWord(0x82e77c38u)&&!o.ReadWord(0x82e67b50u));
    check(o.descriptor==(Descriptors?0u:2u)&&o.notified==1u&&o.events==(Events?1u:1u+U(Integrated&&attached))&&o.world==U(linked));
    // Deferred blocks still live: only the actual queue consumer can free them.
    for(U a:o.queued)check(o.live.contains(a));
  }
}
