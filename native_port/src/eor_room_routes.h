#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
namespace hulk::eor::audio {
// Positive sends retain their own room and gain. Zero sends need no DSP.
// A bounded graph must reject overflow rather than merge distinct rooms.
template<class Room,size_t Capacity=8>
struct NativeRoomRouteSet {
  struct Route {uint32_t owner=0;float gain=0;Room room{};};
  std::array<Route,Capacity> routes{};
  size_t count=0;
  bool SameTopology(const NativeRoomRouteSet& other) const noexcept {
    if(count>Capacity||other.count!=count)return false;
    for(size_t i=0;i<count;++i)if(routes[i].owner!=other.routes[i].owner)return false;
    return true;
  }
  template<class Validate>
  bool Valid(Validate&& validate) const noexcept {
    if(count>Capacity)return false;
    for(size_t i=0;i<count;++i){
      const auto& r=routes[i];
      if(!r.owner||(i&&routes[i-1].owner>=r.owner)||!std::isfinite(r.gain)||r.gain<=0||r.gain>1||!validate(r.room))return false;
    }
    return true;
  }
};
template<class Room,size_t Capacity=8,class Sends,class Validate>
std::optional<NativeRoomRouteSet<Room,Capacity>> PlanNativeRoomRoutes(const Sends& sends,Validate&& validate) noexcept {
  if(sends.count>sends.values.size())return {};
  NativeRoomRouteSet<Room,Capacity> out;
  for(size_t i=0;i<sends.count;++i){
    const auto& s=sends.values[i];
    if(!s.owner||!std::isfinite(s.gain)||s.gain<0||s.gain>1)return {};
    for(size_t j=0;j<i;++j)if(sends.values[j].owner==s.owner)return {};
    if(s.gain==0)continue;
    if(!s.room||!validate(*s.room)||out.count==Capacity)return {};
    out.routes[out.count++]={s.owner,s.gain,*s.room};
  }
  std::sort(out.routes.begin(),out.routes.begin()+out.count,[](const auto& a,const auto& b){return a.owner<b.owner;});
  return out;
}
// XAudio2 SetOutputVoices changes the actual referenced bus owners
// immediately and resets matrices. A later matrix failure must never
// make a subsequent identical request look fully applied.
template<class Matrix>
struct NativeRoomMatrixProgress {
  bool dirty=false;
  std::optional<Matrix> pending_dry;
};
// Commit hardware-specific routing only after the replacement source is
// successfully admitted. Do not preserve dirty matrix retries belonging
// to the old source voice.
template<class Routes,class Matrix>
void AdoptReplacementRoomState(Routes& installed,NativeRoomMatrixProgress<Matrix>& progress,
    const Routes& replacement,const NativeRoomMatrixProgress<Matrix>& replacement_progress) noexcept {
  installed=replacement;
  progress=replacement_progress;
}
template<class Routes,class Matrix,class ReadDry,class ReplaceTopology,class WriteDry,class WriteWet>
bool ApplyNativeRoomRouteMatrices(Routes& installed,const Routes& wanted,
    NativeRoomMatrixProgress<Matrix>& progress,ReadDry&& read_dry,
    ReplaceTopology&& replace_topology,WriteDry&& write_dry,WriteWet&& write_wet) noexcept {
  if(!installed.SameTopology(wanted)) {
    const auto dry=progress.pending_dry?*progress.pending_dry:read_dry();
    if(!replace_topology())return false;
    // Track actual bus ownership even if any subsequent write fails.
    installed=wanted;
    progress.pending_dry=dry;
    progress.dirty=true;
  }
  if(progress.pending_dry) {
    if(!write_dry(*progress.pending_dry))return false;
    progress.pending_dry.reset();
  }
  for(size_t i=0;i<wanted.count;++i) {
    if(!progress.dirty && installed.routes[i].gain==wanted.routes[i].gain)continue;
    if(!write_wet(i,wanted.routes[i].gain)) {
      progress.dirty=true;
      return false;
    }
  }
  installed=wanted;
  progress.dirty=false;
  return true;
}
} // namespace hulk::eor::audio
