#pragma once
#include "eor_anim_list_cleanup.h"
#include "eor_anim_scratch_create.h"
#include <array>
#include <cstdlib>
#include <vector>

inline void TestOriginalAnimationScratchList() {
  using namespace hulk::eor::shared_anim;
  const auto check=[](bool ok){if(!ok)std::abort();};
  struct ListOps {
    std::array<std::uint32_t,3> links{2u,3u,1u};
    std::vector<std::uint32_t> released;
    std::uint32_t Next(std::uint32_t token) const {return links.at(token-1u);}
    void ReleaseBlock(std::uint32_t token,unsigned size,unsigned bucket) {
      if(size!=12u || bucket!=12u)std::abort();
      released.push_back(token);
    }
  } list;
  std::uint32_t anchor=3;
  ClearOriginalAnimationList(anchor,list);
  check(anchor==0 && (list.released==std::vector<std::uint32_t>{1,2,3}));
  list.released.clear();anchor=1;list.links[0]=0;
  ClearOriginalAnimationList(anchor,list);
  check(!anchor && list.released.empty());
  using Event=std::array<std::uint32_t,5>;
  struct ScratchOps {
    std::vector<Event> events;
    std::uint32_t next=0x8000u,frame=0x40000000u,count=1u,tag=0x6001u;
    void Record(std::uint32_t kind,std::uint32_t a=0,std::uint32_t b=0,std::uint32_t c=0,std::uint32_t d=0){events.push_back({kind,a,b,c,d});}
    std::uint32_t ResourceWord(std::uint32_t resource,unsigned offset){if(resource==0x4000u && offset==24u)return count;if(resource==0x5000u && offset==20u)return 9u;if(resource==0x5000u && offset==152u)return tag;std::abort();}
    std::uint32_t AllocateBlock(std::uint32_t size,std::uint32_t bucket){const auto p=next;next+=0x100u;Record(1,size,bucket,p);return p;}
    void SetScratch(std::uint32_t,std::uint32_t value){Record(2,value);}
    std::uint32_t TrackResource(std::uint32_t){return 0x5000u;}
    std::uint32_t ReadWord(std::uint32_t address){switch(address){case 0x7000:return 0x6000;case 0x6000:return 0xffffffffu;case 0x6004:return 2u;case 0x6008:return 0x80000000u;default:std::abort();}}
    void WriteWord(std::uint32_t address,std::uint32_t value){Record(3,address,value);}
    void InitializeScratch(bool first,std::uint32_t storage,std::uint32_t resource,std::uint32_t index,std::uint32_t frames){Record(first?4u:5u,storage,resource,index,frames);}
    std::uint32_t FrameBits(std::uint32_t){return frame;}
    void SetFrameBits(std::uint32_t,std::uint32_t value){frame=value;Record(6,value);}
    std::array<std::uint32_t,3> SampleTrackVectorBits(std::uint32_t){Record(7,frame);return {1u,2u,3u};}
    void SetSampleBits(std::uint32_t,unsigned offset,std::uint32_t value){Record(8,offset,value);}
  } scratch;
  check(CreateOriginalTrackScratch(0x4000u,0x3000u,scratch));
  const std::vector<Event> expected{{1,12,12,0x8000,0},{2,0x8000,0,0,0},
      {1,124,18,0x8100,0},{3,0x8100,0,0,0},{3,0x8000,0x8100,0,0},{4,0x8100,0x5050,1,9},
      {1,132,26,0x8200,0},{3,0x8200,0,0,0},{3,0x8004,0x8200,0,0},{5,0x8200,0x5050,0x80000000u,9},
      {3,0x8008,0,0,0},{6,0,0,0,0},{7,0,0,0,0},{8,172,1,0,0},{8,176,2,0,0},{8,180,3,0,0},{6,0x40000000,0,0,0}};
  check(scratch.events==expected && scratch.frame==0x40000000u);
  scratch.events.clear();scratch.next=0x8000u;scratch.tag=0x7000u;
  check(CreateOriginalTrackScratch(0x4000u,0x3000u,scratch) && scratch.events==expected);
}
