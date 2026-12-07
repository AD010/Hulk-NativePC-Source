// Private, verified AOT SPIR-V bank from original EoR shader containers.
// Vulkan-ready modules are indexed by the SHA-256 of the ORIGINAL Xenos
// ShaderContainer, not by mutable guest pointers or legacy PM4 register IDs.
// Does not create GPU PSOs until vertex layouts and descriptors are verified.
#pragma once
#include <array>
#include <atomic>
#include <bitset>
#include <optional>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <span>
#include <vector>

namespace hulk::eor::aot {
enum class Stage : uint32_t { Vertex = 1, Pixel = 2 };
using Digest = std::array<uint8_t, 32>;
struct SpirvImageResource {
  std::string exact_variable_name;
  uint32_t descriptor_set=UINT32_MAX;
  uint32_t binding=UINT32_MAX;
  // SPIR-V OpTypeImage operands: Dim=1 is 2D, Arrayed=1 requires
  // Texture2DArray even if the texture has only one array layer.
  uint32_t spirv_dim=UINT32_MAX;
  bool image_arrayed=false;
  bool image_multisampled=false;
};
// Keep Blob an aggregate and copyable for synthetic source fixtures.
// A copied or moved Blob gets an empty derived cache; only the bank's
// immutable resident bytecode may publish its own reflection.
struct SpirvImageCache {
  using Value=std::shared_ptr<const std::vector<SpirvImageResource>>;
  mutable std::atomic<Value> value{};
  SpirvImageCache() noexcept=default;
  SpirvImageCache(const SpirvImageCache&) noexcept {}
  SpirvImageCache& operator=(const SpirvImageCache&) noexcept {
    value.store(Value{},std::memory_order_relaxed);
    return *this;
  }
};
struct Blob {
  Stage stage = Stage::Vertex;
  std::vector<uint32_t> spirv;
  // Derived once from immutable, structurally verified AOT bytecode.
  // Synthetic caller-created Blobs can omit these and use uncached analysis.
  std::optional<std::bitset<256>> scalar_register_reads{};
  std::optional<bool> scalar_preserves_clip_xyw{};
  // Only ShaderBank::Images publishes this immutable static reflection.
  // It is never a live material, texture handle, sampler state or PSO.
  SpirvImageCache cached_images{};
  // The immutable translated pixel shader may address only RT0 (plus
  // fragment depth/sample-mask builtins), independent of RB_COLOR_MASK.
  std::optional<bool> scalar_rt0_only{};
  std::optional<uint32_t> fragment_output_mask{};
  // Immutable shader-only proof; actual referenced vertex W is checked per Draw.
  std::optional<bool> scalar_unit_w_clip_program{};
  // Audited original source SHA + exact translated module fingerprint.
  // Never infer this property from effect name or matrix shape alone.
  bool scalar_verified_world_view_position=false;
};
// Only byte-for-byte identical executable words may inherit the audited
// World c7..c10 / ViewProj c11..c14 program proof. The caller independently
// checks the candidate's original reflection and effect/pass identity.
inline bool SameAuditedWorldViewProgram(const Blob& candidate,const Blob& audited) {
  return candidate.stage==Stage::Vertex && audited.stage==Stage::Vertex &&
      audited.scalar_verified_world_view_position && !audited.spirv.empty() &&
      candidate.spirv==audited.spirv;
}
bool SupportsOriginalUnitWClipProgram(const Blob& vertex);
// Four bits per original color location; nullopt is an unsupported interface.
std::optional<uint32_t> OriginalFragmentOutputMask(std::span<const uint32_t> words);
bool HasOnlyRt0FragmentOutputs(std::span<const uint32_t> words);
// Scalar resource ABI is independent of the number of valid float color
// outputs. The actual Draw's physical attachments and write mask are
// checked separately by SupportsOriginalColorWriteMask before GPU replay.
inline bool SupportsOriginalScalarFragmentInterface(const Blob& pixel) {
  return pixel.stage==Stage::Pixel &&
      (pixel.fragment_output_mask ? pixel.fragment_output_mask :
       OriginalFragmentOutputMask(pixel.spirv)).has_value();
}
// A nonzero upper XDK write mask may refer to a retained attachment
// outside this epoch. Only drop those component fields when the exact
// program cannot address them. If the guest already masked them off,
// Vulkan itself discards outputs with no matching color attachment.
// https://docs.vulkan.org/spec/latest/chapters/interfaces.html
inline bool SupportsOriginalRt0WriteMask(uint32_t mask,const Blob& pixel) {
  if(pixel.stage!=Stage::Pixel || (mask&~0xffffu))return false;
  return !(mask&0xfff0u) || (pixel.scalar_rt0_only ? *pixel.scalar_rt0_only :
                           HasOnlyRt0FragmentOutputs(pixel.spirv));
}
inline bool SupportsOriginalColorWriteMask(uint32_t mask,const Blob& pixel,uint32_t attachment_count) {
  if(pixel.stage!=Stage::Pixel || attachment_count>4u || (mask&~0xffffu))return false;
  if(!attachment_count)return !mask && SupportsOriginalScalarFragmentInterface(pixel);
  if(attachment_count==1u)return SupportsOriginalRt0WriteMask(mask,pixel);
  const auto outputs=pixel.fragment_output_mask ? pixel.fragment_output_mask :
      OriginalFragmentOutputMask(pixel.spirv);
  const uint32_t attached=(1u<<(4u*attachment_count))-1u;
  return outputs && !(*outputs&mask&~attached);
}
class ShaderBank {
 public:
  // HEORSPV1 + expected/compiled counts + [source SHA, stage, words, SPIR-V].
  // Throws on corrupt payloads, duplicate keys, unsupported SPIR-V and tails.
  void Load(const std::filesystem::path& private_bank);
  const Blob* Find(const Digest& shader_sha256, Stage stage) const;
  // Load-time only, before publishing an immutable bank to render workers.
  bool AuthorizeIdenticalWorldViewPosition(const Digest& source);
  // Lazily analyze only shaders actually used by the game. Concurrent
  // readers share the same immutable result; a new bank has a new cache.
  std::shared_ptr<const std::vector<SpirvImageResource>> Images(
      const Digest& shader_sha256,Stage stage) const;
  size_t size() const noexcept { return shaders_.size(); }
  size_t expected() const noexcept { return expected_; }
  bool HasFullArchiveCoverage() const noexcept {
    return expected_ > 0 && expected_ == shaders_.size();
  }
  void Clear() noexcept { shaders_.clear(); expected_ = 0; }
 private:
  size_t expected_ = 0;
  std::map<Digest, Blob> shaders_;
};
} // namespace hulk::eor::aot
