#include "../native_port/src/eor_room_routes.h"
#include <cassert>
#include <limits>
using namespace hulk::eor::audio;
struct Room {int id=0;};
struct Sends {
  struct Send {uint32_t owner=0;float gain=0;std::optional<Room> room;};
  std::array<Send,16> values{};size_t count=0;
};
int main(){
  auto valid=[](Room r){return r.id>0;};
  Sends s;
  auto plan=[&]{return PlanNativeRoomRoutes<Room>(s,valid);};
  assert(plan()->count==0);
  s.count=3;s.values[0]={30,.8f,Room{3}};s.values[1]={10,.7f,Room{1}};s.values[2]={20,0,{}};
  auto a=plan();assert(a&&a->Valid(valid)&&a->count==2&&a->routes[0].owner==10&&a->routes[0].gain==.7f&&a->routes[1].gain==.8f&&a->routes[1].room.id==3);
  std::swap(s.values[0],s.values[1]);s.values[0].gain=.4f;auto b=plan();assert(b&&a->SameTopology(*b));
  s.values[2].gain=.1f;assert(!plan());s.values[2].room=Room{2};b=plan();assert(b&&b->count==3&&!a->SameTopology(*b));
  s.values[2].owner=10;assert(!plan());s.values[2].owner=20;s.values[2].gain=std::numeric_limits<float>::quiet_NaN();assert(!plan());
  s.count=9;for(size_t i=0;i<s.count;++i)s.values[i]={uint32_t(i+1),.1f,Room{1}};assert(!plan());
  s.count=17;assert(!plan());
  auto malformed=*a;malformed.count=99;assert(!malformed.Valid(valid)&&!malformed.SameTopology(malformed));
  NativeRoomRouteSet<Room> installed;
  NativeRoomMatrixProgress<int> progress;
  int topology=0,dry_reads=0,dry_writes=0,wet_writes=0;
  bool fail_topology=true,fail_dry=false,fail_wet=false;
  auto apply=[&](const NativeRoomRouteSet<Room>& wanted){
    return ApplyNativeRoomRouteMatrices(installed,wanted,progress,
      [&]{++dry_reads;return 42;},
      [&]{++topology;return !fail_topology;},
      [&](int dry){++dry_writes;assert(dry==42);return !fail_dry;},
      [&](size_t i,float gain){++wet_writes;assert(gain==wanted.routes[i].gain);return !(fail_wet&&i==1);});
  };
  assert(!apply(*a)&&installed.count==0&&!progress.dirty);
  fail_topology=false;fail_dry=true;
  assert(!apply(*a)&&installed.SameTopology(*a)&&progress.dirty&&progress.pending_dry==42);
  assert(topology==2&&dry_reads==2&&dry_writes==1&&wet_writes==0);
  fail_dry=false;fail_wet=true;
  assert(!apply(*a)&&progress.dirty&&!progress.pending_dry&&wet_writes==2);
  fail_wet=false;
  assert(apply(*a)&&!progress.dirty&&topology==2&&wet_writes==4);
  assert(apply(*a)&&wet_writes==4);
  auto changed=*a;changed.routes[0].gain=.2f;changed.routes[1].gain=.3f;
  fail_wet=true;assert(!apply(changed)&&progress.dirty&&wet_writes==6);
  fail_wet=false;assert(apply(changed)&&!progress.dirty&&wet_writes==8);
  assert(installed.routes[0].gain==.2f&&installed.routes[1].gain==.3f);
  NativeRoomRouteSet<Room> empty;
  fail_dry=true;assert(!apply(empty)&&installed.count==0&&progress.pending_dry==42);
  fail_dry=false;assert(apply(*a)&&!progress.dirty&&!progress.pending_dry);
  assert(dry_reads==3); // preserve dry mix across a second topology change
  // Old hardware source failed a dry write before an explicit seek.
  // A replacement successfully applied its own dry/wet state.
  fail_dry=true;assert(!apply(empty)&&progress.pending_dry==42);
  NativeRoomMatrixProgress<int> replacement_progress;
  AdoptReplacementRoomState(installed,progress,*a,replacement_progress);
  assert(installed.SameTopology(*a)&&!progress.dirty&&!progress.pending_dry);
  fail_dry=false;
  const auto writes_before=dry_writes;
  assert(apply(*a)&&dry_writes==writes_before); // never replay the old dry matrix
  // Also preserve the exact state of a replacement, rather than always
  // clearing progress unconditionally.
  replacement_progress.dirty=true;replacement_progress.pending_dry=17;
  AdoptReplacementRoomState(installed,progress,empty,replacement_progress);
  assert(installed.count==0&&progress.dirty&&progress.pending_dry==17);

}
