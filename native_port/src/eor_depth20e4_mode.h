#pragma once
#include <cstdint>

namespace hulk::eor::gpu {
// Attachment representation is part of the material/PSO identity, even
// when the current Draw does not consume the depth plane.
enum class Depth20e4Mode : uint8_t { None, Truncate, NearestEven, NearestEvenExplicitMSAA };

// The Xenos depth-write enable is conditioned on depth-test enable by
// DeriveOriginalXdkGraphicsPipelineState. With depth testing disabled,
// the shader's exported depth is unobservable by this Draw's depth/stencil
// tests. Do not lower it merely because a float24 DSV remains bound.
// The same selection MUST be used for PSO creation and register ABI lookup.
constexpr Depth20e4Mode EffectiveDepth20e4ShaderMode(
    Depth20e4Mode attachment_mode,bool depth_test_enabled) noexcept {
  return depth_test_enabled?attachment_mode:Depth20e4Mode::None;
}
} // namespace hulk::eor::gpu
