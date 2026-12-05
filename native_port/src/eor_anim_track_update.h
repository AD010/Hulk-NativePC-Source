#pragma once
#include "eor_anim_update_edges.h"
#include "eor_anim_update_samples.h"
#include "eor_anim_unlinked_end.h"
#include "eor_anim_linked_end.h"
#include "eor_anim_accumulation.h"
#include "eor_anim_null_resource_blend.h"
#include "eor_anim_range_dispatch.h"
#include "eor_anim_track_removal.h"

namespace hulk::eor::shared_anim {
// Logical composition of USA 825F4B5C..825F57FC. No host ABI claim.
// Ops is a source-address model with nonaliasing valid fields, valid
// local/destination lists, and separate output vectors. AppendRange must
// target local. On removal the source allocator's readable retired-track
// behavior is REQUIRED through the common tail; not a native free policy.
// Keep this witness disconnected from live code until lifetime and callback
// boundaries have real native replacements and full corpus verification.
template<class Ops> void UpdateOriginalAnimationTrackWitness(
    std::uint32_t owner,std::uint32_t track,std::uint32_t translation,
    std::uint32_t rotation,std::uint32_t destination,std::uint32_t local,Ops& ops) {
  const auto load=[&](std::uint32_t a){return std::bit_cast<float>(ops.ReadWord(a));};
  const auto load3=[&](std::uint32_t a){return OriginalAnimationVector{load(a),load(a+4u),load(a+8u)};};
  const auto store3=[&](std::uint32_t a,const OriginalAnimationVector& v){
    for(unsigned i=0;i<3u;++i)ops.WriteWord(a+4u*i,std::bit_cast<std::uint32_t>(v[i]));
  };
  const auto start=BeginOriginalTrackUpdate(owner,track,load(0x82e2c804u),ops,local);
  if(start.proceed) {
    float weight=start.weight;
    if(start.has_resource) {
      auto state=BeginOriginalTrackSamples(owner,track,ops);
      bool remove=false;
      if(state.path==OriginalTrackFramePath::Advance) {
        AdvanceOriginalTrackFrame(owner,track,state.prior_frame,load(0x82e2c804u),ops);
        remove=FinishOriginalUnlinkedFrame(owner,track,start.emit_events,start.has_motion,state,ops);
      } else FinishOriginalLinkedFrame(owner,track,start.emit_events,start.has_motion,state,ops);
      if(remove)RemoveOriginalAnimationTrack(owner,track,ops);
      else {
        const auto weights=PrepareOriginalTrackBlendWeights(owner,track,weight,ops);
        weight=weights.effective;
        FinishOriginalTrackSamples(owner,track,start.has_motion,state,ops);
        auto tr=load3(translation),rot=load3(rotation);
        AccumulateOriginalAnimationChannelsWithPresence(tr,rot,state.delta,state.angular_delta,
            load3(track+156u),load(track+152u),weights.translation,weights.rotation,
            ops.ReadWord(track+8u),start.angle_channel,weights.replace_translation,
            weights.replace_rotation,load3(0x82e67ee0u),start.translation_axes!=0u);
        store3(translation,tr);store3(rotation,rot);
        DispatchOriginalTrackRanges(owner,track,destination,local,start.emit_events,weight,ops);
      }
    } else if(ops.ReadByte(track+206u)) {
      const auto tm=ops.ReadWord(track+200u),om=ops.ReadWord(owner+76u);
      const float t=tm?load(tm):1.f,o=om?load(om):1.f;
      OriginalNullResourceBlendState state{load3(owner+88u),load3(owner+100u),load(owner+140u),load(owner+136u)};
      const bool has_tr=state.translation_weight!=0.f,has_rot=state.rotation_weight!=0.f;
      auto tr=load3(translation),rot=load3(rotation);
      weight=BlendOriginalNullResourceTrack(state,tr,rot,load3(track+156u),load(track+152u),
          weight,tm?&t:nullptr,om?&o:nullptr,true,ops.ReadByte(track+207u)!=0u);
      if(has_tr)store3(translation,tr);
      if(has_rot)store3(rotation,rot);
      store3(owner+88u,state.persistent_translation);store3(owner+100u,state.persistent_rotation);
      ops.WriteWord(owner+140u,std::bit_cast<std::uint32_t>(state.translation_weight));
      ops.WriteWord(owner+136u,std::bit_cast<std::uint32_t>(state.rotation_weight));
    } else InvokeOriginalTrackCallback(owner,track,translation,rotation,ops);
    UpdateOriginalTrackPersistentWeights(owner,track,weight,ops);
  }
  ClearOriginalAnimationEventNodes(local,ops);
}
} // namespace hulk::eor::shared_anim
