#pragma once
#include <cstdint>
#include <cstddef>
#include <optional>
#include <span>

namespace hulk::eor::gpu {
// Attachment representation is part of the material/PSO identity, even
// when the current Draw does not consume the depth plane.
enum class Depth20e4Mode : uint8_t { None, Truncate, NearestEven, NearestEvenExplicitMSAA, NearestEvenMSAA, NearestEvenImplicitMSAA };
constexpr bool IsMultisampleDepth20e4Mode(Depth20e4Mode mode) noexcept {
  return mode==Depth20e4Mode::NearestEvenMSAA || mode==Depth20e4Mode::NearestEvenExplicitMSAA || mode==Depth20e4Mode::NearestEvenImplicitMSAA;
}

// The Xenos depth-write enable is conditioned on depth-test enable by
// DeriveOriginalXdkGraphicsPipelineState. With depth testing disabled,
// the shader's exported depth is unobservable by this Draw's depth/stencil
// tests. Do not lower it merely because a float24 DSV remains bound.
// The same selection MUST be used for PSO creation and register ABI lookup.
constexpr Depth20e4Mode EffectiveDepth20e4ShaderMode(
    Depth20e4Mode attachment_mode,bool depth_test_enabled) noexcept {
  return depth_test_enabled?attachment_mode:Depth20e4Mode::None;
}
// The attachment mode is logical. Select the compiled stage variant from
// the original SPIR-V execution mode, never from the physical DSV format.
inline std::optional<Depth20e4Mode> ResolveDepth20e4ShaderMode(
    Depth20e4Mode mode,std::span<const uint32_t> fragment) noexcept {
  if(mode!=Depth20e4Mode::NearestEvenMSAA)return mode;
  if(fragment.size()<5 || fragment[0]!=0x07230203u)return {};
  bool explicit_depth=false;
  for(std::size_t i=5;i<fragment.size();) {
    const auto n=fragment[i]>>16u,op=fragment[i]&65535u;
    if(!n || n>fragment.size()-i)return {};
    if(op==16u && n>=3u && fragment[i+2]==12u)explicit_depth=true;
    i+=n;
  }
  return explicit_depth?Depth20e4Mode::NearestEvenExplicitMSAA:Depth20e4Mode::NearestEvenImplicitMSAA;
}
} // namespace hulk::eor::gpu
