#pragma once
#include "eor_anim_active_walk.h"
#include <array>
#include <cstdlib>
#include <map>
#include <vector>

inline void TestOriginalAnimationActiveWalk() {
  using namespace hulk::eor::shared_anim;
  const auto check=[](bool ok){if(!ok)std::abort();};
  using Event=std::array<std::uint32_t,5>;
  struct Ops {
    std::map<std::uint32_t,std::uint32_t> words;
    std::vector<Event> events;
    std::uint32_t ReadWord(std::uint32_t a){return words.at(a);}
    std::uint32_t ReadByte(std::uint32_t a){return words.at(a);}
    void WriteWord(std::uint32_t a,std::uint32_t v){words.at(a)=v;}
    void WriteByte(std::uint32_t a,std::uint32_t v){words.at(a)=v;}
    void UpdateTrack(std::uint32_t owner,std::uint32_t track,std::uint32_t tr,std::uint32_t rot,std::uint32_t ranges) {
      events.push_back({owner,track,tr,rot,ranges});
      words.at(track+0x1000u+16u)=0;
      words.at(tr)+=1u;words.at(rot)+=1u;
    }
  } ops;
  constexpr std::uint32_t owner=0x2000u,tr=0x1050u,rot=0x1060u,ranges=0x106cu;
  ops.words={{owner+85u,0},{owner+84u,17},{owner+32u,3},{owner+56u,0x4000u},
      {0x4010u,0x4020u},{0x4018u,0x3000u},{0x4030u,0x4040u},{0x4038u,0x3020u},
      {0x4050u,0},{0x4058u,0x3040u},{0x3008u,0x800u},{0x3028u,0x900u},{0x3048u,0}};
  for(unsigned offset:{88u,92u,96u,100u,104u,108u,136u,140u})ops.words[owner+offset]=9u;
  for(unsigned i=0;i<3u;++i){ops.words[tr+4u*i]=9u;ops.words[rot+4u*i]=9u;}
  ops.words[ranges]=9u;
  check(!WalkOriginalActiveAnimationTracks(owner,7u,tr,rot,ranges,ops));
  check(ops.words.at(owner+32u)==7u && ops.words.at(owner+84u)==17u && ops.words.at(tr)==9u && ops.events.empty());
  ops.words[owner+85u]=1;
  check(WalkOriginalActiveAnimationTracks(owner,8u,tr,rot,ranges,ops));
  check((ops.events==std::vector<Event>{{owner,0x3000u,owner+88u,owner+100u,ranges},
      {owner,0x3020u,tr,rot,ranges},{owner,0x3040u,tr,rot,ranges}}));
  check(ops.words.at(tr)==2u && ops.words.at(rot)==2u && ops.words.at(owner+88u)==1u && ops.words.at(owner+100u)==1u);
  check(ops.words.at(owner+84u)==0u && ops.words.at(owner+136u)==0u && ops.words.at(owner+140u)==0u && ops.words.at(ranges)==0u);
  ops.events.clear();ops.words[owner+56u]=0;
  check(WalkOriginalActiveAnimationTracks(owner,9u,tr,rot,ranges,ops));
  check(ops.events.empty() && ops.words.at(tr)==0u && ops.words.at(owner+88u)==0u);
}
