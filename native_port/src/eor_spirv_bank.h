// Private, verified AOT SPIR-V bank from original EoR shader containers.
// Vulkan-ready modules are indexed by the SHA-256 of the ORIGINAL Xenos
// ShaderContainer, not by mutable guest pointers or legacy PM4 register IDs.
// Does not create GPU PSOs until vertex layouts and descriptors are verified.
#pragma once
#include <algorithm>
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
  SpirvImageCache() noexcept=default;
  SpirvImageCache(const SpirvImageCache&) noexcept {}
  SpirvImageCache& operator=(const SpirvImageCache&) noexcept {
#if defined(__cpp_lib_atomic_shared_ptr) && __cpp_lib_atomic_shared_ptr >= 201711L
    value_.store(Value{},std::memory_order_relaxed);
#else
    std::atomic_store_explicit(&value_,Value{},std::memory_order_relaxed);
#endif
    return *this;
  }
  Value Load() const noexcept {
#if defined(__cpp_lib_atomic_shared_ptr) && __cpp_lib_atomic_shared_ptr >= 201711L
    return value_.load(std::memory_order_acquire);
#else
    return std::atomic_load_explicit(&value_,std::memory_order_acquire);
#endif
  }
  bool Publish(Value& expected,const Value& parsed) const noexcept {
#if defined(__cpp_lib_atomic_shared_ptr) && __cpp_lib_atomic_shared_ptr >= 201711L
    return value_.compare_exchange_strong(expected,parsed,std::memory_order_acq_rel,std::memory_order_acquire);
#else
    return std::atomic_compare_exchange_strong_explicit(&value_,&expected,parsed,
        std::memory_order_acq_rel,std::memory_order_acquire);
#endif
  }
 private:
#if defined(__cpp_lib_atomic_shared_ptr) && __cpp_lib_atomic_shared_ptr >= 201711L
  mutable std::atomic<Value> value_{};
#else
  // libc++ still implements the standard shared_ptr atomic free functions
  // even when the C++20 atomic<shared_ptr> specialization is unavailable.
  mutable Value value_{};
#endif
};
// Static fullscreen shader evidence. The caller still checks live alpha,
// depth/stencil, vertex coordinates, render targets and material ownership.
struct FullscreenVertexProof {
  bool admitted=false,strict_clip=false,depth_requires_w_at_least_one=true;
  bool operator==(const FullscreenVertexProof&) const=default;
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
  // Independently proved reflected Position rows. Unlike the historic
  // c11 family, these may occupy another register span in the USA bank.
  std::optional<uint32_t> scalar_verified_clip_row_base{};
  std::optional<FullscreenVertexProof> scalar_fullscreen_vertex{};
  std::optional<bool> scalar_fullscreen_pixel{};
  bool scalar_implicit_texture_samples=false;
  std::optional<bool> scalar_rect_fullscreen_depth{};
};
inline std::optional<uint32_t> VerifiedPositionRowBase(const Blob& vertex) noexcept {
  if(vertex.stage!=Stage::Vertex)return {};
  if(vertex.scalar_verified_world_view_position)return 11u;
  return vertex.scalar_verified_clip_row_base;
}
// A second reflected name may refer to the same matrix. Two genuinely
// different proven spans are ambiguous; do not choose by iteration order.
template<class Prove>
std::optional<uint32_t> SelectUniqueVerifiedClipRows(std::span<const uint32_t> candidates,Prove&& prove) {
  std::optional<uint32_t> result;
  for(uint32_t first:candidates) {
    if(first>252u || (result && *result==first) || !prove(first))continue;
    if(result)return {};
    result=first;
  }
  return result;
}
// Compare every executable word, ID, decoration and reflection name.
// Only standard source/line debug records are not part of execution.
// In particular OpName/OpMemberName are NOT ignored: the host uses names
// to bind the original constant-buffer ABI. No ID renumbering or opcode
// normalization is authorized here.
inline bool SamePositionExecutable(std::span<const uint32_t> a,
                                   std::span<const uint32_t> b) noexcept {
  if(a.size()<5u || b.size()<5u || a[0]!=0x07230203u ||
     !std::equal(a.begin(),a.begin()+5,b.begin()))return false;
  const auto next=[](std::span<const uint32_t>& tail,
                     std::span<const uint32_t>& instruction) noexcept {
    instruction={};
    while(!tail.empty()) {
      const uint32_t n=tail.front()>>16u,op=tail.front()&65535u;
      if(!n || n>tail.size())return false;
      const auto word=tail.first(n);
      tail=tail.subspan(n);
      switch(op) {
        case 2u: case 4u: case 330u: // SourceContinued/SourceExtension/ModuleProcessed
          if(n<2u)return false;
          continue;
        case 3u: // Source
          if(n<3u)return false;
          continue;
        case 8u: // Line
          if(n!=4u)return false;
          continue;
        case 317u: // NoLine
          if(n!=1u)return false;
          continue;
        default: instruction=word;return true;
      }
    }
    return true;
  };
  a=a.subspan(5);b=b.subspan(5);
  bool executable=false;
  for(;;) {
    std::span<const uint32_t> x,y;
    if(!next(a,x) || !next(b,y) || !std::equal(x.begin(),x.end(),y.begin(),y.end()))
      return false;
    if(x.empty())return executable;
    executable=true;
  }
}
// Inherit only an independently audited c7..c10/c11..c14 program.
// The caller independently checks source reflection and effect identity.
inline bool SameAuditedWorldViewProgram(const Blob& candidate,const Blob& audited) {
  return candidate.stage==Stage::Vertex && audited.stage==Stage::Vertex &&
      audited.scalar_verified_world_view_position &&
      SamePositionExecutable(candidate.spirv,audited.spirv);
}
bool SupportsOriginalUnitWClipProgram(const Blob& vertex);
FullscreenVertexProof OriginalFullscreenVertexProof(const Blob& vertex);
bool OriginalFullscreenPixelProof(const Blob& pixel);
bool OnlyImplicitTextureSamples(std::span<const uint32_t> words) noexcept;
// Static RECTLIST depth/interface condition, not a coverage certificate.
bool OriginalRectFullscreenDepthProof(const Blob& vertex);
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
  bool AuthorizeVerifiedWorldViewPosition(const Digest& source);
  bool AuthorizeVerifiedClipRows(const Digest& source,std::span<const uint32_t> candidates);
  // Lazily analyze only shaders actually used by the game. Concurrent
  // readers share the same immutable result; a new bank has a new cache.
  std::shared_ptr<const std::vector<SpirvImageResource>> Images(
      const Digest& shader_sha256,Stage stage) const;
  size_t size() const noexcept { return shaders_.size(); }
  size_t expected() const noexcept { return expected_; }
  size_t vertex_count() const noexcept { return vertex_count_; }
  size_t pixel_count() const noexcept { return pixel_count_; }
  bool HasFullUsaArchiveCoverage() const noexcept {
    return expected_==5194u && shaders_.size()==5194u &&
        vertex_count_==2597u && pixel_count_==2597u;
  }
  bool HasFullArchiveCoverage() const noexcept {
    return expected_ > 0 && expected_ == shaders_.size();
  }
  void Clear() noexcept { shaders_.clear(); expected_=0; vertex_count_=0; pixel_count_=0; }
 private:
  size_t expected_ = 0;
  size_t vertex_count_ = 0;
  size_t pixel_count_ = 0;
  std::map<Digest, Blob> shaders_;
};
} // namespace hulk::eor::aot
