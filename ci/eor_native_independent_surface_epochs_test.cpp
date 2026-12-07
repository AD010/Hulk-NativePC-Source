#include "../native_port/src/eor_native_independent_surface_epochs.h"
#include <cstdlib>
#include <iostream>
#include <optional>
using namespace hulk::eor::gpu;
static void Check(bool v){if(!v)std::abort();}
int main(){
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
      Check(actual.DrawWithTests(control)==expected);
    }
    Check(!actual.Resolve(1) && !actual.Resolve(3));
  }
  std::cout<<"250000 native independent image epoch transitions and 1000000 aspect checks passed\n";
}
