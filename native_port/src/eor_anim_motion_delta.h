#pragma once
#include "eor_anim_events.h"
#include "eor_anim_transform_math.h"
#include "eor_anim_trig.h"
#include <stdexcept>

namespace hulk::eor::shared_anim {
// USA 825EFC40: own a 12-byte range payload, then insert it using
// 826C3828. Original does not roll back payload on node allocation
// failure; preserve the witnessed behavior, not a new ownership ABI.
template<class Ops> void AppendOriginalAnimationRange(std::uint32_t owner,
    std::uint32_t track,float begin,float end,Ops& ops) {
  const auto range=ops.AllocateBlock(12u,12u);
  if(!range)return;
  ops.WriteWord(range+4u,std::bit_cast<std::uint32_t>(begin));
  ops.WriteWord(range+8u,std::bit_cast<std::uint32_t>(end));
  ops.WriteWord(range,track);
  InsertOriginalAnimationEvent(owner,range,ops);
}
// USA 825EFCB8: unwrap the endpoint pair by one turn, rotate the
// vector delta around the resource's specified axis at the mean angle,
// and accumulate the angular difference. The original matrix dispatch
// requires resource+116 in [1,3] on the rotation path. Input angles
// and vectors are finite, nonaliasing original samples.
inline void AccumulateOriginalMotionDelta(OriginalAnimationVector& translation,
    float& angular_delta,const OriginalAnimationVector& delta,float begin,float end,
    bool angle_enabled,std::uint32_t resource_flags,unsigned resource_axis,float bias) {
  constexpr float pi=0x1.921fb6p+1f,tau=0x1.921fb6p+2f;
  if(end>begin) {if(end-begin>pi)begin+=tau;}
  else if(begin-end>pi)end+=tau;
  if(angle_enabled && (resource_flags&7u)) {
    if(resource_axis<1u || resource_axis>3u)throw std::out_of_range("motion delta axis");
    float mean=(begin+end)*.5f;
    if(!(resource_flags&0x400u))mean-=bias;
    const auto trig=OriginalAnimationSinCos(-mean);
    const auto transformed=TransformOriginalAnimationVector(delta,
        OriginalAnimationAxisMatrix(resource_axis-1u,trig[0],trig[1]));
    for(unsigned i=0;i<3u;++i)translation[i]+=transformed[i];
  }else for(unsigned i=0;i<3u;++i)translation[i]+=delta[i];
  angular_delta+=(end-begin);
}
} // namespace hulk::eor::shared_anim
