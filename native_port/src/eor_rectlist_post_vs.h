#pragma once
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace hulk::eor::native {
// CPU reference for a future post-VS rectangle stage. The original
// USA count table at 0x820252d8 specifies three input vertices per rect.
// Diagonal selection and completion follow the Vulkan rectangle stage
// in Xenia 95a5c3ee250f, not a claim of independently tested Xenos silicon.
// No guest vertex bytes, shader invocations or runtime admission change.
using RectExport4=std::array<float,4>;
template<size_t Varyings,size_t Clips=0>
struct RectPostVsVertex {
  RectExport4 position{};
  std::array<RectExport4,Varyings> smooth{};
  std::array<float,Clips> clip{};
};
inline std::optional<std::array<uint32_t,3>> RectPostVsStripOrder(
    const std::array<RectExport4,3>& positions) noexcept {
  std::array<float,3> squared{};
  for(uint32_t i=0;i<3u;++i) {
    const auto& a=positions[(i+1u)%3u];
    const auto& b=positions[(i+2u)%3u];
    if(!std::isfinite(a[0]) || !std::isfinite(a[1]) ||
       !std::isfinite(b[0]) || !std::isfinite(b[1]))return {};
    const float x=b[0]-a[0],y=b[1]-a[1];
    squared[i]=x*x+y*y;
    if(!std::isfinite(squared[i]))return {};
  }
  const uint32_t first=squared[0]>squared[1] && squared[0]>squared[2] ? 0u :
      squared[1]>squared[2] ? 1u : 2u;
  return std::array<uint32_t,3>{first,(first+1u)%3u,(first+2u)%3u};
}
template<size_t Varyings,size_t Clips>
std::optional<std::array<RectPostVsVertex<Varyings,Clips>,4>>
CompleteRectPostVsStrip(const std::array<RectPostVsVertex<Varyings,Clips>,3>& input) noexcept {
  const auto order=RectPostVsStripOrder({input[0].position,input[1].position,input[2].position});
  if(!order)return {};
  using Vertex=RectPostVsVertex<Varyings,Clips>;
  std::array<Vertex,4> out{input[(*order)[0]],input[(*order)[1]],input[(*order)[2]],{}};
  const auto complete=[](float a,float b,float c,float& result) noexcept {
    if(!std::isfinite(a) || !std::isfinite(b) || !std::isfinite(c))return false;
    // Preserve the two source float operations: (v1-v0)+v2.
    const float difference=b-a;
    result=difference+c;
    return std::isfinite(difference) && std::isfinite(result);
  };
  for(size_t component=0;component<4u;++component) {
    if(!complete(out[0].position[component],out[1].position[component],
                 out[2].position[component],out[3].position[component]))return {};
    for(size_t slot=0;slot<Varyings;++slot)
      if(!complete(out[0].smooth[slot][component],out[1].smooth[slot][component],
                   out[2].smooth[slot][component],out[3].smooth[slot][component]))return {};
  }
  for(size_t slot=0;slot<Clips;++slot)
    if(!complete(out[0].clip[slot],out[1].clip[slot],out[2].clip[slot],out[3].clip[slot]))return {};
  return out;
}
} // namespace hulk::eor::native
