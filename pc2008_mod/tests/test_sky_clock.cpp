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
  s.seconds=46800;s.authoredTimeLatch=true;assert(Decide(s,true,24).action==Action::Original);
  s.authoredTimeLatch=false;s.mapFx=true;assert(Decide(s,true,24).action==Action::Original);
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
  // Reproduce the original authored setter/refresh sequence, retaining +CB.
  s={43200,0,0,0,0,.25f,true,true,false,true,true};
  assert(Decide(s,true,24,true).action==Action::Original);
  s.dirty=false;assert(Decide(s,true,24,true).action==Action::Original);
  s.needsUpdate=false;
  assert(Decide(s,true,24).action==Action::Original);
  a=Decide(s,true,24,true);assert(a.action==Action::Advance&&a.seconds==43215);
  assert(s.authoredTimeLatch&&s.seconds==43200);
  // Native FX and authored blend still own the refresh/clock.
  s.mapFx=true;assert(Decide(s,true,24,true).action==Action::Original);
  s.mapFx=false;s.remaining=2;s.duration=3;s.target=60000;s.start=43200;
  assert(Decide(s,true,24,true).action==Action::RearmBlend);
  assert(Decide(s,false,24,true).action==Action::Original);
  s.remaining=0;s.seconds=86395;
  assert(Decide(s,true,24,true).seconds==10);
  assert(Decide(s,true,0,true).action==Action::Original);
  s.ready=false;assert(Decide(s,true,24,true).action==Action::Original);
}
