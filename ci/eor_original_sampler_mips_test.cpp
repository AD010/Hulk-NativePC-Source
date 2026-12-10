#include "../native_port/src/eor_original_sampler_mips.h"
#include "../native_port/src/eor_original_scalar_fetch_signs.h"
#undef NDEBUG
#include <cassert>
#include <cmath>
#include <iostream>
using namespace hulk::eor::gpu;
static void TestSignedExpandedFloat() {
  constexpr std::array<uint32_t,6> observed{0x82004956u,0x1637d01du,0x001fe0ffu,0x00280d11u,3u,0xa00u};
  static_assert(IsOriginalSignedExpandedFloat2D(observed));
  static_assert(OriginalScalarFetchSignsMatch(observed,false,true));
  static_assert(!OriginalScalarFetchSignsMatch(observed,false,false));
  static_assert(!OriginalScalarFetchSignsMatch(observed,true,true));
  for(uint32_t signs=0;signs<1024;++signs) {
    auto fetch=observed;fetch[0]=(fetch[0]&~1023u)|signs;
    assert(OriginalScalarFetchSignsMatch(fetch,false,true)==(signs==2u || signs==0x156u));
    assert(OriginalScalarFetchSignsMatch(fetch,false,false)==(signs==2u));
    assert(OriginalScalarFetchSignsMatch(fetch,true,true)==(signs==254u));
    assert(OriginalScalarFetchSignsMatch(fetch,true,false)==(signs==254u));
  }
  for(uint32_t format=0;format<64;++format) {
    auto fetch=observed;fetch[1]=(fetch[1]&~63u)|format;
    assert(OriginalScalarFetchSignsMatch(fetch,false,true)==(format==0x1du));
  }
  for(unsigned bit=0;bit<19;++bit) {
    auto fetch=observed;fetch[3]^=1u<<bit;
    assert(!OriginalScalarFetchSignsMatch(fetch,false,true));
  }
  auto fetch=observed;fetch[1]|=1u<<10;
  assert(!IsOriginalSignedExpandedFloat2D(fetch));
  fetch=observed;fetch[2]|=1u<<26;
  assert(!IsOriginalSignedExpandedFloat2D(fetch));
  fetch=observed;fetch[3]|=1u<<28;
  assert(!IsOriginalSignedExpandedFloat2D(fetch));
  for(uint32_t dim=0;dim<4;++dim) {
    fetch=observed;fetch[5]=(fetch[5]&~(3u<<9))|(dim<<9);
    assert(IsOriginalSignedExpandedFloat2D(fetch)==(dim==1u));
  }
  const auto suffix=PlanOriginalMipWindow(1024u,1024u,3u,256u,256u);
  assert(suffix && suffix->base==2u && suffix->count==1u);
  const auto lod=PlanOriginalSamplerMipRange(256u,256u,suffix->count,true,false,0u,0u,false);
  assert(lod && lod->lo==0u && lod->hi==0u);
}
static void TestRun350SamplerFetches() {
  // Captured descriptors; available mip counts are test inputs, not archive evidence.
  constexpr std::array<uint32_t,6> particle{0x820048feu,0x14123014u,0x001fe0ffu,0x00a80d10u,0x183u,0x14133a00u};
  constexpr std::array<uint32_t,6> tone{0x08004802u,0x0fdca086u,0x000003ffu,0x00280c14u,3u,0x200u};
  for(uint32_t levels=1;levels<=9;++levels) {
    const auto r=PlanOriginalScalarFetchMipRange(particle,256,256,levels,false);
    assert(bool(r)==(levels>=7));
    if(r)assert(r->lo==0 && r->hi==6);
  }
  const auto row=PlanOriginalScalarFetchMipRange(tone,1024,1,1,false);
  assert(row && row->lo==0 && row->hi==0);
  auto bad=particle;bad[3]=(bad[3]&~(3u<<23))|(3u<<23);
  assert(!PlanOriginalScalarFetchMipRange(bad,256,256,9,false));
  for(uint32_t min=0;min<16;++min)for(uint32_t max=0;max<16;++max)
    for(uint32_t mode=0;mode<4;++mode)for(unsigned present=0;present<4;++present)
      for(bool force:{false,true}) {
        auto f=particle;
        f[3]=(f[3]&~(3u<<23))|(mode<<23);
        f[4]=(f[4]&~0x3fcu)|(min<<2)|(max<<6);
        if(!(present&1u))f[1]&=~(0x1ffffu<<12);
        if(!(present&2u))f[5]&=~(0x1ffffu<<12);
        const auto got=PlanOriginalScalarFetchMipRange(f,256,256,9,force);
        const auto ref=(!force && mode==3u)?std::nullopt:
            PlanOriginalSamplerMipRange(256,256,9,(present&1u)!=0,(present&2u)!=0,min,max,!force && mode==2u);
        assert(bool(got)==bool(ref));
        if(got)assert(got->lo==ref->lo && got->hi==ref->hi);
      }
}
static void TestNativeWorldMips() {
  uint64_t cases=0;
  for(uint32_t w=2;w<=8192;w*=2)for(uint32_t h=2;h<=8192;h*=2) {
    const auto levels=static_cast<uint32_t>(std::bit_width(std::max(w,h)));
    for(uint32_t base=1;base<levels;++base) {
      const uint32_t gw=std::max(1u,w>>base),gh=std::max(1u,h>>base);
      const auto window=PlanOriginalMipWindow(w,h,levels,gw,gh);
      assert(window && window->base==base);
      for(uint32_t hi=0;hi<window->count;++hi)for(bool eligible:{false,true}) {
        const auto plan=PlanNativeWorldMipBinding(w,h,gw,gh,*window,{0,hi},eligible);
        const bool promote=eligible && hi && (uint64_t(gw)<<base)==w && (uint64_t(gh)<<base)==h;
        assert(plan.window.base==(promote?0u:base));
        assert(plan.window.count==(promote?levels:window->count));
        assert(plan.range.lo==0 && plan.range.hi+plan.window.base==hi+base);
        if(promote) {
          for(int q=0;q<=int(hi*4)+8;++q) {
            const double lod=double(q)/4;
            assert(base+std::clamp(lod,0.,double(hi))==std::clamp(lod+base,0.,double(plan.range.hi)));
            ++cases;
          }
          // A full-size texel footprint may access the original top mip.
          assert(std::clamp(-double(base)+base,0.,double(plan.range.hi))==0.);
        }
        ++cases;
      }
    }
  }
  for(auto plan:{PlanNativeWorldMipBinding(513,257,256,128,{1,9},{0,8},true),
                 PlanNativeWorldMipBinding(512,256,256,128,{1,9},{1,8},true),
                 PlanNativeWorldMipBinding(512,256,256,128,{1,9},{0,9},true)})
    assert(plan.window.base==1u);
  std::cout<<"World mip binding and physical LOD comparisons: "<<cases<<" PASS\n";
}
static void TestNativeWorldNpotMips() {
  uint64_t cases=0, promoted=0, npot=0;
  for(uint32_t w=1;w<=256;++w)for(uint32_t h=1;h<=256;++h) {
    const auto levels=static_cast<uint32_t>(std::bit_width(std::max(w,h)));
    for(uint32_t b=1;b<levels;++b) {
      const uint32_t gw=std::max(1u,w>>b),gh=std::max(1u,h>>b);
      const auto window=PlanOriginalMipWindow(w,h,levels,gw,gh);
      assert(window && window->base==b);
      for(uint32_t hi=0;hi<window->count;++hi)for(bool eligible:{false,true}) {
        const bool promote=eligible && hi && (uint64_t(gw)<<b)==w && (uint64_t(gh)<<b)==h;
        const auto plan=PlanNativeWorldMipBinding(w,h,gw,gh,*window,{0,hi},eligible);
        assert(plan.window.base==(promote?0u:b));
        assert(plan.window.count==(promote?levels:window->count));
        assert(plan.range.lo==0 && plan.range.hi+plan.window.base==hi+b);
        if(promote) {
          ++promoted;
          if(!std::has_single_bit(w)||!std::has_single_bit(h))++npot;
          for(uint32_t l=0;l<window->count;++l) {
            assert(std::max(1u,w>>(b+l))==std::max(1u,gw>>l));
            assert(std::max(1u,h>>(b+l))==std::max(1u,gh>>l));
          }
          for(double lod:{-double(b),0.,.25,1.,double(hi),double(hi)+1.}) {
            const double expected=lod<0?std::max(0.,lod+b):b+std::clamp(lod,0.,double(hi));
            assert(std::abs(expected-std::clamp(lod+b,0.,double(plan.range.hi)))<1e-10);
          }
        }
        ++cases;
      }
    }
  }
  for(auto plan:{PlanNativeWorldMipBinding(513,257,256,128,{1,9},{0,8},true),
                 PlanNativeWorldMipBinding(512,1,256,1,{1,9},{0,8},true),
                 PlanNativeWorldMipBinding(0,384,0,192,{1,8},{0,7},true),
                 PlanNativeWorldMipBinding(768,384,384,192,{1,9},{1,8},true),
                 PlanNativeWorldMipBinding(768,384,384,192,{1,9},{0,9},true)})assert(plan.window.base==1u);
  std::cout<<cases<<" cases, "<<promoted<<" promoted, "<<npot<<" NPOT promoted\n";
}
int main() {
  TestNativeWorldNpotMips();
  TestNativeWorldMips();
  TestRun350SamplerFetches();
  TestSignedExpandedFloat();
  auto top=PlanOriginalMipWindow(2048,1024,12,2048,1024);
  assert(top && top->base==0 && top->count==12);
  auto resident=PlanOriginalMipWindow(2048,1024,12,256,128);
  assert(resident && resident->base==3 && resident->count==9);
  auto tail=PlanOriginalMipWindow(2048,1024,12,1,1);
  assert(tail && tail->base==11 && tail->count==1);
  auto odd=PlanOriginalMipWindow(513,257,10,256,128);
  assert(odd && odd->base==1 && odd->count==9);
  assert(!PlanOriginalMipWindow(2048,1024,12,256,256));
  assert(!PlanOriginalMipWindow(2048,1024,3,256,128));
  assert(!PlanOriginalMipWindow(8,8,5,1,1));
  assert(!PlanOriginalMipWindow(0,8,1,1,1));
  auto range=PlanOriginalSamplerMipRange(256,128,9,true,true,0,8,false);
  assert(range && range->lo==0 && range->hi==8);
  range=PlanOriginalSamplerMipRange(256,128,9,false,true,0,8,false);
  assert(range && range->lo==1 && range->hi==8);
  range=PlanOriginalSamplerMipRange(256,128,9,true,true,2,8,true);
  assert(range && range->lo==2 && range->hi==2);
  assert(!PlanOriginalSamplerMipRange(256,128,8,true,true,0,8,false));
  assert(!PlanOriginalSamplerMipRange(256,128,9,false,false,0,0,false));
  assert(!PlanOriginalSamplerMipRange(256,128,9,true,true,16,0,false));
  for(uint32_t w=1;w<=8192;w*=2) {
    for(uint32_t h=1;h<=8192;h*=2) {
      const auto levels=static_cast<uint32_t>(std::bit_width(std::max(w,h)));
      for(uint32_t base=0;base<levels;++base) {
        const auto gw=std::max(1u,w>>base),gh=std::max(1u,h>>base);
        const auto view=PlanOriginalMipWindow(w,h,levels,gw,gh);
        assert(view && view->base==base && view->count==levels-base);
        const auto lod=PlanOriginalSamplerMipRange(gw,gh,view->count,true,true,0,15,false);
        assert(lod && lod->hi==view->count-1);
      }
    }
  }
}
