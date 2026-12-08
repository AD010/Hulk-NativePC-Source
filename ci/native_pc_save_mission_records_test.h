#pragma once
#include "../native_port/src/native_pc_save_mission_records.h"
#include <algorithm>
#include <cstdlib>
#include <random>

inline void TestNativePcSaveMissionRecords() {
  using namespace hulk::save::missions;
  const auto check=[](bool value){if(!value)std::abort();};
  std::mt19937 rng(0x822cdcc8u);
  for(unsigned trial=0;trial<4096;++trial) {
    std::vector<Record> expected;
    std::vector<std::byte> usa;
    const size_t count=1u+(rng()%32u);
    for(size_t i=0;i<count;++i) {
      const uint32_t id=uint32_t(i+1u)*0x1020304u+trial;
      const unsigned flags=unsigned(rng()%4u);
      expected.push_back({id,(flags&1u)!=0,(flags&2u)!=0});
      for(unsigned b=0;b<4;++b)usa.push_back(std::byte((id>>(8u*(3u-b)))&255u));
      usa.push_back(std::byte(((flags&1u)?0x80u:0u)|((flags&2u)?0x40u:0u)));
      usa.resize(usa.size()+7u);
    }
    const auto decoded=Decode(usa,Order::Usa);
    check(decoded && *decoded==expected);
    const auto pc=EncodePc(expected);
    check(pc && Decode(*pc,Order::Pc)==decoded);
    check(pc->size()==usa.size());
    for(size_t i=0;i<count;++i) {
      for(size_t b=0;b<4;++b)check((*pc)[i*kStride+b]==usa[i*kStride+3u-b]);
      check(std::to_integer<unsigned>((*pc)[i*kStride+4])==
            ((expected[i].first?1u:0u)|(expected[i].second?2u:0u)));
    }
    auto bad=usa;bad[4]|=std::byte{1};check(!Decode(bad,Order::Usa));
    bad=usa;bad[11]=std::byte{1};check(!Decode(bad,Order::Usa));
    bad=usa;bad.pop_back();check(!Decode(bad,Order::Usa));
    std::vector<uint32_t> target;
    for(const auto& r:expected)target.push_back(r.id);
    std::reverse(target.begin(),target.end());
    auto reversed=expected;std::reverse(reversed.begin(),reversed.end());
    check(ProjectRetail(expected,target)==std::optional{reversed});
    auto extra=expected;extra.push_back({0xffffffffu,false,false});
    check(ProjectRetail(extra,target)==std::optional{reversed});
    extra.back().first=true;check(!ProjectRetail(extra,target));
    extra.back().first=false;extra.back().second=true;check(!ProjectRetail(extra,target));
    extra.back().id=extra.front().id;check(!EncodePc(extra) && !ProjectRetail(extra,target));
    target.push_back(target.front());check(!ProjectRetail(expected,target));
    target.back()=0;check(!ProjectRetail(expected,target));
  }
  check(!Decode({},static_cast<Order>(99)));
}
