#pragma once
#include "eor_anim_track_lifecycle.h"
#include <cstdlib>
#include <vector>

inline void TestOriginalAnimationTrackLifecycle() {
  using namespace hulk::eor::shared_anim;
  using Event=std::array<std::uintptr_t,4>;
  struct Ops {
    std::vector<Event> events;
    std::uintptr_t track=0,resource=0,incoming=0x5400,scratch=0;
    std::uint32_t key=0,resource_key=0,flag211=0,float100=0xffffffffu;
    void Record(std::uintptr_t a,std::uintptr_t b=0,std::uintptr_t c=0,std::uintptr_t d=0){events.push_back({a,b,c,d});}
    std::uintptr_t ScratchWord(std::uintptr_t,std::uint32_t i,std::uint32_t off){return 0x7000u+i*12u+off;}
    void ReleaseBlock(std::uintptr_t h,std::uint32_t size,std::uint32_t bucket){Record(1,h,size,bucket);}
    void ClearNestedTable(std::uintptr_t t){Record(2,t);}
    void ReleaseResource(std::uintptr_t h){Record(3,h);}
    std::uintptr_t FindTrack(std::uint32_t k){Record(4,k);return track;}
    std::uintptr_t TrackResource(std::uintptr_t){return resource;}
    std::uint32_t ResourceKey(std::uintptr_t){return resource_key;}
    void ApplyTrack(std::uintptr_t t,std::uint32_t f){Record(5,t,f);}
    void DisableTrack(std::uintptr_t t,std::uint32_t f){Record(6,t,f);}
    void ClearScratch(std::uintptr_t t){Record(7,t);scratch=0;}
    void AssignResource(std::uintptr_t t,std::uintptr_t h){Record(8,t,h);resource=h;}
    std::uintptr_t AllocateTrack(std::uint32_t size,std::uint32_t bucket){Record(9,size,bucket);return 0x3000;}
    std::uintptr_t ConstructTrack(std::uintptr_t t){Record(10,t);return t;}
    void SetScratch(std::uintptr_t,std::uintptr_t h){scratch=h;}
    void SetKey(std::uintptr_t,std::uint32_t k){key=k;}
    void InsertTrack(std::uint32_t k,std::uintptr_t t,std::uint32_t flag){Record(11,t,k,flag);track=t;}
    std::uintptr_t AcquireResource(std::uint32_t k){Record(12,k);resource_key=k;return incoming;}
    void InitializeTrack(std::uintptr_t t,std::uint32_t k,std::uint32_t aux,std::uintptr_t h){Record(13,t,k,aux);resource=h;}
    void SetFlag211(std::uintptr_t,std::uint8_t flag){flag211=flag;}
    void SetFloat100(std::uintptr_t,float f){float100=std::bit_cast<std::uint32_t>(f);}
    void RemoveTrack(std::uintptr_t t){Record(14,t);track=0;}
  } ops;
  const auto check=[](bool ok){if(!ok)std::abort();};
  std::uintptr_t scratch=0x6000;
  ReleaseTrackScratch(scratch,2,ops);
  check(!scratch && (ops.events==std::vector<Event>{{1,0x7000,124,18},{1,0x7008,132,26},{1,0x7004,132,26},{1,0x700c,124,18},{1,0x7014,132,26},{1,0x7010,132,26},{1,0x6000,24,24}}));
  ops.events.clear();ReleaseTrackScratch(scratch,2,ops);check(ops.events.empty());
  scratch=0x6000;ReleaseTrackScratch(scratch,0xffffffffu,ops);
  check(!scratch && (ops.events==std::vector<Event>{{1,0x6000,0xfffffff4u,0xfffffff4u%53u}}));
  ops.events.clear();std::uintptr_t resource=0x5000;
  DestroyTrack(0x3000,resource,2u,ops);
  check(!resource && (ops.events==std::vector<Event>{{2,0x3000,0,0},{3,0x5000,0,0}}));
  ops.events.clear();DestroyTrack(0x3000,resource,3u,ops);
  check((ops.events==std::vector<Event>{{2,0x3000,0,0},{1,0x3000,212,0}}));
  ops.events.clear();AttachTrack(7,9,0x123u,ops);
  check(ops.track==0x3000 && ops.resource==0x5400 && ops.flag211==0x23 && ops.float100==0 && ops.key==7);
  check((ops.events==std::vector<Event>{{4,7,0,0},{9,212,0,0},{10,0x3000,0,0},{11,0x3000,7,0},{12,9,0,0},{13,0x3000,7,0},{5,0x3000,1,0}}));
  ops.events.clear();AttachTrack(7,9,0,ops);
  check(ops.flag211==0x23 && (ops.events==std::vector<Event>{{4,7,0,0},{5,0x3000,1,0}}));
  ops.events.clear();ops.incoming=0;AttachTrack(7,10,0xff,ops);
  check(!ops.track && !ops.resource && ops.flag211==0xff);
  check((ops.events==std::vector<Event>{{4,7,0,0},{6,0x3000,0,0},{7,0x3000,0,0},{8,0x3000,0,0},{12,10,0,0},{13,0x3000,7,0},{14,0x3000,0,0}}));
}
