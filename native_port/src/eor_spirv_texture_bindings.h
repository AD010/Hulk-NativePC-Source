#pragma once
// Source-only SPIR-V image resource scan for preflight of original Xenos
// shader material mappings. Not a replacement for the original EoR ABI.
#include "eor_spirv_bank.h"
#include <cstdint>
#include <optional>
#include <string_view>
#include <span>
#include <string>
#include <vector>
namespace hulk::eor::aot {
// The scalar resource ABI emitted by hulk_eor_vulkan_hlsl.py. Legacy shader
// resource names have no implied XDK slot.
struct FixedAotImageSlot { uint32_t slot, dimension, binding; };
std::optional<FixedAotImageSlot> DecodeFixedAotImageSlot(std::string_view name);
std::vector<SpirvImageResource> InspectSpirvImageResources(
    std::span<const uint32_t> verified_shader_spirv, std::optional<Stage> stage = {});
} // namespace hulk::eor::aot
