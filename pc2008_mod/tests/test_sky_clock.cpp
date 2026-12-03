#include "../src/SkyClockPolicy.h"
#include <cassert>
#include <limits>
using namespace hulkpc::sky;
int main() {
  State s{46800,0,0,0,0,0.25f,true,false,false,false,false};
  assert(Decide(s,true,0).action==Action::Original);
  auto a=Decide(s,true,24);assert(a.action==Action::Advance&&a.seconds==46815);
  s.seconds=86395;a=Decide(s,true,24);assert(a.action==Action::Advance&&a.seconds==10);
  s.seconds=86400;assert(Decide(s,true,24).seconds==15);
  s.seconds=46800;s.scriptHold=true;assert(Decide(s,true,24).action==Action::Original);
  s.scriptHold=false;s.mapFx=true;assert(Decide(s,true,24).action==Action::Original);
  s.mapFx=false;s.needsUpdate=true;assert(Decide(s,true,24).action==Action::Original);
  s.needsUpdate=false;s.remaining=5;s.duration=10;s.target=0;s.start=46800;
  assert(Decide(s,true,24).action==Action::RearmBlend);
  assert(Decide(s,false,24).action==Action::Original);
  s.dirty=true;assert(Decide(s,true,24).action==Action::Original);
  s.dirty=false;s.ready=false;assert(Decide(s,true,24).action==Action::Original);
  s.ready=true;s.delta=0;assert(Decide(s,true,24).action==Action::Original);
  s.delta=2;assert(Decide(s,true,24).action==Action::Original);
  s.delta=.25f;s.duration=4;assert(Decide(s,true,24).action==Action::Original);
  s.duration=10;s.target=86401;assert(Decide(s,true,24).action==Action::Original);
  s.target=0;s.remaining=std::numeric_limits<float>::quiet_NaN();
  assert(Decide(s,true,24).action==Action::Original);
  s.remaining=0;assert(Decide(s,true,4).action==Action::Original);
  assert(Decide(s,true,181).action==Action::Original);
  assert(Decide(s,true,std::numeric_limits<float>::infinity()).action==Action::Original);
}
