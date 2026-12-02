#include "../src/PresentTelemetry.h"
#include <cassert>
#include <cmath>
int main() {
  hulkpc::PresentTelemetry clock;
  auto s=clock.Record(1,true,1000,6000);
  assert(s.report && s.fps==0.0);
  for(int i=1;i<300;++i)assert(!clock.Record(1,true,1000+100*i,6000).report);
  s=clock.Record(1,true,31000,6000);
  assert(s.report && std::abs(s.fps-60.0)<1e-9);
  for(int i=0;i<500;++i)assert(!clock.Record(1,false,32000+i,6000).report);
  s=clock.Record(1,true,50000,6000);
  assert(s.report && s.fps==0.0);
  assert(!clock.Record(1,true,50100,6000).report);
  s=clock.Record(2,true,50200,6000); // same pointer, new device/reset epoch
  assert(s.report && s.fps==0.0);
  assert(!clock.Record(0,true,50300,6000).report);
  assert(!clock.Record(2,true,50300,0).report);
  assert(clock.Record(2,true,50300,6000).report);
  assert(clock.Record(2,true,50200,6000).report); // backwards counter
}
