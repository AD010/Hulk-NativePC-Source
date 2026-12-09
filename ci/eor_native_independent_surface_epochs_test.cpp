#include "../native_port/src/eor_native_independent_surface_epochs.h"
#include <cstdlib>
#include <iostream>
#include <optional>
using namespace hulk::eor::gpu;
static void Check(bool v){if(!v)std::abort();}
static void TestNativeSampledAttachmentAlias(){
  std::array<uint32_t,16> objects{};
  for(uint32_t slot=0;slot<16;++slot) {
    objects.fill(4u);objects[slot]=8u;
    const auto is_attachment=[](uint32_t id){return id==8u;};
    for(uint32_t mask=0;mask<=0xffffu;++mask)
      Check(NativeSampledAttachmentAlias(objects,mask,is_attachment)==bool(mask&(1u<<slot)));
    Check(NativeSampledAttachmentAlias(objects,std::nullopt,is_attachment));
    Check(NativeSampledAttachmentAlias(objects,0x10000u,is_attachment));
    objects[slot]=0;
    Check(!NativeSampledAttachmentAlias(objects,std::nullopt,is_attachment));
  }
  std::array<uint32_t,4> vs{0,4,8,12};
  for(uint32_t mask=0;mask<32u;++mask) {
    Check(NativeSampledAttachmentAlias(vs,mask,[](uint32_t id){return id==8u;})==
        (mask>=16u || bool(mask&4u)));
  }
  std::cout<<"1048576 pixel sampler alias cases plus vertex and missing-mask cases passed\n";
}
static void TestIndependentUpperSelections(){
  uint64_t count=0;
  for(uint32_t bound=0;bound<=14u;bound+=2u){
    NativeIndependentUpperSelections s;
    std::array<uint32_t,3> ids{};
    for(uint32_t i=0;i<3;++i)if(bound&(2u<<i))ids[i]=10u+i;
    Check(!s.Draw(0));Check(s.Observe(ids));
    Check(s.Draw(std::nullopt)==(bound==0));
    uint32_t blocked=0;
    for(uint32_t i=0;i<3;++i)if(ids[i])blocked|=15u<<(4u*(i+1u));
    for(uint32_t mask=0;mask<=0xffffu;++mask){
      Check(s.Draw(mask)==((mask&blocked)==0));
      Check(OriginalUpperColorWritesDisabled(bound,mask)==((mask&blocked)==0));
      ++count;
    }
    if(bound)Check(!s.Draw(0x10000u));
    for(uint32_t slot=1;slot<=3;++slot){
      auto bad=ids;bad[slot-1]^=0x100u;
      Check(!s.Observe(bad));Check(s.Observe(ids));
      Check(s.Bind(slot,bad[slot-1]));Check(!s.Observe(ids));Check(s.Observe(bad));
      Check(s.Bind(slot,ids[slot-1]));Check(s.Observe(ids));
    }
    Check(!s.Bind(0,4));Check(!s.Bind(4,4));Check(s.Observe(ids));
  }
  NativeIndependentUpperSelections s;Check(s.Bind(2,2));
  Check(!s.Observe({1,3,4}));Check(s.Observe({9,2,8}));
  Check(!OriginalUpperColorWritesDisabled(1,0));Check(!OriginalUpperColorWritesDisabled(16,0));
  std::cout<<count<<" upper mask combinations plus selection transitions passed\n";
}
static void TestUpperMrtContent(){
  using U=NativeIndependentUpperSelections;
  uint64_t cases=0;
  for(uint32_t slot=1;slot<=3;++slot)for(uint32_t w=2;w<=128;++w)for(uint32_t x=1;x<w;++x) {
    U u;std::array<uint32_t,3> ids{};ids[slot-1]=16u;Check(u.Observe(ids));
    std::array<U::Extent,3> sizes{};sizes[slot-1]={w,8};auto mask=15u<<(4u*slot);
    Check(!u.Draw(mask,sizes));Check(!u.Resolve(slot,16,{w,8}));
    Check(u.Clear(slot,U::Rect{0,0,int32_t(x),8},{w,8}));Check(!u.ReadyForOpenPrefix());
    Check(!u.Draw(mask,sizes));Check(u.Draw(15u,sizes));
    Check(!u.Clear(slot,U::Rect{0,0,1,8},{w+1u,8}));
    Check(u.Clear(slot,U::Rect{int32_t(x),0,int32_t(w),8},{w,8}));
    Check(u.ReadyForOpenPrefix());Check(u.Draw(mask,sizes));Check(u.Resolve(slot,16,{w,8}));
    Check(!u.Resolve(slot,20,{w,8}));Check(!u.Resolve(slot,16,{w+1u,8}));
    auto wrong=sizes;wrong[slot-1][0]++;Check(!u.Draw(mask,wrong));
    Check(u.Bind(slot,16));Check(!u.Draw(mask,sizes));Check(!u.Resolve(slot,16,{w,8}));
    Check(u.Clear(slot,std::nullopt,{w,8}));Check(u.Draw(mask,sizes));
    Check(u.Bind(slot,0));Check(!u.Resolve(slot,16,{w,8}));Check(!u.Clear(slot,std::nullopt,{w,8}));++cases;
  }
  std::cout<<cases<<" upper MRT clear/resolve lifetime cases passed\n";
}
static void TestDestinationIndependentColor(){
  uint64_t trials=0;
  using U=NativeIndependentUpperSelections;
  for(uint32_t bound=0;bound<=14u;bound+=2u)for(uint32_t read=0;read<=14u;read+=2u)
  for(uint32_t ready=0;ready<=14u;ready+=2u){
    U u;std::array<uint32_t,3> ids{};std::array<U::Extent,3> sizes{};
    for(uint32_t slot=1;slot<=3;++slot)if(bound&(1u<<slot)){ids[slot-1]=slot*4u;sizes[slot-1]={8,8};}
    Check(u.Observe(ids));
    for(uint32_t slot=1;slot<=3;++slot)if(bound&ready&(1u<<slot))Check(u.Clear(slot,std::nullopt,{8,8}));
    for(uint32_t enabled=0;enabled<=14u;enabled+=2u){
      uint32_t mask=0;for(uint32_t slot=1;slot<=3;++slot)if(enabled&(1u<<slot))mask|=15u<<(4u*slot);
      Check(u.Draw(mask,sizes,read)==((bound&read&enabled&~ready)==0));
      for(uint32_t slot=1;slot<=3;++slot)Check(u.Resolve(slot,ids[slot-1],{8,8})==bool(bound&ready&(1u<<slot)));
      ++trials;
    }
  }
  for(unsigned i=0;i<10000u;++i)for(uint32_t control=0;control<4u;++control)for(bool color_read:{false,true})for(bool ready:{false,true}){
    NativeIndependentSurfaceEpochs e;Check(e.Observe(4u,8u));Check(e.FullClear(0x30u));
    if(ready)Check(e.FullClear(1u));
    Check(e.DrawWithTests(control|0x10u,color_read)==(!color_read||ready));
    Check(e.Resolve(0)==ready);++trials;
  }
  U partial;Check(partial.Observe({4,0,0}));Check(partial.Clear(1,U::Rect{0,0,4,8},{8,8}));
  Check(partial.Draw(0xf0u,{{{8,8},{},{}}},0));Check(!partial.Draw(0xf0u,{{{9,8},{},{}}},0));
  Check(!partial.ReadyForOpenPrefix());Check(!partial.Resolve(1,4,{8,8}));
  std::cout<<trials<<" destination-independent color admission cases passed\n";
}
static void TestFullColorOverwriteLifetime(){
  uint64_t count=0;
  for(uint32_t w=1;w<=128;++w)for(uint32_t h=1;h<=128;++h)for(bool partial:{false,true}){
    NativeIndependentSurfaceEpochs e;
    Check(!e.CreditFullColorOverwrite({w,h}));
    Check(e.Observe(4,8));
    Check(!e.CreditFullColorOverwrite({0,h}));
    Check(!e.CreditFullColorOverwrite({w,8193}));
    if(partial){Check(e.ClearRegion(1u,NativeIndependentSurfaceEpochs::Rect{0,0,1,1},{w+1,h},{}));Check(!e.CreditFullColorOverwrite({w,h}));e.BindColor(4);}
    Check(!e.Resolve(0));Check(e.DrawWithTests(0,false));Check(!e.Resolve(0));
    Check(e.CreditFullColorOverwrite({w,h}));Check(e.Resolve(0));Check(e.DrawWithTests(0,true));
    Check(e.ReadyForOpenPrefix());Check(!e.Resolve(4));Check(!e.DrawWithTests(0x11,true));
    Check(!e.CreditFullColorOverwrite({w+1,h}));Check(e.MatchesClearExtents({w,h},{},true,false));
    e.BindColor(4);Check(!e.Resolve(0));
    Check(e.CreditFullColorOverwrite({w+1,h}));Check(e.Resolve(0));++count;
  }
  std::cout<<count<<" full overwrite lifetime cases passed\n";
}
static void TestClearRegions(){
  using E=NativeIndependentSurfaceEpochs;
  const E::Extent color{8,8},depth{8,8},different{9,8};
  E e;
  Check(e.Observe(4,8));
  // Neither overlapping areas nor the bounding box of an L shape suffice.
  Check(e.ClearRegion(1u,E::Rect{0,0,8,4},color,depth));
  Check(e.ClearRegion(1u,E::Rect{0,0,4,8},color,depth));
  Check(!e.Resolve(0) && !e.ReadyForOpenPrefix());
  Check(e.ClearRegion(1u,E::Rect{4,4,8,8},color,depth));
  Check(e.Resolve(0) && e.ReadyForOpenPrefix());
  Check(e.ClearRegion(0x10u,E::Rect{0,0,4,8},color,depth));
  Check(!e.Resolve(4) && !e.ReadyForOpenPrefix());
  Check(e.ClearRegion(0x20u,std::nullopt,color,depth));
  Check(e.DrawWithTests(1u) && e.DrawWithTests(2u) && !e.DrawWithTests(0x12u));
  Check(e.ClearRegion(0x10u,E::Rect{4,0,8,8},color,depth));
  Check(e.Draw() && e.ReadyForOpenPrefix());
  Check(!e.MatchesClearExtents(different,depth,true,false));
  Check(e.MatchesClearExtents(color,different,true,false));
  Check(!e.MatchesClearExtents(color,different,true,true));
  Check(!e.ClearRegion(0x31u,std::nullopt,different,depth));
  e.BindColor(4); // even an explicit same-address rebind starts a new lifetime
  Check(!e.Resolve(0) && e.Resolve(4));
  Check(e.ClearRegion(1u,std::nullopt,different,depth));
  Check(e.Draw());
  e.BindDepth(8);
  Check(!e.Resolve(4) && e.Resolve(0));
  // If a combined operation has an invalid depth rectangle, it must not
  // credit color even though the rectangle is valid for that attachment.
  e.BindColor(4);
  Check(!e.ClearRegion(0x11u,E::Rect{0,0,8,8},color,{4,4}));
  Check(!e.Resolve(0) && !e.Resolve(4));
  // Independent per-texel bitmap oracle, not area sums or implementation reuse.
  uint32_t rng=0x8ae472d1u;
  const auto next=[&](){rng^=rng<<13u;rng^=rng>>17u;rng^=rng<<5u;return rng;};
  constexpr uint32_t aspects[3]={1u,0x10u,0x20u};
  uint64_t checks=0;
  for(unsigned trial=0;trial<10000u;++trial) {
    E actual;
    Check(actual.Observe(4,8));
    uint64_t coverage[3]{};
    uint32_t touched=0;
    for(unsigned i=0;i<40u;++i) {
      const auto op=next()%16u;
      if(op==0u) {actual.BindColor(4);coverage[0]=0;touched&=~1u;}
      else if(op==1u) {actual.BindDepth(8);coverage[1]=coverage[2]=0;touched&=~0x30u;}
      else {
        const auto flags=aspects[next()%3u]|aspects[next()%3u];
        const int32_t x=int32_t(next()%8u),y=int32_t(next()%8u);
        const int32_t x2=x+1+int32_t(next()%uint32_t(8-x)),y2=y+1+int32_t(next()%uint32_t(8-y));
        const bool full=(next()%16u)==0u;
        const auto rect=full?std::optional<E::Rect>{}:std::optional<E::Rect>{E::Rect{x,y,x2,y2}};
        Check(actual.ClearRegion(flags,rect,color,depth));
        touched|=flags;
        uint64_t bits=full?UINT64_MAX:0u;
        if(!full)for(int32_t r=y;r<y2;++r)for(int32_t c=x;c<x2;++c)bits|=1ull<<unsigned(r*8+c);
        for(unsigned a=0;a<3u;++a)if(flags&aspects[a])coverage[a]|=bits;
      }
      bool open_ready=true;
      for(unsigned a=0;a<3u;++a)if((touched&aspects[a]) && coverage[a]!=UINT64_MAX)open_ready=false;
      Check(actual.ReadyForOpenPrefix()==open_ready);
      Check(actual.Resolve(0)==(coverage[0]==UINT64_MAX));
      Check(actual.Resolve(4)==(coverage[1]==UINT64_MAX));
      for(uint32_t control=0;control<4u;++control)
        Check(actual.DrawWithTests(control|0x10u)==(coverage[0]==UINT64_MAX &&
            (!(control&2u) || coverage[1]==UINT64_MAX) && (!(control&1u) || coverage[2]==UINT64_MAX)));
      ++checks;
    }
  }
  std::cout<<checks<<" independent partial clear transitions and 2400000 aspect checks passed\n";
}
static void TestIndependentPartialResolve(){
  using E=NativeIndependentSurfaceEpochs;
  using U=NativeIndependentUpperSelections;
  constexpr E::Extent size{8,8};
  uint64_t cases=0;
  for(int32_t split=1;split<8;++split) {
    E e;U u;
    Check(e.Observe(4,8));Check(u.Observe({12,16,20}));
    const E::Rect left{0,0,split,8};
    Check(e.ClearRegion(0x11u,left,size,size));
    for(uint32_t slot=1;slot<=3;++slot)Check(u.Clear(slot,left,size));
    for(int32_t x=0;x<8;++x)for(int32_t y=0;y<8;++y)
      for(int32_t x2=x+1;x2<=8;++x2)for(int32_t y2=y+1;y2<=8;++y2) {
        const E::Rect rect{x,y,x2,y2};
        const bool covered=x2<=split;
        Check(e.ResolveRegion(0,size,rect)==covered);
        Check(e.ResolveRegion(4,size,rect)==covered);
        for(uint32_t slot=1;slot<=3;++slot)
          Check(u.ResolveRegion(slot,8u+slot*4u,size,rect)==covered);
        ++cases;
      }
    Check(!e.Resolve(0) && !e.Resolve(4) && !e.ReadyForOpenPrefix());
    Check(!e.DrawWithTests(1u,false)); // depth clear does not initialize stencil
    Check(!e.ResolveRegion(0,{9,8},left));
    Check(!e.ResolveRegion(4,size,{0,0,0,8}));
    Check(!u.ResolveRegion(1,16,size,left));
    Check(!u.ResolveRegion(2,16,{9,8},left));
    e.BindColor(4);e.BindDepth(8);
    Check(!e.ResolveRegion(0,size,left) && !e.ResolveRegion(4,size,left));
    Check(u.Bind(1,12));Check(!u.ResolveRegion(1,12,size,left));
  }
  std::cout<<cases<<" independent partial Resolve rectangle cases passed\n";
}
static void TestConstantDepthComparisons(){
  using E=NativeIndependentSurfaceEpochs;
  uint64_t checks=0;
  for(unsigned i=0;i<1000u;++i)for(unsigned present=0;present<4u;++present)
  for(unsigned initialized=0;initialized<8u;++initialized){
    E e;const uint32_t color=(present&1u)?4u:0u,depth=(present&2u)?8u:0u;
    Check(e.Observe(color,depth));
    if(color && (initialized&1u))Check(e.FullClear(1u));
    if(depth && (initialized&2u))Check(e.FullClear(0x10u));
    if(depth && (initialized&4u))Check(e.FullClear(0x20u));
    for(uint32_t compare=0;compare<8u;++compare)for(uint32_t enabled=0;enabled<4u;++enabled){
      const uint32_t control=enabled|(compare<<4u)|(i<<8u);
      const bool reads=bool(enabled&2u) && compare>0u && compare<7u;
      const bool expected=(color||depth) && (!color||(initialized&1u)) &&
          (!enabled||depth) && (!reads||(initialized&2u)) && (!(enabled&1u)||(initialized&4u));
      Check(e.DrawWithTests(control)==expected);
      Check(OriginalDepthReadsPrior(control)==reads);
      Check(e.Resolve(4)==bool(depth&&(initialized&2u))); // Draw must not credit depth
      ++checks;
    }
  }
  E partial;Check(partial.Observe(4,8));Check(partial.ClearRegion(1u,{}, {8,8},{8,8}));
  Check(partial.ClearRegion(0x10u,E::Rect{0,0,4,8},{8,8},{8,8}));
  Check(partial.DrawWithTests(2u) && partial.DrawWithTests(0x72u) && !partial.DrawWithTests(0x12u));
  Check(!partial.ReadyForOpenPrefix() && !partial.Resolve(4));
  Check(partial.ClearRegion(0x10u,E::Rect{4,0,8,8},{8,8},{8,8}));
  Check(partial.ReadyForOpenPrefix() && partial.Resolve(4));
  std::cout<<checks<<" constant-depth admission cases passed\n";
}
static void TestExplicitDrawDependencies(){
  // Independent truth table: an enabled test must have a bound DSV.
  // No Draw credits initialization, even if all its operations are
  // independent of old contents or no fragments can pass the tests.
  uint64_t checks=0;
  for(uint32_t present=0;present<4u;++present)
  for(uint32_t ready=0;ready<8u;++ready)
  for(uint32_t control=0;control<4u;++control)
  for(uint32_t reads=0;reads<8u;++reads) {
    NativeIndependentSurfaceEpochs e;
    const bool color=(present&1u)!=0,depth=(present&2u)!=0;
    Check(e.Observe(color?4u:0u,depth?8u:0u));
    if(color && (ready&1u))Check(e.FullClear(1u));
    if(depth && (ready&2u))Check(e.FullClear(0x10u));
    if(depth && (ready&4u))Check(e.FullClear(0x20u));
    const bool expected=(color||depth) && (!control||depth) &&
        (!color||!(reads&1u)||(ready&1u)) &&
        (!(control&2u)||!(reads&2u)||(ready&2u)) &&
        (!(control&1u)||!(reads&4u)||(ready&4u));
    Check(e.DrawWithDependencies(control,reads&1u,reads&2u,reads&4u)==expected);
    Check(e.Resolve(0)==bool(color&&(ready&1u)));
    Check(e.Resolve(4)==bool(depth&&(ready&2u)));
    ++checks;
  }
  NativeIndependentSurfaceEpochs partial;
  Check(partial.Observe(4u,8u));
  Check(partial.ClearRegion(0x20u,NativeIndependentSurfaceEpochs::Rect{0,0,4,8},{8,8},{8,8}));
  Check(partial.DrawWithDependencies(1u,false,false,false));
  Check(!partial.DrawWithDependencies(1u,false,false,true));
  Check(!partial.ReadyForOpenPrefix());
  Check(!partial.Resolve(0) && !partial.Resolve(4));
  std::cout<<checks<<" explicit native Draw dependency cases passed\n";
}
// Compare independent aspect reads against an explicit per-texel oracle.
// No Draw or read may enlarge coverage or initialize the whole image.
static void TestRegionalReads() {
  using E=NativeIndependentSurfaceEpochs;
  using U=NativeIndependentUpperSelections;
  constexpr E::Extent size{8,8};
  constexpr std::array<uint32_t,3> aspects{1u,0x10u,0x20u};
  uint32_t seed=0x1b76cde9u;
  const auto next=[&](){seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;return seed;};
  const auto rect=[&](){const auto x=int32_t(next()%8),y=int32_t(next()%8);
    return E::Rect{x,y,x+1+int32_t(next()%uint32_t(8-x)),y+1+int32_t(next()%uint32_t(8-y))};};
  const auto bitmap=[](E::Rect r) {
    uint64_t result=0;
    for(int32_t y=r[1];y<r[3];++y)for(int32_t x=r[0];x<r[2];++x)
      result|=1ull<<unsigned(y*8+x);
    return result;
  };
  uint64_t cases=0;
  for(unsigned trial=0;trial<4096;++trial) {
    E e;Check(e.Observe(4,8));U u;Check(u.Observe({12,0,0}));
    std::array<uint64_t,4> coverage{};
    for(unsigned i=0;i<16;++i) {
      const auto r=rect();const auto a=next()%4u;
      if(a==3u)Check(u.Clear(1,r,size));
      else Check(e.ClearRegion(aspects[a],r,size,size));
      coverage[a]|=bitmap(r);
    }
    for(unsigned i=0;i<16;++i) {
      auto r=rect();if(i==0)r={0,0,0,0};
      const auto bits=bitmap(r);
      for(uint32_t mask=0;mask<8;++mask) {
        const bool expected=(!(mask&1u)||(coverage[0]&bits)==bits) &&
          (!(mask&2u)||(coverage[1]&bits)==bits) &&
          (!(mask&4u)||(coverage[2]&bits)==bits);
        Check(e.DrawWithDependencies(3u,mask&1u,mask&2u,mask&4u,r,size,size)==expected);
        ++cases;
      }
      Check(u.Draw(0xf0u,{{size,{},{}}},2u,r)==((coverage[3]&bits)==bits));++cases;
      Check(e.Resolve(0)==(coverage[0]==UINT64_MAX));
      Check(e.Resolve(4)==(coverage[1]==UINT64_MAX));
      Check(u.Resolve(1,12,size)==(coverage[3]==UINT64_MAX));
    }
    e.BindColor(4);e.BindDepth(8);Check(u.Bind(1,12));
    Check(!e.DrawWithDependencies(3,true,true,true,E::Rect{0,0,1,1},size,size));
    Check(!u.Draw(0xf0u,{{size,{},{}}},2u,E::Rect{0,0,1,1}));
  }
  std::cout<<cases<<" regional color/depth/stencil/MRT read comparisons passed\n";
}
int main(){
  TestRegionalReads();
  TestNativeSampledAttachmentAlias();
  TestIndependentPartialResolve();
  TestExplicitDrawDependencies();
  TestClearRegions();
  TestIndependentUpperSelections();
  TestUpperMrtContent();
  TestDestinationIndependentColor();
  TestFullColorOverwriteLifetime();
  TestConstantDepthComparisons();
  NativeIndependentSurfaceEpochs epochs;
  Check(!epochs.Draw() && !epochs.Resolve(0));
  Check(epochs.Observe(4,8));
  Check(epochs.FullClear(0x11u) && !epochs.Draw());
  Check(epochs.Resolve(4) && epochs.DrawWithTests(2u) && !epochs.DrawWithTests(1u) && !epochs.DrawWithTests(3u));
  Check(epochs.FullClear(0x20u) && epochs.Draw());
  Check(epochs.Resolve(0) && epochs.Resolve(4));
  epochs.BindColor(12);Check(!epochs.Draw() && !epochs.Resolve(0));
  Check(epochs.Observe(12,8) && epochs.FullClear(1) && epochs.Draw());
  epochs.BindColor(4);Check(!epochs.Resolve(0)); // old content not inherited
  Check(epochs.FullClear(1) && epochs.Draw());
  epochs.BindDepth(0);Check(epochs.Observe(4,0) && epochs.Draw());
  Check(!epochs.FullClear(0x10u) && !epochs.Resolve(4));
  Check(epochs.DrawWithTests(0u) && !epochs.DrawWithTests(1u) && !epochs.DrawWithTests(2u));
  // Independent oracle tracks known binding and aspect bitsets. Exercise
  // invalid flags, inherited state, rebinds to the same owner and nulls.
  uint32_t rng=0x5d87ab16u;
  auto next=[&](){rng=rng*1664525u+1013904223u;return rng>>8;};
  NativeIndependentSurfaceEpochs actual;
  std::optional<uint32_t> color,depth;
  uint32_t ready=0;
  for(unsigned i=0;i<250000u;++i){
    switch(next()%5u){
      case 0:{const auto id=(next()%4u)*4u;color=id;ready&=~1u;actual.BindColor(id);break;}
      case 1:{const auto id=(next()%4u)*4u;depth=id;ready&=~0x30u;actual.BindDepth(id);break;}
      case 2:{
        const auto c=(next()%4u)*4u,d=(next()%4u)*4u;
        const bool expected=(!color || *color==c) && (!depth || *depth==d) && (!c || c!=d);
        Check(actual.Observe(c,d)==expected);
        if(expected){if(!color){color=c;ready&=~1u;}if(!depth){depth=d;ready&=~0x30u;}}
        break;
      }
      case 3:{
        const uint32_t flags=next()%64u;
        const bool expected=flags && !(flags&~0x31u) && (!(flags&1u) || color.value_or(0)) &&
            (!(flags&0x30u) || depth.value_or(0));
        Check(actual.FullClear(flags)==expected);if(expected)ready|=flags;
        break;
      }
      default:actual=NativeIndependentSurfaceEpochs{};color.reset();depth.reset();ready=0;break;
    }
    const uint32_t needed=(color.value_or(0)?1u:0u)|(depth.value_or(0)?0x30u:0u);
    Check(actual.Draw()==bool(color && depth && needed && (ready&needed)==needed));
    Check(actual.Resolve(0)==bool(color.value_or(0) && (ready&1u)));
    Check(actual.Resolve(4)==bool(depth.value_or(0) && (ready&0x10u)));
    for(uint32_t control=0;control<4u;++control){
      const auto mask=(color.value_or(0)?1u:0u)|((control&2u)?0x10u:0u)|((control&1u)?0x20u:0u);
      const bool expected=color && depth && (color.value_or(0)||depth.value_or(0)) &&
          (!control || depth.value_or(0)) && (ready&mask)==mask;
      Check(actual.DrawWithTests(control|0x10u)==expected);
    }
    Check(!actual.Resolve(1) && !actual.Resolve(3));
  }
  std::cout<<"250000 native independent image epoch transitions and 1000000 aspect checks passed\n";
}
