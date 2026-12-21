#pragma once
// Decode the source snapshot at the boundary of the native shader packer.
#include "eor_native_shader_constants.h"
#include "eor_xdk_guest_constants.h"

namespace hulk::eor::aot {
inline std::vector<float> PackOriginalXdkFloatConstants(
    const xdk::OriginalShaderRegisters& captured,
    const VerifiedOriginalFloatLayout& layout,
    Stage stage,const Digest& shader_digest) {
  static_assert(xdk::OriginalShaderRegisters::kRegisterCount==kFloatRegisterCount);
  if(stage==Stage::Vertex)
    return PackFloatConstants(captured.vertex,captured.finite_vertex,layout,stage,shader_digest);
  return PackFloatConstants(captured.pixel,captured.finite_pixel,layout,stage,shader_digest);
}
} // namespace hulk::eor::aot
