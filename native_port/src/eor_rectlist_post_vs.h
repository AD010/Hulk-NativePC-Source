#pragma once
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <algorithm>
#include <span>

namespace hulk::eor::native {
// CPU reference for the native post-VS rectangle stage. The original
// USA count table at 0x820252d8 specifies three input vertices per rect.
// Diagonal selection and completion follow the Vulkan rectangle stage
// in Xenia 95a5c3ee250f, not a claim of independently tested Xenos silicon.
// For a provable axis-aligned rectangle, select the diagonal by corner
// identity even if float32 squared lengths tie. This is a geometric
// correction to the reference tie rule, not a verified silicon quirk.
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
  std::array<bool,3> diagonal{},side{};
  for(uint32_t i=0;i<3u;++i) {
    const auto& a=positions[(i+1u)%3u];
    const auto& b=positions[(i+2u)%3u];
    if(!std::isfinite(a[0]) || !std::isfinite(a[1]) ||
       !std::isfinite(b[0]) || !std::isfinite(b[1]))return {};
    const bool dx=a[0]!=b[0],dy=a[1]!=b[1];
    diagonal[i]=dx && dy;side[i]=dx!=dy;
    const float x=b[0]-a[0],y=b[1]-a[1];
    squared[i]=x*x+y*y;
  }
  for(uint32_t i=0;i<3u;++i)
    if(diagonal[i] && side[(i+1u)%3u] && side[(i+2u)%3u])
      return std::array<uint32_t,3>{i,(i+1u)%3u,(i+2u)%3u};
  for(float length:squared)if(!std::isfinite(length))return {};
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
// Ordinary drawing accepts the original three-index groups and runs the
// geometry stage after the actual VS, including projected or clipped draws.
// This check is deliberately independent of object-space position values.
inline bool ValidOriginalRectListIndices(size_t vertex_count,
    std::span<const uint32_t> indices) noexcept {
  if(!vertex_count || indices.empty() || indices.size()%3u)return false;
  for(auto i:indices)if(i>=vertex_count)return false;
  return true;
}
// Stronger unit-W input proof for full-target initialization only.
// No CPU corner is added to the input stream.
inline bool IsUnitClipRectInput(std::span<const RectExport4> vertices,
    std::span<const uint32_t> indices) noexcept {
  if(indices.empty() || indices.size()%3u)return false;
  for(size_t i=0;i<indices.size();i+=3u) {
    std::array<RectExport4,3> p{};
    for(size_t j=0;j<3u;++j) {
      if(indices[i+j]>=vertices.size())return false;
      p[j]=vertices[indices[i+j]];
      for(float v:p[j])if(!std::isfinite(v))return false;
      if(p[j][3]!=1.f || std::abs(p[j][0])>1.f ||
         std::abs(p[j][1])>1.f || p[j][2]<0.f || p[j][2]>1.f)return false;
    }
    const float x0=std::min({p[0][0],p[1][0],p[2][0]});
    const float x1=std::max({p[0][0],p[1][0],p[2][0]});
    const float y0=std::min({p[0][1],p[1][1],p[2][1]});
    const float y1=std::max({p[0][1],p[1][1],p[2][1]});
    if(!(x0<x1 && y0<y1))return false;
    // Keep the conservative original full-coverage proof. Ordinary
    // drawing does not rely on this proof and handles exact axis-aligned
    // diagonal selection in the geometry stage.
    const float width=x1-x0,height=y1-y0;
    const float width_squared=width*width,height_squared=height*height;
    const float diagonal_squared=width_squared+height_squared;
    if(!std::isnormal(width_squared) || !std::isnormal(height_squared) ||
       !(diagonal_squared>width_squared && diagonal_squared>height_squared))return false;
    unsigned mask=0;
    for(const auto& v:p) {
      if((v[0]!=x0 && v[0]!=x1) || (v[1]!=y0 && v[1]!=y1))return false;
      const auto bit=1u<<((v[0]==x1?1u:0u)|(v[1]==y1?2u:0u));
      if(mask&bit)return false;
      mask|=bit;
    }
  }
  return true;
}
// Full-target initialization is stronger than drawing a valid rectangle.
// The caller must independently prove that the VS preserves XY with W=1
// and emits Z, zero or W as its depth. Uniform input Z then also proves
// the synthesized fourth depth is within the Vulkan clip interval.
// No assumption about arbitrary per-vertex depth or interpolation is made.
inline bool CoversOriginalFullscreenRectList(std::span<const RectExport4> vertices,
    std::span<const uint32_t> indices) noexcept {
  if(indices.size()!=3u || !IsUnitClipRectInput(vertices,indices))return false;
  const float z=vertices[indices.front()][2];
  for(const auto index:indices) {
    const auto& p=vertices[index];
    if(std::abs(p[0])!=1.f || std::abs(p[1])!=1.f || p[2]!=z)return false;
  }
  return true;
}
} // namespace hulk::eor::native
