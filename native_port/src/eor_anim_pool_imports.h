#pragma once
#include <cstdint>

namespace hulk::eor::shared_anim {
// USA 826D55F0, 826D5620, 826D5628, 826D5650. The three import
// thunks at 821A0480, 821A03E0, 821A03D0 encode xboxkrnl ordinals
// 0x12e, 0x125, 0x130: initialize, enter, leave critical section.
// Enter/leave wrappers return 1, irrespective of the import result.
// The timeout argument is not used as a timeout by this critical section.
// These are logical ABI boundaries, not a host lock implementation.
template<class Ops> std::uint32_t InitializeOriginalCriticalSection(
    std::uint32_t lock,Ops& ops) {
  ops.InitializeCriticalSection(lock);
  return lock;
}
inline void DestroyOriginalCriticalSection(std::uint32_t) noexcept {} // original empty leaf

template<class Ops> std::uint32_t EnterOriginalCriticalSection(
    std::uint32_t lock,[[maybe_unused]] std::uint32_t timeout,Ops& ops) {
  ops.EnterCriticalSection(lock);
  return 1u;
}
template<class Ops> std::uint32_t LeaveOriginalCriticalSection(
    std::uint32_t lock,Ops& ops) {
  ops.LeaveCriticalSection(lock);
  return 1u;
}
// USA 826B4320 -> 826BAEC0 -> 826BA6A8. The forwarding thunk
// inserts the global heap object, two zero arguments and flag 1.
// No host pointer conversion, allocation or replacement heap implied.
template<class Ops> std::uint32_t AllocateOriginalBackingBlock(
    std::uint32_t size,std::uint32_t alignment,Ops& ops) {
  return ops.AllocateHeapBlock(0x82ed2cc8u,size,alignment,0u,0u,1u);
}
// USA 826B4440 -> 826B9DA8. Return the original lower heap result.
template<class Ops> std::uint32_t ReleaseOriginalBackingBlock(
    std::uint32_t block,Ops& ops) {
  return ops.ReleaseHeapBlock(0x82ed2cc8u,block);
}
} // namespace hulk::eor::shared_anim
