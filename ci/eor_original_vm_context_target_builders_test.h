#pragma once
#include "eor_original_vm_context_target_builders.h"
#include <array>
#include <cstdlib>
#include <map>
#include <vector>

inline void TestOriginalVmContextTargetBuilders(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  struct Base{
    std::map<U,U> m;std::vector<std::array<U,2>> writes;unsigned accesses=0;
    U ReadWord(U p){++accesses;return m.at(p);} U ReadByte(U p){return ReadWord(p)&255u;}
    void WriteByte(U p,U v){++accesses;m[p]=v&255u;writes.push_back({p,v&255u});}
  };
  struct Full:Base{
    U meta=0x82e62ec0u,mode=2u,value=0x102u;
    std::vector<U> calls;
    U CallContextMetadata(U f,U p){if(f!=0x1208u||p!=0x2000u)std::abort();calls.push_back(f);m[0x1004u]=0x4100u;return meta;}
    U CallContextAttackWord(U f,U p){calls.push_back(f);if((f==0x1234u||f==0x1244u)&&p==0x2000u){m[p]=0x5100u;m[0x1004u]=0x4200u;return mode?0x3000u:0u;}if((f==0x1292u||f==0x1296u)&&p==0x3000u)return mode==1u?0u:0x3100u;if((f==0x1304u||f==0x1356u)&&p==0x3100u){m[0x1004u]=0x4300u;return value;}std::abort();}
  };
  const auto check=[](bool b){if(!b)std::abort();};
  Base legacy;
  constexpr U queries[]={0x8211fc00u,0x8218be40u,0x82148de0u,0x82131450u,0x8216b1e0u,0x821611c0u,0x8213c090u};
  for(U method:queries)check(!TryBuildOriginalContextTarget(method,0u,legacy)&&!legacy.accesses);
  for(U method:{0x82121db0u,0x82175d70u,0x8212f830u,0xffffffffu})check(!TryBuildOriginalContextTarget(method,0u,legacy)&&!legacy.accesses);
  for(U loop=0;loop<128u;++loop){
    Full o;
    o.m={{0x100cu,0x2000u},{0x5008u,0x1208u},{0x5198u,0x1234u},{0x5298u,0x1244u},{0x3000u,0x5300u},{0x535cu,0x1292u},{0x5360u,0x1296u},{0x3100u,0x5400u},{0x5404u,0x1304u},{0x5438u,0x1356u},{0x5718u,0u},{0x820005a0u,0u}};
    const auto reset=[&]{o.m[0x1004u]=0x4000u;o.m[0x2000u]=0x5000u;for(U p:{0x400cu,0x410cu,0x420cu,0x430cu})o.m[p]=99u;o.calls.clear();o.writes.clear();};
    for(U i=0;i<7u;++i)for(U mode=0;mode<3u;++mode){reset();o.mode=mode;check(TryBuildOriginalContextTarget(queries[i],0x1000u,o));const U link=i<4u?0x1296u:0x1292u,last=i<4u?0x1304u:0x1356u;const std::vector<U> want=mode==0u?std::vector<U>{0x1208u,0x1234u}:mode==1u?std::vector<U>{0x1208u,0x1234u,0x1244u,link}:std::vector<U>{0x1208u,0x1234u,0x1244u,link,0x1244u,link,last};check(o.calls==want);check(o.writes==std::vector<std::array<U,2>>{{0x410cu,0u},{mode==2u?0x430cu:0x420cu,mode==2u?2u:0u}});}
    for(U method:{0x82121db0u,0x82175d70u}){
      reset();o.meta=0x5700u;check(TryBuildOriginalContextTarget(method,0x1000u,o)&&o.writes.empty());o.meta=0x82e62ec0u;
      for(U count:{0u,1u,0xffffffffu}){reset();o.m[0x2000u+1216u]=count;check(TryBuildOriginalContextTarget(method,0x1000u,o)&&o.writes==std::vector<std::array<U,2>>{{0x410cu,0u},{0x410cu,count==0u?1u:0u}});}
    }
    for(U b:{0u,1u,255u}){reset();o.meta=0x82e4de64u;o.m[0x2000u+991u]=b;check(TryBuildOriginalContextTarget(0x8212f830u,0x1000u,o)&&o.writes==std::vector<std::array<U,2>>{{0x410cu,b}});}
    reset();o.meta=0x5700u;check(TryBuildOriginalContextTarget(0x8212f830u,0x1000u,o)&&o.writes==std::vector<std::array<U,2>>{{0x410cu,0u}});
    for(U bits:{0xbf800000u,0x80000000u,0u,0x3f800000u})for(U count:{0u,1u,0x7fffffffu,0x80000000u,0xffffffffu}){reset();o.m[0x2000u+1520u]=bits;o.m[0x2000u+1216u]=count;check(TryBuildOriginalContextTarget(0x82129080u,0x1000u,o)&&o.calls.empty()&&o.writes==std::vector<std::array<U,2>>{{0x400cu,0u},{0x400cu,(bits==0xbf800000u||count==0u||count>0x7fffffffu)?1u:0u}});}
  }
}
