#pragma once
#include <array>
#include <bit>
#include <cstdint>
#include <new>

namespace hulk::eor::shared_anim {
// USA 825F2538, successful allocation path. The two resources are distinct:
// model+28 owns the channel count; track+168 owns frame count and table.
// Tokens are backend handles, not host pointer casts. On null allocation
// return false; the original may dereference it. Failure rollback is not
// recovered, so this is not suitable for live replacement yet.
template<class Ops> bool CreateOriginalTrackScratch(std::uint32_t model_resource,
    std::uint32_t track,Ops& ops) {
  const auto count=ops.ResourceWord(model_resource,24u);
  const auto bytes=count*12u;
  const auto array=ops.AllocateBlock(bytes,bytes%53u);
  ops.SetScratch(track,array);
  const auto frame_count=ops.ResourceWord(ops.TrackResource(track),20u);
  if(std::bit_cast<std::int32_t>(count)>0) {
    if(!array)return false;
    for(std::uint32_t i=0;i<count;++i) {
      const auto resource=ops.TrackResource(track);
      auto table=ops.ResourceWord(resource,152u);
      if(table&1u)table&=~1u;
      else table=ops.ReadWord(table);
      // Source +0/+8/+4 -> destination +0/+4/+8. Only negative
      // descriptors cause allocation; the magnitude uses PPC modulo neg.
      constexpr std::array<unsigned,3> source_offsets{0,8,4};
      for(unsigned j=0;j<3;++j) {
        const auto offset=source_offsets[j];
        const auto descriptor=ops.ReadWord(table+i*12u+offset);
        if(std::bit_cast<std::int32_t>(descriptor)>=0) {
          ops.WriteWord(array+i*12u+j*4u,0u);
          continue;
        }
        const auto storage=ops.AllocateBlock(j==0?124u:132u,j==0?18u:26u);
        if(storage)ops.WriteWord(storage,0u);
        ops.WriteWord(array+i*12u+j*4u,storage);
        if(!storage)return false;
        const auto reread=ops.ReadWord(table+i*12u+offset);
        ops.InitializeScratch(j==0,storage,ops.TrackResource(track)+80u,0u-reread,frame_count);
      }
    }
  }
  const auto frame=ops.FrameBits(track);
  ops.SetFrameBits(track,0u);
  const auto vector=ops.SampleTrackVectorBits(track);
  for(unsigned i=0;i<3;++i)ops.SetSampleBits(track,172u+i*4u,vector[i]);
  ops.SetFrameBits(track,frame);
  return true;
}
} // namespace hulk::eor::shared_anim
