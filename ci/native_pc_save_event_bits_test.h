#pragma once
#include "../native_port/src/native_pc_save_event_bits.h"
#include <cassert>
#include <random>

inline void TestNativePcSaveEventBits() {
  using namespace hulk::save::events;
  std::mt19937 rng(0x4c4250u);
  const auto exercise=[&]<size_t N>() {
    EventBits<N> state;
    std::vector<bool> seen(state.kCapacity);
    uint32_t first=UINT32_MAX-1u,flagged=UINT32_MAX-1u,total=UINT32_MAX-1u,category=UINT32_MAX-1u;
    state.leading=0xa1b2c3d4u;
    state.first_count=first;state.flagged_count=flagged;state.total_count=total;
    uint32_t native_category=category;
    for(unsigned i=0;i<8192u;++i) {
      const uint32_t id=i%7u==0?uint32_t(state.kCapacity-1u):i%7u==1?0u:uint32_t(rng()%state.kCapacity);
      const uint8_t flag=uint8_t(rng()),suppress=i%3u?0u:uint8_t(0x80u);
      const bool has_category=(i&1u)!=0u;
      const bool fresh=!seen[id];seen[id]=true;
      if(fresh){++first;if(has_category)++category;}
      if(!suppress){++total;if(flag)++flagged;}
      assert(state.Mark(id,has_category?&native_category:nullptr,flag,suppress)==fresh);
      assert(state.Has(id) && state.first_count==first && state.flagged_count==flagged && state.total_count==total && native_category==category);
      if(i%64u==0u) {
        const auto bytes=Encode(state);
        assert(bytes.size()==state.kBytes && Decode<N>(bytes)==state);
        // Compare the entire byte image against an independent per-bit
        // construction and explicit scalar endian encoding.
        std::vector<std::byte> expected(state.kBytes);
        const auto put=[&](size_t p,uint32_t word){for(unsigned j=0;j<4u;++j)expected[p+j]=std::byte((word>>(8u*(N==4096u?3u-j:j)))&255u);};
        put(0,state.leading);put(4u+N*4u,first);put(8u+N*4u,flagged);put(12u+N*4u,total);
        for(size_t bit=0;bit<seen.size();++bit)if(seen[bit]) {
          const auto at=4u+4u*(bit/32u)+(N==4096u?3u-(bit%32u)/8u:(bit%32u)/8u);
          expected[at]|=std::byte(1u<<(bit%8u));
        }
        assert(expected==bytes);
        assert(!Decode<N>(std::span<const std::byte>(bytes).first(bytes.size()-1u)));
      }
    }
    const auto old=state;
    assert(!state.Mark(uint32_t(state.kCapacity),&native_category,1u,0u));
    assert(!state.Mark(UINT32_MAX,&native_category,1u,0u));
    assert(old==state && native_category==category);
  };
  exercise.template operator()<512u>();exercise.template operator()<4096u>();
  UsaEventBits usa;
  assert(usa.Mark(0,nullptr,0,0)==true);
  assert(usa.Mark(131071,nullptr,1,0)==true);
  const std::array<IndexPair,2> map{{{0,16383},{131071,7}}};
  auto pc=ProjectToPc(usa,map);
  assert(pc && pc->Has(16383) && pc->Has(7) && pc->first_count==2 && pc->flagged_count==1 && pc->total_count==2);
  assert(!ProjectToPc(usa,std::span<const IndexPair>(map).first(1)));
  auto bad=map;bad[1].pc=bad[0].pc;assert(!ProjectToPc(usa,bad));
  bad=map;bad[1].usa=bad[0].usa;assert(!ProjectToPc(usa,bad));
  bad=map;bad[1].pc=16384;assert(!ProjectToPc(usa,bad));
  bad=map;bad[1].usa=131072;assert(!ProjectToPc(usa,bad));
  usa.leading=1;assert(!ProjectToPc(usa,map));
}
