#pragma once
#include "eor_original_effect_resource_loader.h"
#include <cstdlib>
#include <map>

inline void TestOriginalEffectResourceLoader(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  struct Ops{
    std::map<U,U> m,live;U mode=0,next=0xa000u,queued=0,freed=0,handles=0,destroyed=0,anim_destroyed=0,resource_released=0,loaded=0,anim_loaded=0,configured=0,speed=0;
    static void Check(bool b){if(!b)std::abort();}
    U ReadWord(U a){return m.at(a);}
    void WriteWord(U a,U v){m[a]=v;}
    void WriteByte(U a,U v){m[a]=v&255u;}
    U AllocateVmValue(U n,U b){Check((n==12u&&b==12u)||(n==164u&&b==5u));if(n==12u&&(mode&8u))return 0u;const U p=n==164u?0x8000u:next;next+=16u;Check(!live.contains(p));live[p]=n;return p;}
    void ReleaseVmValue(U a,U b,U c){Check(live.at(a)==b&&((b==12u&&c==12u)||(b==164u&&c==5u)));live.erase(a);if(b==12u){++freed;if(mode&16u)m[0x6040u]=0u;}}
    void ReleaseOriginalEmitterHandle(U a){Check(a==0x6020u||a==0x6120u);++handles;}
    void CallOriginalEmitterDestroy(U f,U a){Check(f==0x1111u&&(a==0x6000u||a==0x6100u));++destroyed;}
    void QueueOriginalEmitterDestruction(U service,U a){Check(service==0x7500u&&ReadWord(a+4u)==1u);++queued;if(a==0x6100u&&!(mode&16u))m[0x6040u]=0u;}
    void CallOriginalEffectAnimationDestroy(U f,U a,U b){Check(f==0x2222u&&a==0x7100u&&!b);++anim_destroyed;}
    void ReleaseOriginalEffectResource(U a){Check(a==0x7000u);++resource_released;}
    U LoadOriginalEffectResourceFromManager(U table,U id,U a,U b){Check(table==0x82e7ba00u&&id==0x1234u&&!a&&!b);++loaded;return mode&32u?0u:0x9000u;}
    void LoadOriginalEffectAnimation(U a,U id){Check(a==0x8000u&&id==0x3456u&&ReadWord(a)==0x82068670u);++anim_loaded;}
    void ConfigureOriginalEffectAnimation(U a,U key,U id,U f){Check(a==0x8000u&&!key&&id==0x5678u&&!f&&anim_loaded==1u);++configured;}
    void SetOriginalEffectAnimationSpeed(U a,U key,U v){Check(a==0x8000u&&!key&&v==0x3f800000u&&configured==1u);++speed;}
  };
  const auto check=Ops::Check;constexpr U p=0x2000u,scratch=0x7000ffa0u;
  for(U mode=0;mode<64u;++mode){
    Ops o;o.mode=mode;const bool resource=bool(mode&1u),old_animation=bool(mode&2u),deferred=bool(mode&4u),oom=bool(mode&8u),twopass=bool(mode&16u),miss=bool(mode&32u);
    o.m={{p+224u,0x5000u},{0x5000u,0x6000u},{p+220u,0x7000u},{p+228u,old_animation?0x7100u:0u},{p+176u,0x7200u},{0x7100u,0x7300u},{0x7300u,0x2222u},{0x82e7a360u,0x7400u},{0x82e680c0u,0x7500u},
      {0x6000u,0x7600u},{0x6100u,0x7600u},{0x760cu,0x1111u},{0x6020u,0xffffffffu},{0x6120u,42u},{0x6040u,deferred?1u:0u},{0x6140u,0u},{0x600cu,0x6100u},{0x6008u,0x6100u},{0x610cu,0u},{0x6108u,0x6000u},
      {0x9024u,0x40400000u},{0x9044u,0xc0000000u},{0x901cu,0x3456u},{0x9020u,0x5678u},{0x820005a0u,0u},{0x82000428u,0x3f800000u},{0x820006e4u,0x7f7fffffu}};
    if(old_animation)o.live[0x7100u]=164u;
    LoadOriginalEffectResourceNative(p,resource?0x1234u:0u,scratch,o);
    const bool loaded=resource&&!miss;const U expected=deferred&&oom?1u:2u;
    check(!o.ReadWord(0x5000u)&&!o.ReadWord(scratch)&&!o.ReadWord(scratch+4u));
    check(o.destroyed==expected&&o.queued==expected&&o.handles==1u&&o.freed==(deferred&&!oom?(twopass?2u:1u):0u));
    check(o.anim_destroyed==U(old_animation)&&o.resource_released==1u&&o.loaded==U(resource));
    check(o.ReadWord(p+220u)==(loaded?0x9000u:0u)&&o.ReadWord(p+228u)==(loaded?0x8000u:0u)&&!o.ReadWord(p+196u)&&!o.ReadWord(p+208u));
    check(o.ReadWord(p+204u)==(loaded?0x40400000u:0x7f7fffffu)&&o.live.size()==U(loaded));
    check(o.anim_loaded==U(loaded)&&o.configured==U(loaded)&&o.speed==U(loaded));
    if(loaded)check(o.ReadWord(p+232u)==3u&&o.ReadWord(0x7294u)==0x9000u&&o.live.at(0x8000u)==164u);
  }
}
