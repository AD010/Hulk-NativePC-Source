#pragma once
#include <array>
#include <bit>
#include <cstdint>
#include <new>

namespace hulk::eor::shared_anim {
// Logical handles, not original guest pointers or a native ABI. USA 825F0A48.
// The scratch array has one 12-byte record per resource +24 entry.
// Release order is +0, +8, +4, followed by the array itself. A signed
// nonpositive count skips the loop but still releases the array.
template<class Ops> void ReleaseTrackScratch(std::uintptr_t& array,
    std::uint32_t count,Ops& ops) {
  if(!array)return;
  if(std::bit_cast<std::int32_t>(count)>0) {
    for(std::uint32_t i=0;i<count;++i) {
      ops.ReleaseBlock(ops.ScratchWord(array,i,0u),124u,18u);
      ops.ReleaseBlock(ops.ScratchWord(array,i,8u),132u,26u);
      ops.ReleaseBlock(ops.ScratchWord(array,i,4u),132u,26u);
    }
  }
  const auto bytes=count*12u;
  ops.ReleaseBlock(array,bytes,bytes%53u);
  array=0;
}
// USA 825F6560, low bit of flags controls storage release. Nested table
// cleanup is independently recovered; resource release is a backend boundary.
template<class Ops> void DestroyTrack(std::uintptr_t track,std::uintptr_t& resource,
    std::uint32_t flags,Ops& ops) {
  ops.ClearNestedTable(track);
  if(resource){ops.ReleaseResource(resource);resource=0;}
  if(flags&1u)ops.ReleaseBlock(track,212u,0u);
}
// USA 825F43A8. Ops supplies exact-key lookup, allocation and dependent
// original operations; failure of allocation is rejected instead of the
// original null dereference. No live ABI replacement is implied.
template<class Ops> void AttachTrack(std::uint32_t key,std::uint32_t resource_key,
    std::uint32_t flags,Ops& ops) {
  auto track=ops.FindTrack(key);
  if(track) {
    const auto current=ops.TrackResource(track);
    if(current && ops.ResourceKey(current)==resource_key) {
      ops.ApplyTrack(track,1u);
      return;
    }
    ops.DisableTrack(track,0u);
    ops.ClearScratch(track);
    ops.AssignResource(track,0u);
  } else {
    const auto storage=ops.AllocateTrack(212u,0u);
    if(!storage)throw std::bad_alloc{};
    track=ops.ConstructTrack(storage);
    if(!track)throw std::bad_alloc{};
    ops.SetScratch(track,0u);
    ops.SetKey(track,key);
    ops.InsertTrack(key,track,0u);
  }
  const auto resource=ops.AcquireResource(resource_key);
  ops.InitializeTrack(track,key,0u,resource);
  ops.SetFlag211(track,static_cast<std::uint8_t>(flags));
  ops.SetFloat100(track,0.f);
  if(!ops.TrackResource(track))ops.RemoveTrack(track);
  else ops.ApplyTrack(track,1u);
}
} // namespace hulk::eor::shared_anim
