#include "../native_port/src/eor_original_havok_catchup.h"
#include <cstdlib>
#include <iostream>
#include <limits>
using namespace hulk::eor::havok;
static void check(bool v){if(!v)std::abort();}
int main(){
  // Original 82611874 fdivs followed by BL to 82738B58:
  // the host may recover debt only after all pre-step callbacks, at
  // the matching source LR and the actual single-precision quotient.
  const float slow=kOriginalStep*7.25f;
  const double quotient=static_cast<double>(slow/kOriginalStep);
  check(MatchesOriginalSchedulerFloorInput(kOriginalSchedulerFloorReturn,
        quotient,slow,kOriginalStep));
  check(!MatchesOriginalSchedulerFloorInput(0x82611878u,quotient,slow,kOriginalStep));
  check(!MatchesOriginalSchedulerFloorInput(kOriginalSchedulerFloorReturn,
        quotient+1,slow,kOriginalStep));
  check(!MatchesOriginalSchedulerFloorInput(kOriginalSchedulerFloorReturn,
        quotient,slow,1.0f/30));
  for(unsigned fps=30;fps<=240;++fps) {
    check(CanSkipOriginalCatchup(double((1.0f/float(fps))/kOriginalStep),0));
    check(!CanSkipOriginalCatchup(double((1.0f/float(fps))/kOriginalStep),1));
    const float dt=1.0f/float(fps);
    auto p=PlanOriginalCatchup(dt,kOriginalStep,0,0);
    check(p && !p->extra && !p->debt && p->accumulator==0);
  }
  check(!CanSkipOriginalCatchup(4.0,0));
  check(!CanSkipOriginalCatchup(7.25,0));
  check(!CanSkipOriginalCatchup(0.0,0));
  check(!CanSkipOriginalCatchup(-1.0,0));
  check(!CanSkipOriginalCatchup(std::numeric_limits<double>::quiet_NaN(),0));
  auto p=PlanOriginalCatchup(kOriginalStep*7,kOriginalStep,0,0);
  check(p && p->extra==2 && p->debt==2);
  p=PlanOriginalCatchup(kOriginalStep*12,kOriginalStep,0,0);
  check(p && p->extra==2 && p->debt==7);
  p=PlanOriginalCatchup(kOriginalStep,kOriginalStep,0,p->debt);
  check(p && p->extra==4 && p->debt==3);
  p=PlanOriginalCatchup(kOriginalStep,kOriginalStep,0,p->debt);
  check(p && p->extra==3 && !p->debt);
  for(uint32_t debt=0;debt<=100;++debt)
    for(unsigned ticks=1;ticks<=14;++ticks) {
      const float elapsed=kOriginalStep*(float(ticks)+0.25f);
      const float residual=kOriginalStep*0.4f;
      p=PlanOriginalCatchup(elapsed,kOriginalStep,residual,debt);
      check(bool(p));
      const auto base=std::min(ticks,3u);
      const auto actual=OriginalFractionalCarries(p->accumulator,elapsed,kOriginalStep,ticks);
      check(actual && base+*actual<=kCatchupMaxTotalSteps);
      check(p->debt+p->extra+base==debt+ticks);
      check(p->accumulator>=residual);
    }
  // Repeated destruction stalls followed by high-refresh frames must
  // preserve all whole-step debt within the supported recovery window.
  for(unsigned fps:{60u,90u,120u,144u,165u,240u}) {
    uint32_t debt=0,total_requested=0,total_admitted=0;
    for(unsigned frame=0;frame<600;++frame) {
      const float elapsed=frame%30==0?kOriginalStep*12.25f:1.0f/float(fps);
      const auto whole=static_cast<uint32_t>(std::floor(elapsed/kOriginalStep));
      const auto base=std::min(whole,3u);
      const auto recovery=PlanOriginalCatchup(elapsed,kOriginalStep,0,debt);
      check(bool(recovery));
      total_requested+=whole;
      total_admitted+=base+recovery->extra;
      debt=recovery->debt;
      check(total_admitted+debt==total_requested);
      const auto actual=OriginalFractionalCarries(recovery->accumulator,elapsed,kOriginalStep,whole);
      check(actual && base+*actual<=kCatchupMaxTotalSteps);
    }
    check(debt==0);
  }
  // Exercise the actual accumulator carry across successive frames,
  // rather than resetting its residual to zero on every presentation.
  for(unsigned fps:{60u,90u,120u,144u,165u,240u}) {
    uint32_t debt=0,requested=0,dispatched=0;
    float residual=0;
    for(unsigned frame=0;frame<1200;++frame) {
      const float elapsed=frame%60==0?kOriginalStep*12.25f:1.f/float(fps);
      const auto whole=uint32_t(std::floor(elapsed/kOriginalStep));
      const auto base=std::min(whole,3u);
      const auto plan=PlanOriginalCatchup(elapsed,kOriginalStep,residual,debt);
      check(bool(plan));
      const auto baseline=OriginalFractionalCarries(residual,elapsed,kOriginalStep,whole);
      check(bool(baseline));
      residual=plan->accumulator+std::max(0.f,std::fma(-kOriginalStep,float(whole),elapsed));
      uint32_t carry=0;
      while(residual>=kOriginalStep){
        residual=std::max(0.f,residual-kOriginalStep);++carry;
        check(carry<=kCatchupMaxTotalSteps);
      }
      check(carry==*baseline+plan->extra);
      check(base+carry<=kCatchupMaxTotalSteps);
      requested+=whole+*baseline;
      dispatched+=base+carry;
      debt=plan->debt;
      check(dispatched+debt==requested);
      check(residual>=0.f&&residual<kOriginalStep);
    }
    check(debt==0);
  }
  // The exact carry simulator, not an unconditional spare step, is the
  // authority for the five-step bound. Check against the old policy.
  for(unsigned ticks=0;ticks<15;++ticks)for(unsigned f=0;f<64;++f)
    for(unsigned r=0;r<64;++r)for(uint32_t debt=0;debt<=100;++debt) {
      const float elapsed=kOriginalStep*(float(ticks)+float(f)/64.f);
      const float remainder=kOriginalStep*float(r)/64.f;
      if(elapsed<=0 || elapsed>0.25f)continue;
      const auto whole=uint32_t(std::floor(elapsed/kOriginalStep));
      const auto base=std::min(whole,3u),pending=debt+whole-base;
      const auto plan=PlanOriginalCatchup(elapsed,kOriginalStep,remainder,debt);
      const auto baseline=OriginalFractionalCarries(remainder,elapsed,kOriginalStep,whole);
      check(plan && baseline);
      const auto actual=OriginalFractionalCarries(plan->accumulator,elapsed,kOriginalStep,whole);
      const auto old=AdmitOriginalCatchup(remainder,elapsed,kOriginalStep,whole,base,
          std::min(pending,kCatchupMaxTotalSteps-base-1u),kCatchupMaxTotalSteps);
      check(actual && old && *actual==*baseline+plan->extra &&
          base+*actual<=kCatchupMaxTotalSteps && plan->debt+plan->extra==pending &&
          plan->extra>=old->extra);
    }
  const auto throwing_read=[](uint32_t,uint8_t*,size_t)->bool {throw 1;};
  check(!CaptureStep(0x82509C18u,0,1,0,kOriginalStep,throwing_read));
  check(!CaptureOuterClock(1,throwing_read));
  OriginalCatchupDebt debt;
  OuterClock clock{1,2,3,4,kOriginalStep,kOriginalStep,0,0};
  check(SameOriginalOuterClock(clock,clock));
  // Identical accumulator in a recycled owner is insufficient. Reject
  // any change to the world, simulation, worker scheduler or clock bits.
  for(unsigned field=0;field<8;++field) {
    auto changed=clock;
    switch(field) {
      case 0:++changed.owner;break;
      case 1:++changed.world;break;
      case 2:++changed.simulation;break;
      case 3:++changed.scheduler;break;
      case 4:changed.elapsed*=2.f;break;
      case 5:changed.step*=2.f;break;
      case 6:changed.accumulator=-0.f;break;
      case 7:changed.simulation_time=kOriginalStep;break;
    }
    check(!SameOriginalOuterClock(clock,changed));
  }
  check(debt.TicksFor(10,clock)==0);
  debt.Commit(10,clock,9);
  for(unsigned n=0;n<=5;++n){
    auto next=clock;next.simulation_time+=float(n)*kOriginalStep;
    check(debt.TicksFor(10,next)==9);
  }
  auto next=clock;next.simulation_time=1;
  check(debt.TicksFor(10,next)==0);
  next=clock;next.simulation_time=-1;
  check(debt.TicksFor(10,next)==0);
  next=clock;next.simulation_time=std::numeric_limits<float>::quiet_NaN();
  check(debt.TicksFor(10,next)==0);
  next=clock;++next.world;check(debt.TicksFor(10,next)==0);
  next=clock;++next.simulation;check(debt.TicksFor(10,next)==0);
  next=clock;++next.scheduler;check(debt.TicksFor(10,next)==0);
  next=clock;++next.owner;check(debt.TicksFor(10,next)==0);
  check(debt.TicksFor(11,clock)==0);
  for(unsigned i=0;i<24000;++i){
    clock.simulation_time+=i%4==0?kOriginalStep:0.f;
    check(debt.TicksFor(10,clock)==9);debt.Commit(10,clock,9);
  }
  debt={};check(debt.TicksFor(10,clock)==0);
  check(!PlanOriginalCatchup(0,kOriginalStep,0,1));
  check(!PlanOriginalCatchup(1,kOriginalStep,0,0));
  check(!PlanOriginalCatchup(0.1f,1.0f/30,0,0));
  check(!PlanOriginalCatchup(0.1f,kOriginalStep,kOriginalStep,0));
  check(!PlanOriginalCatchup(0.1f,kOriginalStep,-1,0));
  check(!PlanOriginalCatchup(std::numeric_limits<float>::quiet_NaN(),kOriginalStep,0,0));
  std::cout<<"Original 60Hz scheduler catch-up arithmetic PASS\n";
}
