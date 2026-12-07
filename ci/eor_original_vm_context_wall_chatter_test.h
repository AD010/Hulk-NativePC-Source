#pragma once
#include "eor_original_vm_context_wall_pickup_builders.h"
#include "eor_original_vm_context_chatter_builders.h"
#include <cstdlib>
#include <map>
#include <vector>
#include <array>

inline void TestOriginalVmContextWallChatter(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  const auto check=[](bool b){if(!b)std::abort();};
  struct Legacy{unsigned accesses=0;U ReadWord(U){++accesses;std::abort();}void WriteByte(U,U){++accesses;std::abort();}} legacy;
  for(U m:{0x8214a340u,0x8213d480u,0x82124360u,0x8212ed50u})check(!TryBuildOriginalContextWallPickup(m,0u,legacy)&&!legacy.accesses);
  struct Ops{
    std::map<U,U> m;std::vector<std::array<U,4>> events;U mode=2u,meta=0x82e62ec0u;bool mutate=true;
    U ReadWord(U a){return m.at(a);} U ReadHalf(U a){return ReadWord(a)>>16u;}
    void WriteWord(U a,U v){m[a]=v;} void WriteByte(U a,U v){m[a]=(m.at(a)&0x00ffffffu)|((v&255u)<<24u);}
    U CallContextMetadata(U f,U p){if(f!=0x1208u||p!=0x2000u)std::abort();events.push_back({f,p,0u,0u});if(mutate)m[0x1004u]=0x4100u;return meta;}
    U CallContextWallWord(U f,U p){events.push_back({f,p,0u,0u});if(f==0x125cu&&p==0x3000u){if(mutate){m[0x2000u+388u]=0x3100u;m[0x1004u]=0x4200u;}return mode==1u?0u:0x3200u;}if(f==0x135cu&&p==0x3100u)return 0x3200u;if(f==0x1604u&&p==0x3200u){if(mutate)m[0x1004u]=0x4300u;return 0x102u;}std::abort();}
    void CallContextPickupSelect(U f,U p,U a,U b){if(f!=0x1400u||p!=0x2000u||b!=1u)std::abort();events.push_back({f,p,a,b});}
    void CallContextPickupMissing(U f,U p,U a){if(f!=0x1500u||p!=0x2000u||a)std::abort();events.push_back({f,p,a,0u});}
    void CallContextChatterSound(U service,U clip,U owner,U id,U a,U b,U c,U gain){if(service!=0x9000u||owner!=0x2000u||id!=0xffffffffu||a||b||c!=1u||gain!=0x3f800000u||(clip!=0x100u&&clip!=0x200u&&clip!=0x300u))std::abort();events.push_back({service,clip,owner,gain});if(mutate)m[0x82e4f780u]=0x7800u;}
  };
  for(U loop=0;loop<128u;++loop){
    Ops o;
    o.m={{0x1004u,0x4000u},{0x100cu,0x2000u},{0x2000u,0x5000u},{0x5008u,0x1208u},{0x5000u+448u,0x1400u},{0x5000u+524u,0x1500u},{0x3000u,0x5100u},{0x5100u+92u,0x125cu},{0x3100u,0x5200u},{0x5200u+92u,0x135cu},{0x3200u,0x5300u},{0x5304u,0x1604u},{0x5700u+24u,0u}};
    const auto reset=[&]{o.events.clear();o.m[0x1004u]=0x4000u;o.m[0x2000u+388u]=0x3000u;for(U a:{0x400cu,0x410cu,0x420cu,0x430cu})o.m[a]=0xdeadbeefu;};
    for(U method:{0x8213d480u,0x8213d7b0u,0x82155560u,0x82177770u,0x8217b830u,0x8217e570u,0x8218dbf0u,0x82135d30u,0x82141140u}){reset();check(TryBuildOriginalContextWallPickup(method,0x1000u,o)&&o.m.at(0x400cu)==0x02adbeefu&&o.m.at(0x430cu)==0xdeadbeefu&&o.events.size()==3u);}
    for(U method:{0x8214a340u,0x821199c0u}){
      reset();o.meta=0x5700u;check(TryBuildOriginalContextWallPickup(method,0x1000u,o)&&o.events.size()==1u&&o.m.at(0x400cu)==0xdeadbeefu&&o.m.at(0x410cu)==0xdeadbeefu);
      reset();o.meta=0x82e62ec0u;check(TryBuildOriginalContextWallPickup(method,0x1000u,o)&&o.events.size()==4u&&o.m.at(0x410cu)==0x00adbeefu&&o.m.at(0x430cu)==0x02adbeefu);
    }
    reset();check(TryBuildOriginalContextWallPickup(0x8216ad90u,0x1000u,o)&&o.m.at(0x400cu)==0x00adbeefu&&o.m.at(0x430cu)==0x02adbeefu);
    for(U offset:{1560u,1580u}){
      const U target=offset==1560u?0x82124360u:0x8212ed50u,dest=offset==1560u?0x82155350u:0x8212cf90u;
      for(U v:{0u,1u,0xffffffffu}){o.events.clear();o.m[0x2000u+offset]=v;o.m[0x2000u+offset-4u]=0xdeadbeefu;check(TryBuildOriginalContextWallPickup(target,0x1000u,o));check(o.events==std::vector<std::array<U,4>>{{v?0x1400u:0x1500u,0x2000u,v,v?1u:0u}});check(o.m.at(0x2000u+offset-4u)==(v?0xdeadbeefu:0x01adbeefu));o.events.clear();o.m[0x2000u+offset+4u]=v;check(TryBuildOriginalContextWallPickup(dest,0x1000u,o)&&o.events==std::vector<std::array<U,4>>{{0x1400u,0x2000u,v,1u}});}
    }
    o.m.insert({{0x1000u,0x6000u},{0x6000u,0x6100u},{0x2000u+968u,0x6200u},{0x2000u+972u,0u},{0x6200u+28u,0x6301u},{0x6304u,0x6400u},{0x63fcu,2u},{0x6404u,42u},{0x6408u,0x6500u},{0x6410u,0x1164fbu},{0x6414u,0x6500u},{0x64fcu,3u},{0x6500u,0x100u},{0x6504u,0x200u},{0x6508u,0x300u},{0x82e67fb8u,0x9000u},{0x82e67fdcu,0x7400u},{0x7400u,0u},{0x7404u,0u},{0x820005a0u,0u},{0x82000428u,0x3f800000u},{0x8204aa44u,0x38000000u},{0x7004u,0x3f800000u},{0x7008u,0x40000000u},{0x7804u,0x40000000u},{0x7808u,0x40800000u}});
    o.m[0x2000u+1216u]=1u;
    const auto next=[](U s){return s*0x41c64e6fu+0x303bu;};
    for(U method:{0x82189120u,0x82119870u,0x821694b0u,0x8216d3b0u,0x82149650u,0x8213e3b0u,0x8211a820u,0x821671d0u,0x821249d0u,0x821395d0u,0x82116910u,0x8213c420u,0x82163720u}){
      for(U key:{42u,0x1164fbu,99u}){
        o.events.clear();o.m[0x610cu]=key;o.m[0x82e4f780u]=0x7000u;o.m[0x7000u]=0x3f800000u;o.m[0x7800u]=0u;o.m[0x82e31088u]=loop;
        check(TryBuildOriginalContextChatter(method,0x1000u,o));
        const U first=next(loop),second=next(first);
        if(key==0x1164fbu){check(o.events.size()==1u&&o.events[0][1]==0x100u*(1u+((first>>16u)&32767u)%3u)&&o.m.at(0x82e31088u)==second);const float fraction=static_cast<float>((second>>16u)&32767u)/32768.f;check(o.m.at(0x7800u)==std::bit_cast<U>(std::fma(2.f,fraction,2.f))&&o.m.at(0x7000u)==0x3f800000u);}
        else check(o.events.empty()&&o.m.at(0x82e31088u)==(key==42u?first:loop)&&o.m.at(0x7800u)==0u);
      }
    }
    check(!TryBuildOriginalContextChatter(0xffffffffu,0u,o)&&!TryBuildOriginalContextWallPickup(0xffffffffu,0u,o));
  }
}
