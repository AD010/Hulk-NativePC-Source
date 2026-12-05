#pragma once
#include <cstdint>

namespace hulk::eor::shared_anim {
// USA 825F6574..825F65B8. Logical handle model of the original track
// destructor. Operations are source ABI boundaries, not a native heap.
// The original releases storage only when bit 0 of delete_flags is set.
// Never access the track through this routine after ReleaseBlock.
template<class Ops> std::uint32_t DestroyOriginalAnimationTrack(
    std::uint32_t track,std::uint32_t delete_flags,Ops& ops) {
  ops.DestroyTrackLinkTable(track+184u);
  if(const auto resource=ops.ReadWord(track+168u)) {
    ops.ReleaseAnimationResource(resource);
    ops.WriteWord(track+168u,0u);
  }
  if(delete_flags&1u)ops.ReleaseBlock(track,212u,0u);
  return track; // original returns the handle even when storage was released
}
// USA 825F42EC..825F4344. Original removal clears a linked track's
// relationship, releases its per-track decoder storage, erases the key
// from both owner tables, then invokes the deleting track destructor.
// The source re-reads +72 before each erase. This is NOT a native lifetime
// policy: 825F52CC's caller still reads track fields in the common tail.
// Keep this witness isolated until that ownership contract is recovered.
template<class Ops> void RemoveOriginalAnimationTrack(
    std::uint32_t owner,std::uint32_t track,Ops& ops) {
  if(ops.ReadWord(track+144u)!=0xffffffffu)
    ops.SetOriginalTrackLink(owner,ops.ReadWord(track+72u),0xffffffffu,0.f);
  ops.ReleaseTrackDecoderStorage(owner,track);
  ops.EraseTrackKey(owner+48u,ops.ReadWord(track+72u));
  ops.EraseTrackKey(owner+56u,ops.ReadWord(track+72u));
  (void)DestroyOriginalAnimationTrack(track,1u,ops);
}
} // namespace hulk::eor::shared_anim
