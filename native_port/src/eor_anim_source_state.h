#pragma once
#include <array>
#include <bit>
#include <cstdint>

namespace hulk::eor::shared_anim {
// Native logical handles corresponding to original +12, +20/+24, +28,
// +148 fields. They are not guest addresses or a native object ABI.
struct AnimationSourceState {
  std::uintptr_t auxiliary=0;
  std::array<std::uintptr_t,2> scratch{};
  std::uintptr_t resource=0,extra=0;
};
// USA 825F62F8 and 825F6390. The incoming reference is already owned.
// Do not optimize self-assignment: the original releases the old owner
// even if the two handles compare equal. No extra retain call is made.
template<class Ops> void AssignOwnedResource(std::uintptr_t& slot,
    std::uintptr_t incoming,Ops& ops) {
  if(slot){ops.ReleaseResource(slot);slot=0;}
  slot=incoming;
}
// USA 825EF240: distinct release functions, and both scratch releases
// are called (including a null one) when either scratch field is nonzero.
template<class Ops> void ClearSourceBuffers(AnimationSourceState& state,Ops& ops) {
  if(state.auxiliary){ops.ReleaseAuxiliary(state.auxiliary);state.auxiliary=0;}
  if(state.scratch[0] || state.scratch[1]) {
    for(auto& handle:state.scratch){ops.ReleaseScratch(handle);handle=0;}
  }
}
// USA 825F47C0. The track-table cleanup at 825F4288 is still an
// explicit operation boundary; the remainder is recovered here.
template<class Ops> void ResetAnimationSource(AnimationSourceState& state,Ops& ops) {
  ops.ClearTrackTables();
  ClearSourceBuffers(state,ops);
  AssignOwnedResource(state.resource,0,ops);
  ops.ReleaseScratch(state.extra);state.extra=0;
}
// USA 825F4810. Resource acquisition and allocator backends remain
// separate boundaries. Null resource is rejected instead of the original
// dereference. Preserve the original 32-bit shift and SIGNED threshold.
template<class Ops> bool ReplaceAnimationSource(AnimationSourceState& state,
    std::uint32_t key,Ops& ops) {
  ResetAnimationSource(state,ops);
  const auto incoming=ops.AcquireResource(key);
  AssignOwnedResource(state.resource,incoming,ops);
  if(!state.resource)return false;
  const auto size=ops.ResourceWord24(state.resource)<<6u;
  if(std::bit_cast<std::int32_t>(size)>4096) {
    for(auto& handle:state.scratch)handle=ops.AllocateScratch(size,16u);
  }
  return true;
}
} // namespace hulk::eor::shared_anim
