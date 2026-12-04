#include "../native_port/src/eor_native_sample_relayout.h"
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
  const NativeSampleGrid screen{1280,720},half{640,360},quarter{320,180};
  const NativeSampleGrid native{2560,1600},native_half{1280,800};
  assert(MapOriginalOffscreenSampleGrid(half,screen,native,true,4u)==native_half);
  assert(MapOriginalOffscreenSampleGrid(half,screen,native,false,4u)==half);
  assert(MapOriginalOffscreenSampleGrid(half,screen,native,true,1u)==half);
  assert(MapOriginalOffscreenSampleGrid(quarter,screen,native,true,4u)==quarter);
  assert(MapOriginalOffscreenSampleGrid(half,screen,screen,true,4u)==half);
  assert(!MapOriginalOffscreenSampleGrid(half,screen,{2561,1600},true,4u));
  assert(!MapOriginalOffscreenSampleGrid(half,screen,{2560,1601},true,4u));
  assert(!MapOriginalOffscreenSampleGrid(screen,screen,native,true,4u));
  assert(!MapOriginalOffscreenSampleGrid({},screen,native,true,4u));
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
