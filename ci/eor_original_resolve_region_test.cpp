#include "../native_port/src/eor_original_resolve_region.h"
#include "../native_port/src/eor_color_resolve_grid.h"
#include "../native_port/src/eor_resolve_texel_extents.h"
#include <cmath>
#include "../native_port/src/eor_original_clear_coverage.h"
#include "eor_native_target_coverage_test.h"
#include "eor_original_resolve_destination_test.h"
#include "eor_original_engine_screen_test.h"
#include <cassert>
#include <random>
#include <iostream>
using namespace hulk::eor::xdk;
int main(){
  {
    using namespace hulk::eor::gpu;
    unsigned cases=0;
    for(unsigned sw=1;sw<=8;++sw)for(unsigned sh=1;sh<=8;++sh)
    for(unsigned dw=1;dw<=8;++dw)for(unsigned dh=1;dh<=8;++dh)
    for(unsigned pw:{1u,3u,8u,16u})for(unsigned ph:{1u,5u,8u,16u}) {
      const auto g=InheritColorResolveGrid({sw,sh},{pw,ph},{dw,dh});
      unsigned x=0,y=0;
      for(unsigned i=1;i<=128;++i)if(i*sw==dw*pw){x=i;break;}
      if(x)for(unsigned j=1;j<=128;++j)if(j*sh==dh*ph){y=j;break;}
      assert(bool(g)==bool(x&&y));
      if(g)assert(g->width==x && g->height==y);
      ++cases;
    }
    assert(cases==65536u);
    assert((InheritColorResolveGrid({640,360},{1280,800},{1280,720})==ColorResolveGrid{2560,1600}));
    assert(!InheritColorResolveGrid({640,360},{1280,800},{641,361}));
    assert(!InheritColorResolveGrid({1,1},{16384,16384},{8192,8192}));
  }
  {
    using namespace hulk::eor::gpu;
    ResolveTexelExtents e{};
    assert(SetResolveTexelExtent(e,3,1280,720,2560,1600));
    assert(e[3][0]==1280 && e[3][1]==720 && e[0][0]==0 && e[3][2]==0);
    assert(SetResolveTexelExtent(e,7,1024,1024,1024,1024));
    assert(e[7][0]==0);
    assert(!SetResolveTexelExtent(e,16,1280,720,2560,1600));
    assert(!SetResolveTexelExtent(e,3,0,720,2560,1600));
    assert(e[3][0]==1280);
    assert(!SetResolveTexelExtent(e,3,8193,720,2560,1600));
    assert(!SetResolveTexelExtent(e,3,1280,720,2560,0));
    assert(SetResolveTexelExtent(e,3,1280,720,1280,720));
    assert(e[3][0]==0);
    for(unsigned w=1;w<=8192;++w)for(unsigned h: {1u,720u,8192u}) {
      assert(SetResolveTexelExtent(e,1,w,h,2560,1600));
      const double dx=e[1][0]?e[1][0]:2560;
      const double dy=e[1][1]?e[1][1]:1600;
      assert(std::abs((0.5/dx)*w-0.5)<1e-12);
      assert(std::abs((-1.5/dy)*h+1.5)<1e-12);
    }
  }
  hulk::eor::tests::resolve_destination::Test();
  hulk::eor::tests::engine_screen::Test();
  hulk::eor::tests::TestNativeTargetCoverageQueries();
  OriginalResolveRegion full{{0,0,1280,720},{0,0}};
  auto f=MapOriginalResolveRegion(full,1280,720,1280,720,2560,1600,2560,1600);
  assert(f && f->IsFull(2560,1600));
  OriginalResolveRegion partial{{8,16,32,48},{40,8}};
  auto p=MapOriginalResolveRegion(partial,64,64,64,64,128,128,128,128);
  assert(p && (p->source==std::array<int32_t,4>{16,32,64,96}) && (p->destination==std::array<int32_t,2>{80,16}));
  assert(!MapOriginalResolveRegion(partial,64,64,64,64,128,128,64,64));
  assert(!MapOriginalResolveRegion(partial,64,64,64,64,129,129,129,129));
  // 16:10 output uses a fractional vertical scale. Same-position and
  // integer-host translations preserve the source pixel lattice.
  OriginalResolveRegion aligned{{8,8,32,48},{8,8}};
  auto wide=MapOriginalResolveRegion(aligned,1280,720,1280,720,2560,1600,2560,1600);
  assert(wide && (wide->source==std::array<int32_t,4>{16,18,64,107}) &&
         (wide->destination==std::array<int32_t,2>{16,18}));
  aligned.destination={16,80}; // +72 guest Y = +160 host pixels
  wide=MapOriginalResolveRegion(aligned,1280,720,1280,720,2560,1600,2560,1600);
  assert(wide && (wide->destination==std::array<int32_t,2>{32,178}));
  aligned.destination={16,16}; // fractional host translation cannot CopyTexture
  assert(!MapOriginalResolveRegion(aligned,1280,720,1280,720,2560,1600,2560,1600));
  // Tile coverage: consecutive original scanlines partition the actual
  // host target at fractional scale, with no dropped or duplicate row.
  for(const uint32_t host_h : {1080u,1440u,1600u,2160u}) {
    int32_t previous=0;
    for(int32_t y=0;y<720;++y) {
      OriginalResolveRegion tile{{0,y,1280,y+1},{0,y}};
      const auto m=MapOriginalResolveRegion(tile,1280,720,1280,720,
                                            2560,host_h,2560,host_h);
      assert(m && m->source[1]==previous && m->source[3]>previous);
      // At a half-pixel tie, the boundary pixel belongs to the next tile.
      const int32_t expected=static_cast<int32_t>(
          (2ull*uint32_t(y+1)*host_h+719u)/1440u);
      assert(m->source[3]==expected && m->destination[1]==previous);
      previous=m->source[3];
    }
    assert(previous==static_cast<int32_t>(host_h));
  }
  partial.destination={48,8};assert(!ValidOriginalResolveRegion(partial,64,64,64,64));
  partial.destination={-1,0};assert(!ValidOriginalResolveRegion(partial,64,64,64,64));
  partial={{0,0,16,16},{0,0}};assert(ValidOriginalResolveRegion(partial,16,16,16,16));
  // A tiled shadow atlas can receive many repeated writes to one region.
  // Repetition must not exhaust the exact coverage ledger.
  using hulk::eor::gpu::OriginalClearCoverage;
  OriginalClearCoverage c;
  for(int i=0;i<1000;++i)assert(!c.Add({0,0,1024,1024},2048,1024));
  assert(c.Add({1024,0,2048,1024},2048,1024));
  OriginalClearCoverage strips;
  for(int x=0;x<256;++x)assert(strips.Add({x,0,x+1,128},256,128)==(x==255));
  OriginalClearCoverage l;
  assert(!l.Add({0,0,8,4},8,8));
  assert(!l.Add({0,4,4,8},8,8));
  assert(!l.Covers({4,4,8,8},8,8));
  assert(l.Covers({0,0,4,8},8,8));
  assert(l.Add({4,4,8,8},8,8));
  // Deterministic per-pixel oracle: no false coverage from compaction.
  std::mt19937 rng(493);
  for(int run=0;run<1000;++run){
    OriginalClearCoverage x;
    bool pixels[8][8]{};
    for(int step=0;step<40;++step){
      int a=int(rng()%8),b=int(rng()%8),d=a+1+int(rng()%(8-a)),e=b+1+int(rng()%(8-b));
      for(int y=b;y<e;++y)for(int i=a;i<d;++i)pixels[y][i]=true;
      bool all=true;for(auto& row:pixels)for(bool z:row)all&=z;
      assert(x.Add({a,b,d,e},8,8)==all);
      for(int y=0;y<8;++y)for(int i=0;i<8;++i)assert(x.Covers({i,y,i+1,y+1},8,8)==pixels[y][i]);
    }
  }
  std::cout<<"Resolve region mapping/bounds tests passed\n";
}
