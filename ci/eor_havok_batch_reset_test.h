#pragma once
#include "../native_port/src/eor_frame_scheduler.h"
#include <cassert>
#include <stdexcept>

inline void TestOriginalHavokBatchReset() {
  using namespace hulk::eor::timing;
  constexpr double dt=1.0/60.0;
  for(unsigned reset_at=1u;reset_at<=8u;++reset_at) {
    unsigned callbacks=0;
    NativeHavokTickRunner* owner=nullptr;
    NativeHavokTickRunner world({true,true,true,true},[&](double step) {
      assert(step==dt);
      if(++callbacks==reset_at)owner->ResetAfterOriginalWorldReset();
      return true;
    });
    owner=&world;
    bool rejected=false;
    try {(void)world.AdvanceAndRun(dt*8.0);}
    catch(const std::runtime_error&) {rejected=true;}
    assert(rejected && world.Faulted() && callbacks==reset_at);
    assert(world.CompletedTicks()==reset_at-1u);
    rejected=false;
    try {(void)world.CatchUpAndRun();}
    catch(const std::logic_error&) {rejected=true;}
    assert(rejected && callbacks==reset_at);
    world.ResetAfterOriginalWorldReset();
    assert(!world.Faulted() && world.CompletedTicks()==0u && world.QueuedSeconds()==0.0);
    assert(world.AdvanceAndRun(dt).simulation_steps==1u);
    assert(callbacks==reset_at+1u);
  }
}
