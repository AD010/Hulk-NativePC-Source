#pragma once
#include "eor_anim_track_cleanup.h"
#include <array>
#include <cstdlib>
#include <vector>

inline void TestOriginalAnimationTrackCleanup() {
  using namespace hulk::eor;
  using Event=std::array<std::uint32_t,3>;
  struct Ops {
    std::vector<Event> events;
    std::uint32_t index=0,key=10;
    void DestroyTrack(std::uint32_t track,std::uint32_t flags){events.push_back({1,track,flags});}
    void ReleaseNode(ordered_table::InsertNode& node,unsigned size,unsigned bucket) noexcept {
      if(size!=28u || bucket!=28u)std::abort();
      events.push_back({2,node.value,node.key});
    }
    void ClearScratch(std::uint32_t track){events.push_back({3,track,0});}
    std::uint32_t TrackIndex(std::uint32_t){return index;}
    std::uint32_t TrackKey(std::uint32_t){return key;}
    void ResetTrack(std::uint32_t k,int flag,float phase){if(flag!=-1 || phase!=0.f)std::abort();events.push_back({4,k,0});}
  } ops;
  ops.events.reserve(32);
  const auto check=[](bool ok){if(!ok)std::abort();};
  ordered_table::InsertTable primary,secondary;
  std::array<ordered_table::InsertNode,5> n{};
  primary.Insert(n[0],20,2);primary.Insert(n[1],10,1);primary.Insert(n[2],30,3);
  secondary.Insert(n[3],20,2);secondary.Insert(n[4],10,1);
  check(!shared_anim::RemoveTrackByKey(primary,secondary,11,ops) && ops.events.empty());
  check(shared_anim::RemoveTrackByKey(primary,secondary,10,ops));
  check((ops.events==std::vector<Event>{{4,10,0},{3,1,0},{2,1,10},{2,1,10},{1,1,1}}));
  ops.events.clear();shared_anim::ClearTrackTables(primary,secondary,ops);
  check((ops.events==std::vector<Event>{{3,2,0},{3,3,0},{1,2,1},{1,3,1},{2,3,30},{2,2,20},{2,2,20}}));
  check(!primary.head && !primary.root && !secondary.head && !secondary.root);
  ops.events.clear();shared_anim::ClearTrackTables(primary,secondary,ops);check(ops.events.empty());
  primary.Insert(n[0],10,0);primary.Insert(n[1],20,2);
  shared_anim::DestroyTrackTable(primary,ops);
  check((ops.events==std::vector<Event>{{1,2,1},{2,2,20},{2,0,10}}));
}
