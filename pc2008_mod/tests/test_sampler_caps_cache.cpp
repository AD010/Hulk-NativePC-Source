#include "../src/SamplerCapsCache.h"
#include "../src/StateBlockRecording.h"
#include <cassert>
struct Caps {unsigned texture=0,cube=0,volume=0,maxAF=0;};
static void TestStateBlockRecording() {
  hulkpc::StateBlockRecording a,b;
  assert(!a.AllowsOverrides(false));
  assert(a.AllowsOverrides(true));
  a.Begin(false); assert(a.AllowsOverrides(true));
  a.Begin(true); assert(!a.AllowsOverrides(true));
  assert(b.AllowsOverrides(true));
  a.Begin(false); assert(!a.AllowsOverrides(true));
  a.End(false); assert(!a.AllowsOverrides(true));
  a.End(true); assert(a.AllowsOverrides(true));
  a.Begin(true); a={}; assert(a.AllowsOverrides(true));
}
int main() {
  TestStateBlockRecording();
  using hulkpc::ObservedSamplerRequest;
  static_assert(ObservedSamplerRequest(true,true,2,2));
  static_assert(!ObservedSamplerRequest(true,false,2,2));
  static_assert(!ObservedSamplerRequest(true,true,1,2));
  static_assert(!ObservedSamplerRequest(false,true,2,2));
  for(unsigned enabled=0;enabled<2;++enabled)
    for(unsigned success=0;success<2;++success)
      for(unsigned observed=0;observed<4;++observed)
        for(unsigned requested=0;requested<4;++requested)
          assert(ObservedSamplerRequest(enabled,success,observed,requested)==
                 (enabled&&success&&observed==requested));
  constexpr auto no=hulkpc::PlanSamplerBlockBoundary(false,false,false,0);
  static_assert(!no.restoreMin && !no.restoreMip && !no.restoreMaximum);
  constexpr auto maxOnly=hulkpc::PlanSamplerBlockBoundary(false,false,true,2);
  static_assert(!maxOnly.restoreMin && !maxOnly.restoreMip && maxOnly.restoreMaximum && maxOnly.maximum==2);
  constexpr auto both=hulkpc::PlanSamplerBlockBoundary(true,true,true,4);
  static_assert(both.restoreMin && both.restoreMip && both.restoreMaximum && both.maximum==4);
  constexpr auto mipOnly=hulkpc::PlanSamplerBlockBoundary(false,true,false,0);
  static_assert(!mipOnly.restoreMin && mipOnly.restoreMip && !mipOnly.restoreMaximum);
  hulkpc::SamplerCapsCache<Caps> a,b;
  Caps out{};
  assert(!a.CopyTo(out));
  a.Update(true,true,{1,2,4,16});
  b.Update(true,true,{4,0,2,8});
  assert(a.CopyTo(out) && out.texture==1 && out.cube==2 && out.volume==4 && out.maxAF==16);
  assert(b.CopyTo(out) && out.texture==4 && out.cube==0 && out.volume==2 && out.maxAF==8);
  a.Update(true,true,{2,4,8,4});
  assert(a.CopyTo(out) && out.maxAF==4 && out.texture==2);
  a.Update(true,false,{1,2,4,16});
  assert(!a.CopyTo(out));
  a.Update(false,true,{1,2,4,16});
  assert(!a.CopyTo(out));
  assert(b.CopyTo(out) && out.maxAF==8);
}
