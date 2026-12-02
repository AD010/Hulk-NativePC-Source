#pragma once
#include <cstdint>
namespace hulkpc {
constexpr bool ObservedSamplerRequest(bool enabled,bool readSucceeded,
    std::uint32_t observed,std::uint32_t requested) noexcept {
  return enabled && readSucceeded && observed==requested;
}
// Retire enhanced sampler values before the engine snapshots device state.
// MAX is independent of MIN: an earlier driver rollback can have failed.
struct SamplerBlockBoundaryPlan {
  bool restoreMin,restoreMip,restoreMaximum;
  std::uint32_t maximum;
};
constexpr SamplerBlockBoundaryPlan PlanSamplerBlockBoundary(
    bool linearRequested,bool pointRequested,bool ownsMaximum,std::uint32_t originalMaximum) noexcept {
  return {linearRequested,pointRequested,ownsMaximum,originalMaximum};
}
struct StateBlockRecording {
  bool active = false;
  void Begin(bool succeeded) noexcept { if(succeeded) active=true; }
  void End(bool succeeded) noexcept { if(succeeded) active=false; }
  bool AllowsOverrides(bool hooksReady) const noexcept {
    return hooksReady && !active;
  }
};
}
