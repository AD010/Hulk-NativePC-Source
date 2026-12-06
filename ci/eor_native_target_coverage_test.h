#pragma once
#include "../native_port/src/eor_original_clear_coverage.h"
#include <array>
#include <iostream>
#include <random>
#include <stdexcept>

namespace hulk::eor::tests {
inline void TestNativeTargetCoverageQueries() {
  using gpu::OriginalClearCoverage;
  using Rect=OriginalClearCoverage::Rect;
  const auto check=[](bool ok){if(!ok)throw std::runtime_error("Native target coverage mismatch");};
  std::mt19937 rng(0x825f84c0u);
  uint64_t cases=0;
  // Independent physical pixel-center oracle: an exact boundary belongs
  // to the interval on its right/bottom. No shared texel-edge mapper.
  const auto inside=[](int32_t x,int32_t y,const Rect& r,uint32_t sw,uint32_t sh,uint32_t hw,uint32_t hh) {
    const auto px=(2ull*uint32_t(x)+1u)*sw,py=(2ull*uint32_t(y)+1u)*sh;
    return 2ull*uint32_t(r[0])*hw<=px && px<2ull*uint32_t(r[2])*hw &&
           2ull*uint32_t(r[1])*hh<=py && py<2ull*uint32_t(r[3])*hh;
  };
  for(uint32_t run=0;run<512;++run) {
    constexpr uint32_t sw=8,sh=8;
    const uint32_t hw=1u+uint32_t(rng()%21),hh=1u+uint32_t(rng()%21);
    OriginalClearCoverage c;
    std::array<Rect,32> history{};
    for(size_t step=0;step<history.size();++step) {
      const int32_t x=int32_t(rng()%sw),y=int32_t(rng()%sh);
      const Rect r{x,y,x+1+int32_t(rng()%(sw-x)),y+1+int32_t(rng()%(sh-y))};
      history[step]=r;c.Add(r,sw,sh);
      for(uint32_t q=0;q<16;++q) {
        const int32_t a=int32_t(rng()%hw),b=int32_t(rng()%hh);
        const Rect query{a,b,a+1+int32_t(rng()%(hw-a)),b+1+int32_t(rng()%(hh-b))};
        bool expected=true;
        for(int32_t py=query[1];py<query[3] && expected;++py)
          for(int32_t px=query[0];px<query[2] && expected;++px) {
            bool covered=false;
            for(size_t i=0;i<=step && !covered;++i)covered=inside(px,py,history[i],sw,sh,hw,hh);
            expected=covered;
          }
        check(c.CoversMapped(query,sw,sh,hw,hh)==expected);++cases;
      }
    }
  }
  // Exhaustively check the containment fast path and the union fallback
  // on a noninteger host lattice. Overlapping L-shaped tiles must not
  // authorize their uncovered bounding-box corners.
  OriginalClearCoverage partial;
  constexpr std::array<Rect,2> tiles{{{1,1,6,3},{3,2,5,7}}};
  for(size_t step=0;step<tiles.size();++step) {
    check(!partial.Add(tiles[step],8,8));
    for(int32_t y=0;y<11;++y)for(int32_t x=0;x<13;++x)
      for(int32_t bottom=y+1;bottom<=11;++bottom)
        for(int32_t right=x+1;right<=13;++right) {
          bool expected=true;
          for(int32_t py=y;py<bottom && expected;++py)
            for(int32_t px=x;px<right && expected;++px) {
              bool covered=false;
              for(size_t i=0;i<=step && !covered;++i)
                covered=inside(px,py,tiles[i],8,8,13,11);
              expected=covered;
            }
          check(partial.CoversMapped({x,y,right,bottom},8,8,13,11)==expected);++cases;
        }
  }
  // Exercise the full bounded ledger: 64 separated one-pixel rectangles.
  OriginalClearCoverage full_ledger;
  for(int32_t y=0;y<16;y+=2)for(int32_t x=0;x<16;x+=2)
    check(!full_ledger.Add({x,y,x+1,y+1},16,16));
  for(int32_t y=0;y<16;++y)for(int32_t x=0;x<16;++x) {
    check(full_ledger.Covers({x,y,x+1,y+1},16,16)==(!(x&1)&&!(y&1)));++cases;
  }
  check(!full_ledger.Add({1,1,2,2},16,16));
  check(!full_ledger.Covers({1,1,2,2},16,16));++cases;
  check(full_ledger.Add({0,0,16,16},16,16));
  check(full_ledger.CoversMapped({0,0,2560,1600},16,16,2560,1600));++cases;
  check(!full_ledger.CoversMapped({0,0,2561,1600},16,16,2560,1600));++cases;
  // Retail source lattice, actual laptop native resolution, no resampling.
  OriginalClearCoverage screen;
  constexpr Rect first{0,0,1280,359};screen.Add(first,1280,720);
  for(int32_t y=0;y<1600;++y) {
    check(screen.CoversMapped({0,y,2560,y+1},1280,720,2560,1600)==inside(0,y,first,1280,720,2560,1600));++cases;
  }
  check(screen.Add({0,359,1280,720},1280,720));
  check(screen.CoversMapped({0,0,2560,1600},1280,720,2560,1600));++cases;
  check(!screen.CoversMapped({0,0,1,1},1280,719,2560,1600));++cases;
  check(!screen.CoversMapped({0,0,1,1},1280,720,0,1600));++cases;
  std::cout<<cases<<" native target coverage queries passed\n";
}
} // namespace hulk::eor::tests
