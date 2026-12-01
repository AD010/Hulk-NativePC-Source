#pragma once
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>

namespace hulk::eor::native {
// Conservative proof for a single oversized right triangle covering the
// entire NDC square. Each vertex may have its own positive homogeneous W.
// No approximate comparison or shader-name classification is permitted.
inline bool CoversOriginalFullscreenTriangle(
    std::span<const std::array<float,4>> vertices,
    std::span<const uint32_t> indices) noexcept {
  if(indices.size()!=3u)return false;
  std::array<const std::array<float,4>*,3> positions{};
  for(std::size_t i=0;i<positions.size();++i) {
    if(indices[i]>=vertices.size())return false;
    const auto& v=vertices[indices[i]];
    if(!std::isfinite(v[0]) || !std::isfinite(v[1]) ||
       !std::isfinite(v[2]) || !std::isfinite(v[3]) ||
       v[3]<=0.f || v[2]<0.f || v[2]>v[3])return false;
    positions[i]=&v;
  }
  for(std::size_t i=0;i<positions.size();++i) {
    const auto& corner=*positions[i];
    const double w=corner[3];
    if(std::abs(double(corner[0]))!=w || std::abs(double(corner[1]))!=w)continue;
    const double sx=corner[0]>0.f?1.0:-1.0;
    const double sy=corner[1]>0.f?1.0:-1.0;
    const auto horizontal=[&](const std::array<float,4>& p) noexcept {
      return double(p[1])==sy*double(p[3]) &&
             -sx*double(p[0])>=3.0*double(p[3]);
    };
    const auto vertical=[&](const std::array<float,4>& p) noexcept {
      return double(p[0])==sx*double(p[3]) &&
             -sy*double(p[1])>=3.0*double(p[3]);
    };
    const auto& a=*positions[(i+1u)%3u];
    const auto& b=*positions[(i+2u)%3u];
    if((horizontal(a) && vertical(b)) || (vertical(a) && horizontal(b)))return true;
  }
  return false;
}
} // namespace hulk::eor::native
