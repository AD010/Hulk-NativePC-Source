#include "../native_port/src/eor_spatial_audio.h"
#include "../native_port/src/eor_fev_voice_schedule.h"
#include <cassert>
#include <limits>
using namespace hulk::eor::audio;
int main(){
  // All valid Windows output layouts must admit the same source cue.
  // For 5.1/7.1 the stereo leg addresses FL/FR only, while the separate
  // X3DAudio leg still contributes the rest of the surround matrix.
  std::array<float,2> mono_stereo{};
  assert(RouteFevPanToHostSpeakers(-1.f,1,2,3,mono_stereo));
  assert((mono_stereo==std::array<float,2>{1,0}));
  std::array<float,4> stereo{};
  assert(RouteFevPanToHostSpeakers(.25f,2,2,0,stereo));
  assert((stereo==std::array<float,4>{.75f,0,0,1}));
  std::array<float,12> surround{};
  surround.fill(1.f);
  assert(RouteFevPanToHostSpeakers(-.5f,2,6,0x3fu,surround));
  assert((surround==std::array<float,12>{1,0,0,0,0,0,0,.5f,0,0,0,0}));
  std::array<float,8> surround71{};
  surround71.fill(1.f);
  assert(RouteFevPanToHostSpeakers(1.f,1,8,0x63fu,surround71));
  assert((surround71==std::array<float,8>{0,1,0,0,0,0,0,0}));
  std::array<float,2> mono_output{.5f,.5f};
  const auto mono_default=mono_output;
  assert(RouteFevPanToHostSpeakers(1.f,2,1,4,mono_output)&&mono_output==mono_default);
  std::array<float,3> unusual{.1f,.2f,.3f};
  const auto unusual_default=unusual;
  assert(RouteFevPanToHostSpeakers(-1.f,1,3,0x1cu,unusual)&&unusual==unusual_default);
  assert(RouteFevPanToHostSpeakers(0.f,1,3,3,unusual)&&unusual==unusual_default);
  assert(!RouteFevPanToHostSpeakers(std::numeric_limits<float>::quiet_NaN(),1,3,7,unusual));
  assert(!RouteFevPanToHostSpeakers(0.f,2,3,7,unusual));
  SpatialVoiceState state;assert(ValidSpatialState(state));
  state.emitter.position={1,2,3};assert(ValidSpatialState(state));
  state.listener.up={0,0,1};assert(!ValidSpatialState(state));state.listener.up={0,1,0};
  state.distance_scale=0;assert(!ValidSpatialState(state));state.distance_scale=1;
  state.emitter.position.x=std::numeric_limits<float>::infinity();assert(!ValidSpatialState(state));
  const std::array<float,2> a{.5f,.5f},b{0,1};std::array<float,2> out{};
  assert(BlendSpatialMatrix(a,b,0,out)&&out==a);
  assert(BlendSpatialMatrix(a,b,1,out)&&out==b);
  assert(BlendSpatialMatrix(a,b,.5f,out)&&out[0]==.25f&&out[1]==.75f);
  auto before=out;assert(!BlendSpatialMatrix(a,b,-1,out)&&out==before);
  std::array<std::byte,24> fields{};fields[11]=std::byte{0x3f};fields[10]=std::byte{0x80};
  FevEventEntry event;event.parameters.push_back({"test",fields,{}});event.layer_records.resize(1);
  FevEffectRecord fx;fx.control=UINT32_MAX;fx.header={0,0x404};fx.points={{{0,0,2}},{{0x3f800000,0x3f800000,2}}};
  event.layer_records[0].effects.push_back(fx);
  std::array<float,1> x{0},y{1};std::array<FevParameterSnapshot,2> snapshots{{{0,x},{20,y}}};
  assert(!BuildFevVoiceSchedule(event,0,snapshots));
  const auto schedule=BuildFevVoiceSchedule(event,0,snapshots,true);
  assert(schedule&&schedule->size()==2&&schedule->front().controls.pan3d_level==0.f&&schedule->back().controls.pan3d_level==1.f);
  assert(!ValidFevVoiceSchedule(*schedule,64,1)&&ValidFevVoiceSchedule(*schedule,64,1,true));
  assert(!ResolveFevFixedGainPitch(event,0,snapshots));
}
