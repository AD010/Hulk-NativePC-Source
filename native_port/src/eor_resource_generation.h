#pragma once
#include <cstdint>
#include <cstddef>
namespace hulk::eor::gpu {
enum class NativeResourceUpdate : uint8_t { Reuse, ReplaceShaderPack, Recreate };
constexpr NativeResourceUpdate SelectNativeResourceUpdate(bool exists,
    bool same_device_archive, bool same_shader_pack) noexcept {
  if(!exists || !same_device_archive)return NativeResourceUpdate::Recreate;
  return same_shader_pack ? NativeResourceUpdate::Reuse : NativeResourceUpdate::ReplaceShaderPack;
}
// Limit both successful/failed pipeline builds AND the number of skipped
// catalogue entries examined during one speculative preparation batch.
// This keeps small streaming admissions from walking the full catalogue.
constexpr std::size_t NativePrewarmScanBudget(std::size_t max_new) noexcept {
  if(!max_new)return 0;
  // Fourfold headroom over the 128 minimum build attempts, with a hard
  // upper bound independent of an externally supplied size_t budget.
  return max_new<=128u ? 512u : max_new>=1024u ? 4096u : max_new*4u;
}
} // namespace hulk::eor::gpu
