#pragma once
#include <cstdint>

namespace hulk::eor::shared_anim {
// USA 825F5CE0..825F5DBC (empty-list branch to 825F5DC8). The local accumulator and range-list tokens
// must designate writable distinct storage owned by the caller. These
// are backend addresses, not reinterpret_cast host pointers. The stamp
// is written even if owner byte85 disables the update. In that case
// return false and leave all accumulators and lists unchanged.
// UpdateTrack is the remaining original 825F4B48 operation boundary.
// Read next BEFORE invoking it: the operation may modify the list.
template<class Ops> bool WalkOriginalActiveAnimationTracks(std::uint32_t owner,
    std::uint32_t frame,std::uint32_t temporary_translation,
    std::uint32_t temporary_rotation,std::uint32_t ranges,Ops& ops) {
  ops.WriteWord(owner+32u,frame);
  if(!ops.ReadByte(owner+85u))return false;
  for(unsigned i=0;i<4u;++i)ops.WriteWord(owner+88u+4u*i,0u);
  ops.WriteWord(ranges,0u);
  ops.WriteWord(owner+104u,0u);ops.WriteWord(owner+108u,0u);
  auto node=ops.ReadWord(owner+56u);
  ops.WriteWord(temporary_translation+8u,0u);
  ops.WriteByte(owner+84u,0u);
  ops.WriteWord(temporary_translation+4u,0u);
  ops.WriteWord(temporary_translation,0u);
  for(unsigned i=3u;i>0u;--i)ops.WriteWord(temporary_rotation+4u*(i-1u),0u);
  ops.WriteWord(owner+140u,0u);ops.WriteWord(owner+136u,0u);
  while(node) {
    const auto track=ops.ReadWord(node+24u);
    const auto next=ops.ReadWord(node+16u);
    const auto flags=ops.ReadWord(track+8u);
    const bool persistent=(flags&0x800u) && !(flags&0x100u);
    ops.UpdateTrack(owner,track,persistent?owner+88u:temporary_translation,
        persistent?owner+100u:temporary_rotation,ranges);
    node=next;
  }
  return true;
}
} // namespace hulk::eor::shared_anim
