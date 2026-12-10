#include "../native_port/src/eor_native_sample_relayout.h"
#include "../native_port/src/eor_original_surface_backing.h"
#include <cassert>
#include <cstdint>
#include <cstddef>
#include <initializer_list>
#include <vector>
using namespace hulk::eor::gpu;

int main() {
  const OriginalSampleLayout large{1280,720,1280,1,1024};
  const OriginalSampleLayout small{640,360,640,4,1024};
  assert(SameOriginalFourSampleRectangle(large,small));
  assert(SameOriginalFourSampleRectangle(small,large));
  auto wrong=small;wrong.base_tile=1025;assert(!SameOriginalFourSampleRectangle(large,wrong));
  wrong=small;wrong.pitch=641;assert(!SameOriginalFourSampleRectangle(large,wrong));
  wrong=small;wrong.height=359;assert(!SameOriginalFourSampleRectangle(large,wrong));
  wrong=small;wrong.samples=2;assert(!SameOriginalFourSampleRectangle(large,wrong));
  wrong=large;wrong.base_tile=2000;
  auto other=small;other.base_tile=2000;assert(!SameOriginalFourSampleRectangle(wrong,other));
  // Source import only: compare against a tile enumeration oracle, not
  // a native allocation constraint. Includes exact end-of-store ranges.
  uint64_t cases=0;
  for(uint32_t pitch:{1u,79u,80u,81u,640u,1280u,16383u})
  for(uint32_t height:{1u,15u,16u,17u,360u,720u,8192u})
  for(uint32_t samples:{1u,4u}) {
    const uint32_t scale=samples==4u?2u:1u;
    uint64_t count=0;
    for(uint32_t row=0;row<height*scale;row+=16u)
      for(uint32_t col=0;col<pitch*scale;col+=80u)++count;
    for(uint32_t base=0;base<=2048u;++base) {
    const auto range=Original32BitSampleRange(pitch,height,samples,base);
    assert(bool(range)==(base<2048u && count<=2048u-base));
    if(range)assert(range->first==base && range->end==base+count);
    ++cases;
    }
  }
  assert(cases==200802u);
  assert(!Original32BitSampleRange(UINT32_MAX,UINT32_MAX,4u,0u));
  assert(!Original32BitSampleRange(0u,720u,1u,0u));
  assert(!Original32BitSampleRange(1280u,720u,2u,0u));
  const NativeSampleGrid screen{1280,720},half{640,360},quarter{320,180};
  const NativeSampleGrid native{2560,1600},native_half{1280,800};
  assert(MapOriginalOffscreenSampleGrid(half,screen,native,true,4u)==native_half);
  assert(MapOriginalOffscreenSampleGrid(half,screen,native,false,4u)==half);
  assert(MapOriginalOffscreenSampleGrid(half,screen,native,true,1u)==half);
  assert(MapOriginalOffscreenSampleGrid(quarter,screen,native,true,4u)==quarter);
  assert(MapOriginalOffscreenSampleGrid(half,screen,screen,true,4u)==half);
  assert((MapOriginalOffscreenSampleGrid(half,screen,{2561,1600},true,4u)==NativeSampleGrid{1281,800}));
  assert((MapOriginalOffscreenSampleGrid(half,screen,{2560,1601},true,4u)==NativeSampleGrid{1280,801}));
  assert((MapOriginalOffscreenSampleGrid(half,screen,{2561,1601},true,4u)==NativeSampleGrid{1281,801}));
  assert((NativeFourSampleGrid({UINT32_MAX,UINT32_MAX})==NativeSampleGrid{2147483648u,2147483648u}));
  assert(!MatchesNativeFourSampleGrid({0,1},{0,1}));
  assert(!MatchesNativeFourSampleGrid({2561,1601},{1280,800}));
  assert(!MatchesNativeFourSampleGrid({2561,1601},{1282,801}));
  // All parity combinations, including single-pixel axes. A distinct
  // integer at every real pixel detects swaps, lost edges and duplication.
  uint64_t checked=0,padding=0;
  for(uint32_t w=1;w<=64u;++w)for(uint32_t h=1;h<=64u;++h) {
    const NativeSampleGrid single{w,h};const auto four=NativeFourSampleGrid(single);
    assert(MatchesNativeFourSampleGrid(single,four));
    assert(NeedsNativeSampleEdgePadding(single)==bool((w%2u)||(h%2u)));
    assert(!PaddedSingleToFourSource(single,four.width,0,0));
    assert(!PaddedSingleToFourSource(single,0,four.height,0));
    assert(!PaddedSingleToFourSource(single,0,0,4));
    std::vector<uint32_t> msaa(size_t(four.width)*four.height*4u);
    for(uint32_t y=0;y<four.height;++y)for(uint32_t x=0;x<four.width;++x)
    for(uint32_t i=0;i<4u;++i) {
      const auto at=PaddedSingleToFourSource(single,x,y,i);
      assert(at && at->sample==0u && at->x<w && at->y<h);
      const uint32_t sx=2u*x+(i%2u),sy=2u*y+(i/2u);
      assert(at->x==(sx<w?sx:w-1u) && at->y==(sy<h?sy:h-1u));
      if(sx>=w || sy>=h)++padding;
      msaa[(size_t(y)*four.width+x)*4u+i]=at->y*w+at->x;
      ++checked;
    }
    for(uint32_t y=0;y<h;++y)for(uint32_t x=0;x<w;++x) {
      const auto at=FourToSingleSource(x,y);
      assert(msaa[(size_t(at.y)*four.width+at.x)*4u+at.sample]==y*w+x);
    }
  }
  assert(checked==UINT64_C(4460544) && padding==UINT64_C(134144));
  assert(!MapOriginalOffscreenSampleGrid(screen,screen,native,true,4u));
  assert(!MapOriginalOffscreenSampleGrid({},screen,native,true,4u));
  // Exhaustively compare closure against independent reachability on
  // every undirected graph of five vertices, for every seed set.
  // IDs 1..5 are actual owners, 6 is unrelated, zero is invalid.
  for(uint32_t edges=0;edges<1024u;++edges) {
    std::set<std::pair<uint32_t,uint32_t>> pairs;
    uint32_t bit=0;
    for(uint32_t a=1;a<=5;++a)for(uint32_t b=a+1;b<=5;++b,++bit)
      if(edges&(1u<<bit))pairs.emplace(a,b);
    for(uint32_t seed=0;seed<32u;++seed) {
      std::set<uint32_t> actual,expected;
      for(uint32_t i=1;i<=5;++i)if(seed&(1u<<(i-1u))) {
        actual.insert(i);expected.insert(i);
      }
      std::vector<uint32_t> stack(expected.begin(),expected.end());
      while(!stack.empty()) {
        const auto at=stack.back();stack.pop_back();
        for(const auto& [a,b]:pairs) {
          const auto next=a==at?b:b==at?a:0u;
          if(next && expected.insert(next).second)stack.push_back(next);
        }
      }
      auto invalid=pairs;invalid.emplace(0u,1u);invalid.emplace(0u,6u);
      PropagateNativeSampleGridOwners(actual,invalid);
      assert(actual==expected && !actual.contains(6u) && !actual.contains(0u));
      PropagateNativeSampleGridOwners(actual,invalid);
      assert(actual==expected);
    }
  }
  // Test EVERY sample of both source and two actual host extents.
  for(const auto w:{1280u,2560u}) {
    const uint32_t h=w==1280u?720u:1600u;
    std::vector<uint32_t> samples(std::size_t(w)*h,UINT32_MAX);
    for(uint32_t y=0;y<h/2u;++y)for(uint32_t x=0;x<w/2u;++x)for(uint32_t i=0;i<4u;++i) {
      const auto p=SingleToFourSource(x,y,i);
      assert(p.x<w && p.y<h && p.sample==0u);
      const auto inv=FourToSingleSource(p.x,p.y);
      assert(inv.x==x && inv.y==y && inv.sample==i);
      const auto index=std::size_t(p.y)*w+p.x;
      assert(samples[index]==UINT32_MAX);
      samples[index]=uint32_t((std::size_t(y)*(w/2u)+x)*4u+i);
    }
    for(uint32_t y=0;y<h;++y)for(uint32_t x=0;x<w;++x) {
      const auto inv=FourToSingleSource(x,y);
      assert(samples[std::size_t(y)*w+x]==(std::size_t(inv.y)*(w/2u)+inv.x)*4u+inv.sample);
    }
  }
}
