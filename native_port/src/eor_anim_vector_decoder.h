#pragma once
#include "eor_anim_vector_tangent.h"
#include "eor_anim_seek.h"
#include "eor_anim_vector_interpolation.h"

namespace hulk::eor::shared_anim {
// Native logical decoder composed from the recovered original vector
// methods. It owns the interval/cache only; the caller owns the immutable
// bitstream and decoded header. Not the original game ABI.
struct OriginalVectorDecoderState {
  AnimationInterval interval{};
  std::uint8_t linear=0;
  std::array<std::array<float,3>,4> keys{};
};
inline void InitializeOriginalVectorDecoder(OriginalVectorDecoderState& decoder,
    const AnimationKeyLayout& layout,std::span<const std::uint32_t> words,
    const std::array<float,3>& scale,const std::array<float,3>& bias,float tangent_scale) {
  decoder.linear=0;decoder.interval.last_frame=-1.f;
  ResetAnimationInterval<false>(decoder.interval,layout,words,false);
  auto tangent=[&](bool side,std::uint32_t index,auto& out){
    out=OriginalVectorTangent(decoder.interval,layout,words,scale,bias,tangent_scale,side?1u:0u,index);
  };
  decoder.keys=PrepareAnimationInterval<false>(decoder.interval,layout,words,scale,bias,tangent);
}
inline std::array<float,3> SampleOriginalVectorDecoder(OriginalVectorDecoderState& decoder,
    const AnimationKeyLayout& layout,std::span<const std::uint32_t> words,
    const std::array<float,3>& scale,const std::array<float,3>& bias,float tangent_scale,float frame) {
  if(!std::isfinite(frame) || frame<0.f || frame>static_cast<float>(std::bit_cast<std::int32_t>(layout.frames-1u)))
    throw std::out_of_range("vector decoder frame");
  auto tangent=[&](bool side,std::uint32_t index,auto& out){
    out=OriginalVectorTangent(decoder.interval,layout,words,scale,bias,tangent_scale,side?1u:0u,index);
  };
  SeekOriginalAnimationInterval<false>(decoder.interval,layout,words,scale,bias,frame,decoder.linear,decoder.keys,tangent);
  auto& interval=decoder.interval;
  VectorSampleInterval sample{interval.begin,interval.end,interval.inverse_duration,interval.last_frame,
      decoder.linear,decoder.keys[0],decoder.keys[1],decoder.keys[2],decoder.keys[3]};
  // The complete seek has already resolved the interval. Reject an
  // inconsistent result rather than silently substitute another sample.
  auto invalid=[](VectorSampleInterval&,float){throw std::logic_error("unresolved vector interval");};
  const auto result=InterpolateOriginalVector(sample,frame,invalid);
  interval.last_frame=sample.last_frame;
  return result;
}
} // namespace hulk::eor::shared_anim
