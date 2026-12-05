#pragma once
#include "eor_anim_active_walk.h"
#include "eor_anim_motion_finalize.h"
#include "eor_anim_events.h"
#include <bit>
#include <stdexcept>

namespace hulk::eor::shared_anim {
// Logical body of USA 825F5CE0..825F5FB4 (method 825F5CC8).
// All addresses are Ops-owned tokens, not host pointers. Position,
// rotation, scale and temporary storage are distinct valid vectors.
// Ops.UpdateTrack can dispatch the separately recovered 825F4B48
// witness; live resource/allocator/callback ABI remains external.
// The entire method is synchronous and assumes no concurrent mutation.
template<class Ops> void UpdateOriginalAnimationOwnerWitness(
    std::uint32_t owner,std::uint32_t position,std::uint32_t rotation,
    std::uint32_t scale,std::uint32_t temporary_translation,
    std::uint32_t temporary_rotation,std::uint32_t ranges,Ops& ops) {
  const auto load3=[&](std::uint32_t a){
    return OriginalAnimationVector{std::bit_cast<float>(ops.ReadWord(a)),
        std::bit_cast<float>(ops.ReadWord(a+4u)),std::bit_cast<float>(ops.ReadWord(a+8u))};
  };
  const auto store3=[&](std::uint32_t a,const OriginalAnimationVector& v){
    for(unsigned i=0;i<3u;++i)ops.WriteWord(a+4u*i,std::bit_cast<std::uint32_t>(v[i]));
  };
  constexpr std::uint32_t frame_stamp=0x82e67e70u;
  if(!WalkOriginalActiveAnimationTracks(owner,ops.ReadWord(frame_stamp),
      temporary_translation,temporary_rotation,ranges,ops))return;
  const auto translation=load3(temporary_translation),angles=load3(temporary_rotation);
  auto pos=position?load3(position):OriginalAnimationVector{};
  auto rot=rotation?load3(rotation):OriginalAnimationVector{};
  const auto scl=position&&scale?load3(scale):OriginalAnimationVector{};
  const auto frame=ops.ReadWord(frame_stamp),previous=ops.ReadWord(owner+40u);
  OriginalAnimationMotionResult result{{},{},0u,previous,0u};
  const auto token=frame-previous==1u?ops.ReadWord(owner+4u):0u;
  if(!FinalizeOriginalAnimationMotion(result,translation,angles,position?&pos:nullptr,
      rotation?&rot:nullptr,position&&scale?&scl:nullptr,frame,token))
    throw std::invalid_argument("original animation owner motion outside verified domain");
  if(position) {store3(temporary_translation,result.translation);store3(position,pos);}
  if(rotation)store3(rotation,rot);
  ops.WriteWord(owner+16u,result.previous_token);
  store3(owner+112u,result.translation);store3(owner+124u,result.angles);
  ops.WriteWord(owner+44u,result.frame44);ops.WriteWord(owner+40u,result.frame40);
  ProcessOriginalAnimationEvents(owner,ranges,1u,ops);
  ClearOriginalAnimationEventNodes(ranges,ops);
}
} // namespace hulk::eor::shared_anim
