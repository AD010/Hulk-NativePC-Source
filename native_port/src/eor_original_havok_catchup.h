#pragma once
// Source-authenticated outer EoR physics scheduler. The retail engine
// already uses a 60 Hz step and waits for ALL of its Havok worker jobs.
// Preserve bounded catch-up debt at the original game-owned accumulator;
// never replace the shared game delta or alter an in-flight worker step.
#include "eor_original_havok_step.h"
#include "eor_havok_carry.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <optional>

namespace hulk::eor::havok {
inline constexpr float kOriginalStep=std::bit_cast<float>(0x3c888889u);
struct CatchupPlan {float accumulator=0;uint32_t debt=0,extra=0;};
// Keep the original fixed step untouched. A destruction spike must not
// schedule seven Havok updates inside its next delayed frame. A maximum
// of five total steps, including actual original fractional carries,
// spreads recovery over subsequent frames without dropping time or jobs.
inline constexpr uint32_t kCatchupMaxTotalSteps=5u;
inline std::optional<CatchupPlan> PlanOriginalCatchup(
    float elapsed,float step,float remainder,uint32_t debt) noexcept {
  // Zero or large discontinuities (pause/load/debugger break) never add
  // catch-up work. A corrupted clock is left entirely to the guest.
  if(!std::isfinite(elapsed) || elapsed<=0 || elapsed>0.25f ||
     step!=kOriginalStep || !std::isfinite(remainder) ||
     remainder<0 || remainder>=step || debt>120u)return {};
  const auto whole=static_cast<uint32_t>(std::floor(elapsed/step));
  const auto admitted=std::min(whole,3u);
  const auto pending=debt+whole-admitted;
  // AdmitOriginalCatchup counts the actual PPC fractional carries and
  // rechecks their single-precision rounding after adding debt. Do not
  // reserve a second hypothetical carry when none will execute.
  const auto wanted=std::min(pending,kCatchupMaxTotalSteps-admitted);
  // PPC single-precision rounding near two fractional steps can create
  // one additional carry. Validate the actual original loop and debit
  // only the number of extra steps proven to execute.
  const auto carry=AdmitOriginalCatchup(remainder,elapsed,step,whole,admitted,wanted,kCatchupMaxTotalSteps);
  if(!carry||pending-carry->extra>120u)return {};
  return CatchupPlan{carry->accumulator,pending-carry->extra,carry->extra};
}
// The retail scheduler calls its floor helper after its pre-physics callbacks
// and after reading the live elapsed/step. The same helper is used elsewhere
// in the game, so only this exact return address and quotient are admissible.
inline constexpr uint32_t kOriginalSchedulerFloorReturn=0x8261187cu;
inline bool MatchesOriginalSchedulerFloorInput(uint32_t lr,double quotient,
    float elapsed,float step) noexcept {
  return lr==kOriginalSchedulerFloorReturn &&
      std::isfinite(quotient) && std::isfinite(elapsed) &&
      elapsed>0 && elapsed<=0.25f && step==kOriginalStep &&
      quotient==static_cast<double>(elapsed/step);
}
// When the source scheduler would admit every whole step and no recovery
// is outstanding, the host has nothing to write. Avoid repeated live
// world/worker/code reads at normal 30-240 Hz; the original floor and
// fractional carry still run unchanged. Non-finite/negative/discontinuous
// quotients take the normal validated path so stale debt can be cleared.
inline bool CanSkipOriginalCatchup(double quotient,uint32_t pending) noexcept {
  return !pending && std::isfinite(quotient) && quotient>0.0 && quotient<4.0;
}
struct OuterClock {
  uint32_t owner=0,world=0,simulation=0,scheduler=0;
  float elapsed=0,step=0,accumulator=0,simulation_time=0;
};
// An equal accumulator word alone does not prove the same live world.
// Compare every pinned owner and clock word before a catch-up write.
inline bool SameOriginalOuterClock(const OuterClock& a,const OuterClock& b) noexcept {
  return a.owner==b.owner && a.world==b.world &&
      a.simulation==b.simulation && a.scheduler==b.scheduler &&
      std::bit_cast<uint32_t>(a.elapsed)==std::bit_cast<uint32_t>(b.elapsed) &&
      std::bit_cast<uint32_t>(a.step)==std::bit_cast<uint32_t>(b.step) &&
      std::bit_cast<uint32_t>(a.accumulator)==std::bit_cast<uint32_t>(b.accumulator) &&
      std::bit_cast<uint32_t>(a.simulation_time)==std::bit_cast<uint32_t>(b.simulation_time);
}
// Host-owned scheduler debt, independent of PPCContext and SDK globals.
// A load/reset can reuse addresses. A forward discontinuity larger than
// the maximum possible committed physics work is not a continuation of
// this accumulator. Never inject its old backlog into the new scene.
struct OriginalCatchupDebt {
  uintptr_t runtime=0;
  uint32_t owner=0,world=0,simulation=0,scheduler=0,ticks=0;
  float time=0;
  uint32_t TicksFor(uintptr_t identity,const OuterClock& clock) const noexcept {
    if(!identity || runtime!=identity || owner!=clock.owner || world!=clock.world ||
       simulation!=clock.simulation || scheduler!=clock.scheduler ||
       !std::isfinite(time) || !std::isfinite(clock.simulation_time) ||
       clock.simulation_time<time)return 0;
    // The next source floor callback follows at most five committed
    // 60 Hz steps. Reserve one step of tolerance for float clock rounding.
    if(double(clock.simulation_time)-double(time)>
       double(kOriginalStep)*(kCatchupMaxTotalSteps+1u))return 0;
    return ticks;
  }
  void Commit(uintptr_t identity,const OuterClock& clock,uint32_t next) noexcept {
    *this={identity,clock.owner,clock.world,clock.simulation,clock.scheduler,
           next,clock.simulation_time};
  }
};

template<class Read>
std::optional<OuterClock> CaptureOuterClock(uint32_t owner,Read&& read) noexcept try {
  auto pin=[&](uint32_t address,size_t size,uint64_t expected){
    std::array<uint8_t,284> v{};
    if(size>v.size() || !read(address,v.data(),size))return false;
    uint64_t h=0xcbf29ce484222325ull;
    for(size_t i=0;i<size;++i)h=(h^v[i])*0x100000001b3ull;
    return h==expected;
  };
  if(!owner || !pin(0x82611740u,40,0x3c2a2346f021cdc9ull) ||
     !pin(0x82611848u,284,0x0be7ba327ab8184bfull) ||
     !pin(0x82738B58u,60,0xb241b2feddc2c150ull) ||
     !pin(0x8267BBC8u,128,0x1c06e98d41f8865cull) ||
     !pin(0x8296B180u,128,0x5d1cfcf739311e39ull) ||
     !pin(0x8296B200u,88,0xfb59ee03a13e5ec6ull) ||
     !pin(0x826115D8u,164,0x089e1bf6bee9d309ull))return {};
  const auto word=[&](uint32_t base,uint32_t off)->std::optional<uint32_t>{
    if(!base || uint64_t(base)+off>UINT32_MAX-3u)return {};
    std::array<uint8_t,4> v{};
    if(!read(base+off,v.data(),v.size()))return {};
    return uint32_t(v[0])<<24|uint32_t(v[1])<<16|uint32_t(v[2])<<8|v[3];
  };
  const auto wrapper=word(owner,0),world=word(owner,4);
  const auto step=word(owner,20),accum=word(owner,24),elapsed=word(0x82E2C804u,0);
  uint8_t enabled=0;
  if(!wrapper || !world || !*world || !step || !accum || !elapsed ||
     !read(0x82E2D040u,&enabled,1) || enabled!=1)return {};
  const auto wrapper_world=word(*wrapper,0),scheduler=word(*wrapper,4);
  if(!wrapper_world || *wrapper_world!=*world || !scheduler || !*scheduler)return {};
  const auto scheduler_world=word(*scheduler,0),workers=word(*scheduler,328);
  uint8_t running=1;
  if(!scheduler_world || *scheduler_world!=*world ||
     !workers || !*workers || *workers>6 || *scheduler>UINT32_MAX-32u ||
     !read(*scheduler+32u,&running,1) || running)return {};
  const auto dt=std::bit_cast<float>(*step);
  const auto sim=CaptureStep(0x82509C18u,0,*world,0,dt,read);
  if(!sim || sim->kind!=Simulation::Multithreaded || dt!=kOriginalStep)return {};
  return OuterClock{owner,*world,sim->simulation,*scheduler,
       std::bit_cast<float>(*elapsed),dt,std::bit_cast<float>(*accum),sim->current_time};
} catch (...) {
  // A failed source transport cannot authorize catch-up writes. Return
  // a rejected clock to ApplyOriginalCatchup instead of std::terminate.
  return {};
}
// Native scheduler-side transaction: source addresses remain 32-bit
// identities, never reinterpret them as host Havok C++ objects. The
// transport supplies BE byte reads and an atomic guest-word comparison;
// no PPCContext, XDK API, Win32 or SDK object layout is needed here.
template<class Read,class CompareWord>
void ApplyOriginalCatchup(OriginalCatchupDebt& debt,uintptr_t runtime,
    bool enabled,uint32_t lr,uint32_t owner,double quotient,
    Read&& read,CompareWord&& compare_word) noexcept {
  if(lr!=kOriginalSchedulerFloorReturn)return;
  if(!runtime || !enabled || CanSkipOriginalCatchup(quotient,debt.ticks)) {
    debt={};return;
  }
  try {
    const auto clock=CaptureOuterClock(owner,read);
    if(!clock || !MatchesOriginalSchedulerFloorInput(lr,quotient,
                                                     clock->elapsed,clock->step)) {
      debt={};return;
    }
    const auto carried=debt.TicksFor(runtime,*clock);
    const auto plan=PlanOriginalCatchup(clock->elapsed,clock->step,
        clock->accumulator,carried);
    if(!plan) {debt={};return;}
    if(plan->extra) {
      // Recovery only: re-authenticate the world and stopped worker
      // scheduler immediately before touching the accumulator. The normal
      // high-refresh fast path does not incur a second source capture.
      const auto live=CaptureOuterClock(owner,read);
      if(!live || !SameOriginalOuterClock(*clock,*live)) {
        debt={};return;
      }
      // USA 82611848 scheduler owner+24 is a single BE float word.
      // Never write any pointer, vtable, job or simulation field.
      const uint64_t address=uint64_t(clock->owner)+24u;
      if(address>UINT32_MAX-3u || (address&3u) ||
         !compare_word(static_cast<uint32_t>(address),
             std::bit_cast<uint32_t>(clock->accumulator),
             std::bit_cast<uint32_t>(plan->accumulator))) {
        // No atomic write was committed. Do not consume existing verified
        // debt or count this frame's hypothetical new work. Keep the old
        // clock identity/time so a reset or discontinuity still expires it.
        if(!carried)debt={};
        return;
      }
    }
    debt.Commit(runtime,*clock,plan->debt);
  } catch (...) {debt={};}
}
} // namespace hulk::eor::havok
