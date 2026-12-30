// Actual USA XDK call provenance, NOT a fabricated EoR Draw submission.
// Keep original PPC call-through and memory untouched. Opt-in audit only.
#pragma once
#include <compare>
#include "eor_xdk_guest_constants.h"
#include "eor_engine_vertex_declaration.h"
#include "eor_engine_geometry_submission.h"
#include "eor_xenos_topology.h"
#include "eor_usa_material_textures.h"
#include "eor_material_sampled_archive_keys.h"
#include "eor_runtime_pixel_image.h"
#include "eor_original_resolve_region.h"
#include "eor_original_resolve_destination.h"
#include "eor_original_engine_screen.h"
#include "eor_original_virtual_shader_identity.h"
#include "eor_original_font_source.h"
#include "eor_native_segment_completion.h"
#include "eor_native_prefix_queue.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <tuple>

namespace hulk::eor::xdk {
enum class Kind : uint8_t {
  DrawVertices, DrawIndexedVertices, DrawVerticesUP, EndVertices,
  DrawIndexedVerticesUP
};
// These six bl instructions were observed in the PRIVATE AOT corpus from
// SHA-pinned USA default.xex (98,726 generated PPC function definitions).
// r3..r6 / r3..r7 are independently verified source XDK method arguments.
// A direct bl sets LR to its next instruction; a TAIL branch (b) does not.
// Never resolve a tail-call LR to a presumed engine Draw owner, and never
// claim that knowing a caller proves its model, material, effect or shader.
inline constexpr uint32_t ProvenUsaXdkDirectBlCaller(
    uint32_t xdk_function,uint32_t source_lr) noexcept {
  switch(xdk_function) {
    case 0x8288D8F8u: return source_lr==0x82676344u ? 0x82676328u : 0u;
    case 0x8288DF30u: // XDK DrawVertices: only one source-defined bl.
      return source_lr==0x82676430u ? 0x82676400u : 0u;
    case 0x8288E318u: // XDK DrawIndexedVertices: five source-defined bl.
      switch(source_lr) {
        case 0x82640614u: return 0x82640578u;
        case 0x8264164Cu: return 0x82641618u;
        case 0x8265B53Cu: return 0x8265B420u;
        case 0x82668184u: return 0x826680B8u;
        case 0x8266899Cu: return 0x826688D0u;
        default: return 0u;
      }
    default: return 0u;
  }
}
// Original actual XDK command chronology is essential for a sole Vulkan
// presenter: Draws alone omit clears, RT/depth changes, tiled resolves and
// postprocessing. The events record real PPC call arguments but intentionally
// do NOT invent the ABI of pointed-to guest rectangle/resolve structures.
enum class CommandKind : uint8_t {
  DrawVertices, DrawIndexedVertices, DrawVerticesUP,
  SetRenderTarget, SetDepthStencilSurface,
  ClearF, Resolve, BeginTiling, EndTiling, Present, EndVertices,
  DrawIndexedVerticesUP
};
// The original SetRenderTarget ABI uses r4 for the slot and r5 for
// the surface pointer. In a native RT0-only graph, explicit unbinding of
// slots 1..3 is a no-op, not a request for multiple render targets.
inline constexpr bool IsUnusedOriginalColorSlotUnbind(
    CommandKind kind,uint32_t slot,uint32_t surface) noexcept {
  return kind==CommandKind::SetRenderTarget && slot>=1u && slot<=3u && !surface;
}
// The terminal Resolve already owns the source pixels. Subsequent target
// selections are guest state for the next frame, not native image writes.
// This is valid ONLY after that frame's final color Resolve, and never
// authorizes another Draw, Clear, Resolve or tiling command.
inline constexpr bool IsOriginalTerminalTargetSelection(
    CommandKind kind,uint32_t slot) noexcept {
  return kind==CommandKind::SetDepthStencilSurface ||
      (kind==CommandKind::SetRenderTarget && slot<=3u);
}
// Source-verified ClearF(dev, flags, rect, color*, Z in f1, stencil).
// Values are BE-decoded at the REAL PPC call, before guest memory can
// change. Original bound surfaces still require independent ownership proof.
struct OriginalXdkClearF {
  uint32_t flags=0;
  bool has_rect=false,has_color=false;
  std::array<int32_t,4> rect{}; // original x0,y0,x1,y1
  std::array<float,4> color{};
  float depth=1.f;
  uint8_t stencil=0;
};
inline bool IsValidOriginalTargetClear(const OriginalXdkClearF& clear,
                                       uint32_t width,uint32_t height) noexcept {
  if(!width || !height || width>INT32_MAX || height>INT32_MAX ||
     !clear.flags || (clear.flags&~0x31u) ||
     ((clear.flags&1u) && !clear.has_color) ||
     ((clear.flags&0x10u) &&
      (!std::isfinite(clear.depth) || clear.depth<0.f || clear.depth>1.f)))
    return false;
  if(clear.flags&1u)
    for(float channel:clear.color)
      if(!std::isfinite(channel))return false;
  const auto& r=clear.rect;
  return !clear.has_rect || (r[0]>=0 && r[1]>=0 && r[2]>r[0] && r[3]>r[1] &&
                             r[2]<=int64_t(width) && r[3]<=int64_t(height));
}
inline bool IsOriginalFullTargetClear(const OriginalXdkClearF& clear,
                                      uint32_t width,uint32_t height) noexcept {
  return IsValidOriginalTargetClear(clear,width,height) &&
         (!clear.has_rect || clear.rect==std::array<int32_t,4>{0,0,int32_t(width),int32_t(height)});
}
std::optional<OriginalXdkClearF> CaptureOriginalXdkClearF(
    const std::array<uint32_t,8>& gpr,double depth_f1,
    ReadGuestBytes reader,void* guest_base) noexcept;
struct RawCommand {
  CommandKind kind=CommandKind::DrawVertices;
  uint32_t function=0, lr=0;
  std::array<uint32_t,8> gpr{};  // original r3..r10
  uint32_t draw_ordinal=UINT32_MAX; // populated only for Draw commands
  // Preserve the original PPC r11 snapshot independently from the stable
  // r3..r10 command ABI. This is provenance only; it is not promoted to a
  // vertex stride or other UP argument without an authenticated caller ABI.
  uint32_t source_r11=0;
  std::optional<OriginalXdkClearF> captured_clear{};
  std::optional<OriginalResolveRegion> captured_resolve{};
  std::optional<OriginalRasterWindow> captured_resolve_raster{};
  uint32_t captured_resolve_color_owner=0;
  // Clear-only passes may have no Draw from which to learn their surface.
  // Snapshot the real bound device and RB format state at ClearF entry.
  // Only ClearF owns these snapshots. Embedding them in every Draw,
  // Resolve and Present inflated the entire command stream by more than
  // a kilobyte per command; immutable shared storage keeps copies cheap.
  std::shared_ptr<const OriginalVsMatrices> captured_clear_targets{};
  std::shared_ptr<const OriginalXdkFixedGraphicsState> captured_clear_fixed{};
  // Resolve-only targets need independent source layout evidence too.
  std::shared_ptr<const OriginalVsMatrices> captured_resolve_targets{};
  std::shared_ptr<const OriginalXdkFixedGraphicsState> captured_resolve_fixed{};
  // Actual r6 texture header at Resolve entry, not a later sampler's view.
  // Missing witness cannot authorize an otherwise unproved destination.
  std::optional<OriginalResolveDestination> captured_resolve_destination{};
  // Source engine initialization dimensions, not a terminal front owner.
  std::optional<OriginalEngineScreen> captured_engine_screen{};
};
// A prefix can authorize an early logical screen extent only when its
// independently captured engine/device witness remains consistent.
// Missing or conflicting evidence leaves the complete-frame path intact.
inline std::optional<OriginalEngineScreen> CapturedOriginalEngineScreen(
    std::span<const RawCommand> commands) noexcept {
  std::optional<OriginalEngineScreen> screen;
  for(const auto& c:commands) {
    if(c.kind!=CommandKind::ClearF && c.kind!=CommandKind::Resolve)continue;
    if(!c.captured_engine_screen)return {};
    const auto& live=*c.captured_engine_screen;
    if(!live.owner || (live.owner&3u) || !live.device || (live.device&3u) ||
       live.device!=c.gpr[0] || !live.width || !live.height ||
       live.width>8192u || live.height>8192u || (screen && *screen!=live))return {};
    screen=live;
  }
  if(screen)for(const auto& c:commands)if(c.gpr[0]!=screen->device)return {};
  return screen;
}
std::optional<OriginalResolveRegion> CaptureOriginalColorResolveRegion(
    const std::array<uint32_t,8>& gpr,ReadGuestBytes read,void* state) noexcept;
// Simple original XDK color Resolve selectors 0..3, with no sample
// selection, depth copy or post-Resolve clear. Upper slots require the
// original live device's captured source owner, never RT0 substitution.
inline std::optional<uint32_t> OriginalColorResolveSource(const RawCommand& cmd,uint32_t rt0) noexcept {
  if(cmd.kind!=CommandKind::Resolve || cmd.gpr[1]>3u)return {};
  if(cmd.gpr[1]==0u) {
    if(!rt0 || (cmd.captured_resolve_color_owner && cmd.captured_resolve_color_owner!=rt0))return {};
    return rt0;
  }
  if(!cmd.captured_resolve_color_owner)return {};
  return cmd.captured_resolve_color_owner;
}
inline std::optional<OriginalResolveRegion> DecodeOriginalColorResolveRegion(
    const RawCommand& cmd,uint32_t width,uint32_t height,
    uint32_t dw=0,uint32_t dh=0) noexcept {
  if(!dw && !dh){dw=width;dh=height;}
  if(cmd.kind!=CommandKind::Resolve || cmd.gpr[1]>3u || !cmd.gpr[3] ||
     cmd.gpr[5] || cmd.gpr[6] || !width || !height || width>8192 || height>8192 ||
     !dw || !dh || dw>8192u || dh>8192u)return {};
  if((cmd.gpr[2] || cmd.gpr[4]) && !cmd.captured_resolve)return {};
  auto region=cmd.captured_resolve.value_or(OriginalResolveRegion{});
  if(!cmd.gpr[2])region.source={0,0,int32_t(width),int32_t(height)};
  if(!cmd.gpr[4])region.destination={0,0};
  if(!ValidOriginalResolveRegion(region,width,height,dw,dh))return {};
  return region;
}
// Selector 4: original level-zero, slice-zero depth Resolve. Source
// and destination extents are independently proven by the target graph.
inline std::optional<OriginalResolveRegion> DecodeOriginalDepthResolveRegion(
    const RawCommand& cmd,uint32_t sw,uint32_t sh,uint32_t dw,uint32_t dh) noexcept {
  if(cmd.kind!=CommandKind::Resolve || cmd.gpr[1]!=4u || !cmd.gpr[3] ||
     cmd.gpr[5] || cmd.gpr[6] || !sw || !sh || !dw || !dh ||
     sw>8192u || sh>8192u || dw>8192u || dh>8192u)return {};
  if((cmd.gpr[2] || cmd.gpr[4]) && !cmd.captured_resolve)return {};
  auto region=cmd.captured_resolve.value_or(OriginalResolveRegion{});
  if(!cmd.gpr[2])region.source={0,0,int32_t(sw),int32_t(sh)};
  if(!cmd.gpr[4])region.destination={0,0};
  if(!ValidOriginalResolveRegion(region,sw,sh,dw,dh))return {};
  if(!(sw==dw && sh==dh && region.IsFull(sw,sh))) {
    // Same XDK 8-texel Resolve edge grid as color. Do not silently
    // round the source rectangle or destination atlas offset.
    for(int32_t v:region.source)if(v&7)return {};
    for(int32_t v:region.destination)if(v&7)return {};
  }
  return region;
}
struct OriginalGuestBufferBytes {
  uint32_t guest_object=0,guest_address=0,guest_size=0;
  std::vector<std::byte> bytes;
};
struct UsaIndexBufferBinding {
  uint32_t object=0,address=0,bytes=0,element_bytes=0,endian=0;
  bool Matches(const OriginalGuestBufferBytes& buffer) const noexcept {
    return object && object==buffer.guest_object && address==buffer.guest_address &&
           bytes==buffer.guest_size && bytes==buffer.bytes.size() &&
           (element_bytes==2 || element_bytes==4) && address%element_bytes==0 &&
           !(bytes%element_bytes) && endian<4;
  }
  // From least to most significant byte, the four DMA modes use these
  // permutations within a physical DWORD. 16-bit pairs can exchange lanes.
  uint32_t ByteXor() const noexcept {return endian^(endian>>1);}
  std::optional<uint32_t> Read(std::span<const std::byte> raw,uint32_t index) const noexcept;
};
std::optional<UsaIndexBufferBinding> ReadUsaIndexBufferBinding(
    uint32_t object,ReadGuestBytes read,void* state) noexcept;
// Compatibility names for the independent engine source-data types.
using UsaVertexElement=native::EngineVertexElement;
using UsaVertexDeclaration=native::EngineVertexDeclaration;
std::optional<UsaVertexDeclaration> ReadUsaVertexDeclaration(
    uint32_t object,ReadGuestBytes read,void* state) noexcept;
struct UsaVertexStreamBinding {
  uint32_t object=0,allocation_address=0,allocation_bytes=0;
  uint32_t offset=0,length=0,stride=0;
  bool Matches(const OriginalGuestBufferBytes& buffer) const noexcept {
    return object && object==buffer.guest_object && allocation_address==buffer.guest_address &&
           allocation_bytes==buffer.guest_size && buffer.bytes.size()==allocation_bytes &&
           offset<=allocation_bytes && length==allocation_bytes-offset && length && stride;
  }
};
// USA SetStreamSource stores an encoded vertex fetch pair. Recover the
// current byte window from the resource and the same device's bound slot.
std::optional<UsaVertexStreamBinding> ReadUsaVertexStreamBinding(
    uint32_t device,uint32_t slot,uint32_t object,ReadGuestBytes read,void* state) noexcept;
// Per-Present immutable snapshots. Re-read at EVERY Draw: object/address
// equality does not prove unchanged vertices. Only byte equality permits
// reuse. Caller serializes Capture/Reset with the original frame collector.
struct OriginalGuestBufferCaptureStats {
  uint64_t compare_requests=0,compare_bytes=0,read_requests=0,read_bytes=0;
  uint64_t reuse_hits=0,published_versions=0;
  uint32_t max_request_bytes=0;
};
class OriginalGuestBufferSnapshots {
 public:
  using CompareBytes=std::optional<bool> (*)(void*,uint32_t,const std::byte*,size_t) noexcept;
  explicit OriginalGuestBufferSnapshots(size_t budget=64u<<20,CompareBytes compare=nullptr)
      : budget_(budget),compare_(compare) {}
  std::shared_ptr<const OriginalGuestBufferBytes> Capture(
      uint32_t object,uint32_t address,uint32_t bytes,
      ReadGuestBytes reader,void* reader_state);
  void Reset() noexcept;
  // Preserve a bounded previous-frame working set; admission is still exact.
  void BeginFrame() noexcept;
  OriginalGuestBufferCaptureStats Stats() const noexcept {return stats_;}
  size_t RetainedBytes() const noexcept {
    size_t live=retained_bytes_;
    for(const auto& [owner,bytes]:retired_)if(owner.expired())live-=bytes;
    return live;
  }
 private:
  void ReclaimExpiredVersions() noexcept;
  size_t budget_=0,retained_bytes_=0;
  CompareBytes compare_=nullptr;
  OriginalGuestBufferCaptureStats stats_{};
  using SnapshotMap=std::map<std::tuple<uint32_t,uint32_t,uint32_t>,
           std::shared_ptr<const OriginalGuestBufferBytes>>;
  SnapshotMap latest_,previous_;
  // Old revisions may outlive their cache entry via an immutable Draw.
  // Weak ownership lets us recover their budget once the last Draw releases.
  std::vector<std::pair<std::weak_ptr<const OriginalGuestBufferBytes>,size_t>> retired_;
  std::vector<std::byte> scratch_;
};
// Original USA shader/geometry class virtual method slot +16, identified
// from the USER-PRIVATE fully mapped PPC image and its named .rdata vtables.
// This is a genuine original EoR ENGINE entrypoint, not an XDK wrapper.
// At a live original PPC method entrance, r3 contains the shader instance
// whose first BE32 word MUST equal this original class vtable. A wrong
// object/version fails closed. Method entry alone cannot prove the shader
// effect/mesh/material/texture/sampler ownership of an actual XDK Draw.
// All 52 named original USA EoR shader class vtables have just 20 distinct
// source code method entries at virtual slot +16. 33 named classes share
// 0x826432F0: never attribute a class by guest method address alone.
// The paired guest vtable MUST be read live from original BE32 this[0].
inline constexpr bool ProvenUsaEorShaderMethodEntry(uint32_t method) noexcept {
  switch(method) {
    case 0x826432f0u:
    case 0x82651978u:
    case 0x82652420u:
    case 0x82652b60u:
    case 0x8265b420u:
    case 0x82662780u:
    case 0x82665288u:
    case 0x82665500u:
    case 0x82668d50u:
    case 0x82669630u:
    case 0x8266a0c0u:
    case 0x8266c668u:
    case 0x8266cc28u:
    case 0x8266d6d0u:
    case 0x8266ddd0u:
    case 0x8266e520u:
    case 0x8266eb88u:
    case 0x8266f198u:
    case 0x8266fef8u:
    case 0x82670738u:
      return true;
    default: return false;
  }
}
inline constexpr bool ProvenUsaEorShaderMethodVtablePair(
    uint32_t method,uint32_t vtable) noexcept {
  if(!method || !vtable)return false;
  switch(method) {
    case 0x826432f0u: // 33 shared genuine EoR classes
      switch(vtable) {
        case 0x82065e78u: // ESkyDomeDynamicShader
        case 0x82065f20u: // EVolumetricCloudsShader
        case 0x82065f84u: // EVolumetricFogBoxShader
        case 0x82066020u: // EIntersectionSunRayShader
        case 0x82066074u: // EVolumePointLightOutsideShader
        case 0x820660e4u: // EVolumePointLightInsideShader
        case 0x82066154u: // EVolumeSpotLightOutsideShader
        case 0x820661c4u: // EVolumeSpotLightInsideShader
        case 0x82066234u: // EGroundFogPlaneShader
        case 0x82066294u: // EBuildingWithWindowsShader
        case 0x820662fcu: // EBuildingWithWindowsShader2UV
        case 0x8206636cu: // ESkyDomeShader
        case 0x820663f4u: // ERipplePuddleShader
        case 0x82066450u: // EBuildingRoofShader
        case 0x8206659cu: // EOverheadCloudsShader
        case 0x820665fcu: // ESurfaceEmitterShader
        case 0x8206665cu: // ESurfaceDripShader
        case 0x820666b4u: // ELeafClusterShader
        case 0x82066744u: // EExplosionDistortionShader
        case 0x820667acu: // ECloudLayerShader
        case 0x82066804u: // EEnergyShieldShader
        case 0x82066860u: // EOceanFastShader
        case 0x820668f0u: // ECameraParticleBoxShader
        case 0x8206b550u: // system_white
        case 0x8206ee6cu: // pingPong
        case 0x8206eee4u: // EEmissiveTranslucentUVAnimShader
        case 0x8206ef5cu: // EEmissiveTranslucentUVScrollShader
        case 0x8206eff8u: // ESkinnedMultiMatEnvPartialEmissiveScrollShader
        case 0x8206f0acu: // EHairShader
        case 0x8206f13cu: // ETransparencyCharacterShader
        case 0x8206f1acu: // ETransparencyShader
        case 0x8206f20cu: // ESkinMorphShader
        case 0x8206f530u: // EDistortionShader
          return true;
        default: return false;
      }
    case 0x82651978u: return vtable==0x8206d5a0u; // Debug
    case 0x82652420u: return vtable==0x8206d64cu; // ELightConeShader
    case 0x82652b60u: return vtable==0x8206d760u; // Ribbon
    case 0x8265b420u: return vtable==0x82066504u; // Decal
    case 0x82662780u: return vtable==0x82065ec8u; // ECRIMovieShader
    case 0x82665288u: return vtable==0x820664acu; // ELensFlareShader
    case 0x82665500u: return vtable==0x82066544u; // ECollisionShader
    case 0x82668d50u: return vtable==0x8206ebfcu; // TexturedRect
    case 0x82669630u: return vtable==0x8206ecacu; // EScreenRectShader
    case 0x8266a0c0u: return vtable==0x8206ed6cu; // EFontShader
    case 0x8266c668u: return vtable==0x8206f4e8u; // FillRect
    case 0x8266cc28u: return vtable==0x8206f5dcu; // ESkyShader
    case 0x8266d6d0u: return vtable==0x8206f710u; // ERopeShader
    case 0x8266ddd0u: return vtable==0x8206f7ccu; // EFlatShadowShader
    case 0x8266e520u: return vtable==0x8206f8a8u; // ERippleGenShader
    case 0x8266eb88u: return vtable==0x8206f994u; // ESSAOShader
    case 0x8266f198u: return vtable==0x8206fa6cu; // ELaserSightShader
    case 0x8266fef8u: return vtable==0x8206fb2cu; // EGPURainShader
    case 0x82670738u: return vtable==0x8206fce4u; // EGroundFogGlobalShader
    default: return false;
  }
}
// This convenience helper only returns a UNIQUE method owner. For
// shared EoR methods it deliberately returns 0 (ambiguous class).
// Original USA EoR 0x82642A88 dispatches the per-render-item
// virtual method at original class vtable slot +44 (index 11).
// This second source hook retains EXACT shader instance and render
// item pointer for EVERY one of the 52 named shader classes.
// 27 classes share method 0x82642370: vtable identity is required.
// Source guest LR from the real indirect bctrl 0x82642BD4 is
// exactly 0x82642BD8. Never treat a direct unrelated invocation
// as an original EoR source item.
inline constexpr bool ProvenUsaEorRenderItemMethodVtablePair(
    uint32_t method,uint32_t vtable) noexcept {
  switch(method) {
    case 0x8263dcd0u:
      switch(vtable) {
        case 0x82066294u:
        case 0x820662fcu:
          return true;
        default: return false;
      }
    case 0x82642370u:
      switch(vtable) {
        case 0x82065ec8u:
        case 0x82065f20u:
        case 0x82066234u:
        case 0x82066504u:
        case 0x82066544u:
        case 0x8206665cu:
        case 0x820666b4u:
        case 0x8206b550u:
        case 0x8206d5a0u:
        case 0x8206d64cu:
        case 0x8206d760u:
        case 0x8206ebfcu:
        case 0x8206ecacu:
        case 0x8206ed6cu:
        case 0x8206ee6cu:
        case 0x8206eee4u:
        case 0x8206ef5cu:
        case 0x8206eff8u:
        case 0x8206f4e8u:
        case 0x8206f5dcu:
        case 0x8206f710u:
        case 0x8206f7ccu:
        case 0x8206f8a8u:
        case 0x8206f994u:
        case 0x8206fa6cu:
        case 0x8206fb2cu:
        case 0x8206fce4u:
          return true;
        default: return false;
      }
    case 0x82662108u: return vtable==0x82065e78u;
    case 0x82663270u: return vtable==0x82065f84u;
    case 0x82663aa8u: return vtable==0x82066020u;
    case 0x82663ef8u:
      switch(vtable) {
        case 0x82066074u:
        case 0x820660e4u:
          return true;
        default: return false;
      }
    case 0x82664338u:
      switch(vtable) {
        case 0x82066154u:
        case 0x820661c4u:
          return true;
        default: return false;
      }
    case 0x82664630u: return vtable==0x8206636cu;
    case 0x82664ee0u: return vtable==0x820663f4u;
    case 0x82664f88u: return vtable==0x82066450u;
    case 0x82665160u: return vtable==0x820664acu;
    case 0x826656c8u: return vtable==0x8206659cu;
    case 0x82665988u: return vtable==0x820665fcu;
    case 0x82666090u: return vtable==0x82066744u;
    case 0x826664f8u: return vtable==0x820667acu;
    case 0x82666808u: return vtable==0x82066804u;
    case 0x82666c70u: return vtable==0x82066860u;
    case 0x826672d0u: return vtable==0x820668f0u;
    case 0x8266b218u: return vtable==0x8206f0acu;
    case 0x8266b588u:
      switch(vtable) {
        case 0x8206f13cu:
        case 0x8206f1acu:
          return true;
        default: return false;
      }
    case 0x8266b8b8u: return vtable==0x8206f20cu;
    case 0x8266c8d0u: return vtable==0x8206f530u;
    default: return false;
  }
}
inline constexpr bool ProvenUsaEorRenderItemMethodEntry(uint32_t method) noexcept {
  switch(method) {
    case 0x8263dcd0u:
    case 0x82642370u:
    case 0x82662108u:
    case 0x82663270u:
    case 0x82663aa8u:
    case 0x82663ef8u:
    case 0x82664338u:
    case 0x82664630u:
    case 0x82664ee0u:
    case 0x82664f88u:
    case 0x82665160u:
    case 0x826656c8u:
    case 0x82665988u:
    case 0x82666090u:
    case 0x826664f8u:
    case 0x82666808u:
    case 0x82666c70u:
    case 0x826672d0u:
    case 0x8266b218u:
    case 0x8266b588u:
    case 0x8266b8b8u:
    case 0x8266c8d0u:
      return true;
    default: return false;
  }
}
inline constexpr uint32_t ProvenUsaEorShaderVtableForMethod(
    uint32_t method) noexcept {
  switch(method) {
    case 0x82651978u: return 0x8206d5a0u; // Debug
    case 0x82652420u: return 0x8206d64cu; // ELightConeShader
    case 0x82652b60u: return 0x8206d760u; // Ribbon
    case 0x8265b420u: return 0x82066504u; // Decal
    case 0x82662780u: return 0x82065ec8u; // ECRIMovieShader
    case 0x82665288u: return 0x820664acu; // ELensFlareShader
    case 0x82665500u: return 0x82066544u; // ECollisionShader
    case 0x82668d50u: return 0x8206ebfcu; // TexturedRect
    case 0x82669630u: return 0x8206ecacu; // EScreenRectShader
    case 0x8266a0c0u: return 0x8206ed6cu; // EFontShader
    case 0x8266c668u: return 0x8206f4e8u; // FillRect
    case 0x8266cc28u: return 0x8206f5dcu; // ESkyShader
    case 0x8266d6d0u: return 0x8206f710u; // ERopeShader
    case 0x8266ddd0u: return 0x8206f7ccu; // EFlatShadowShader
    case 0x8266e520u: return 0x8206f8a8u; // ERippleGenShader
    case 0x8266eb88u: return 0x8206f994u; // ESSAOShader
    case 0x8266f198u: return 0x8206fa6cu; // ELaserSightShader
    case 0x8266fef8u: return 0x8206fb2cu; // EGPURainShader
    case 0x82670738u: return 0x8206fce4u; // EGroundFogGlobalShader
    default: return 0u;
  }
}
// Read-only original EoR engine invocation captured BEFORE the method
// executes, and bound to any inner XDK Draw on the SAME host PPC thread.
// All source arguments remain uninterpreted until engine ABI is proven.
struct OriginalEorShaderMethodAtDraw {
  uint32_t original_shader_method_guest=0;
  uint32_t original_shader_instance_guest=0;
  uint32_t original_shader_vtable_guest=0;
  std::array<uint32_t,4> source_r4_through_r7{};
  uint8_t nesting_depth=0;
  bool original_shader_method_vtable_verified=false;
  // Only for the actual USA Decal source function 0x8265B420 when its
  // direct bl at 0x8265B538 reaches XDK DrawIndexedVertices.
  // Original PPC r28 points to the per-Draw source item; the original
  // geometry pointer is BE32(item+0x3C). The same original function binds
  // guest VB descriptor (geometry+0x18) and IB (geometry+0x38).
  // These are original ENGINE guest pointers, not model names, host
  // Vulkan IDs, a material effect pass or a guessed surface ordinal.
  uint32_t original_decal_render_item_guest=0;
  uint32_t original_decal_geometry_guest=0;
  bool original_decal_xdk_vb_ib_binding_verified=false;
  // The original Decal source method calls material binder 0x82642C68;
  // the original render item's virtual method slot+48 returns an
  // original source material descriptor at PPC LR=0x82642CB4.
  // The native 0x825F8A50 setter reads descriptor+0 and +8 and then
  // tail-calls the actual render-state binder. This records EXACT
  // guest ownership only, never equates the descriptor to an EoR
  // ShaderEffects effect hash, shader pair, sampler or host PSO.
  uint32_t original_decal_material_descriptor_guest=0;
  uint32_t original_decal_material_context_guest=0;
  uint32_t original_decal_material_word0=0;
  uint32_t original_decal_material_word8=0;
  bool original_decal_item_material_binding_verified=false;
  // Original 0x825F84C0 generic EoR state-slot binder. At source entry
  // r3 is the original material context, r4 is 1-based pass STATE
  // index (the original PDB/ShaderEffects ordinal remains unverified).
  // Original source pass record stride=92 bytes, VS/PS table indexes
  // at pass+84,+85; original source shader handle tables at material
  // +124 (VS) and +136 (PS), eight bytes per handle.
  // Exact original SetVertexShader / SetPixelShader device shadow
  // identities must agree at a subsequent SAME-thread XDK Draw.
  uint32_t original_pass_material_context_guest=0;
  uint32_t original_pass_state_one_based=0;
  uint32_t original_pass_vertex_handle_entry_guest=0;
  uint32_t original_pass_pixel_handle_entry_guest=0;
  uint32_t original_pass_vs_xdk_guest_object=0;
  uint32_t original_pass_ps_xdk_guest_object=0;
  bool original_pass_vs_ps_xdk_binding_verified=false;
  // Source 92-byte state from the EXACT original material pass selector;
  // needed to translate the genuine fixed-function Vulkan PSO later.
  std::array<std::byte,92> original_pass_state_record{};
  bool original_pass_state_record_captured=false;
  // USA 0x825F84C0 reads the original per-pass sampler-state record
  // count from +87, first record BE16 from +80, and the actual
  // material+196 four-byte sampler-state source table. Record byte0
  // &0x7f is the ORIGINAL XDK texture/sampler register. This is a
  // source-proven pass slot MASK, not proof that a guest XDK texture
  // object maps to a particular MODELS/Textures ARC image or fetch.
  uint16_t original_pass_sampler_slot_mask=0;
  bool original_pass_sampler_slots_verified=false;
  // At this exact original XDK Draw, every active pass slot has an
  // observed nonzero original device+12544 texture object pointer.
  // No texture payload SHA/PSO/format/mip identity inferred from that.
  bool original_pass_live_texture_objects_present=false;
  // Original 0x82642A88 invokes the shader instance's OWN virtual
  // model/surface item method (vtable slot+44) via PPC bctrl
  // 0x82642BD4. On that call r3 is the same source shader instance,
  // r4 is the ACTUAL per-render-item guest owner, r5 original
  // rendering context. This is 52 source-proven class mappings across
  // 22 unique original per-item virtual method addresses.
  // This does NOT by itself identify the model archive CRC32, the
  // surface ordinal or render-target pass; no invented model hash.
  uint32_t original_engine_item_method_guest=0;
  uint32_t original_engine_render_item_guest=0;
  uint32_t original_engine_render_item_context_guest=0;
  uint32_t original_engine_render_item_vtable_guest=0;
  // Original dispatch 0x82642B08 calls item vtable+48 and stores the
  // material return in PPC r27 at 0x82642B10. The vtable+44
  // render method receives this immutable r27 on indirect call
  // 0x82642BD4. This is a source item MATERIAL owner pointer, not
  // a ShaderEffects source hash or guaranteed shader stage digest.
  uint32_t original_engine_render_item_material_guest=0;
  bool original_engine_item_material_source_verified=false;
  bool original_engine_item_abi_verified=false;
};
// Reset only the pass observation. The independently verified original
// engine method, item and geometry ownership remain intact. A direct
// XDK Draw can still authenticate its own shader and texture identities.
inline void ClearOriginalShaderPassObservation(OriginalEorShaderMethodAtDraw& scope) noexcept {
  scope.original_pass_material_context_guest=0u;
  scope.original_pass_state_one_based=0u;
  scope.original_pass_vertex_handle_entry_guest=0u;
  scope.original_pass_pixel_handle_entry_guest=0u;
  scope.original_pass_vs_xdk_guest_object=0u;
  scope.original_pass_ps_xdk_guest_object=0u;
  scope.original_pass_vs_ps_xdk_binding_verified=false;
  scope.original_pass_state_record={};
  scope.original_pass_state_record_captured=false;
  scope.original_pass_sampler_slot_mask=0u;
  scope.original_pass_sampler_slots_verified=false;
  scope.original_pass_live_texture_objects_present=false;
}
// BeginVertices returns a writable inline allocation. EndVertices commits it
// without binding a VB, so the old device stream 0 is unrelated.
struct OriginalInlineGlyphBatch {
  uint32_t declaration=0, vertex_count=0;
  std::shared_ptr<const OriginalGuestBufferBytes> payload;
};
// BeginVertices/EndVertices is a general XDK immediate stream mechanism.
// The actual observed EoR wrapper, live declaration, primitive, stride
// and allocation define this geometry independently of shader class.
// Observed wrapper parameters, even when the actual topology cannot
// yet be replayed. The witness alone never authorizes an immediate Draw;
// a RECTLIST must also have its exact original allocation and declaration.
struct OriginalInlineTopologyWitness {
  uint32_t primitive=0,stride=0,vertex_count=0,entry_lr=0;
};
struct OriginalInlineVertexBatch {
  UsaVertexDeclaration declaration;
  uint32_t primitive=0,stride=0,vertex_count=0;
  std::shared_ptr<const OriginalGuestBufferBytes> payload;
  // Only an observed, instruction-authenticated original lens-flare
  // EndVertices wrapper entry establishes the immediate point mode.
  uint32_t original_point_entry_lr=0;
  uint32_t original_line_entry_lr=0;
  uint32_t original_rect_entry_lr=0;
};
// The original wrapper stores the actual primitive, count and stride.
// Require its captured entry LR as well as a complete 3-vertex grouping.
inline constexpr bool IsUsaImmediateRectLayout(uint32_t primitive,uint32_t stride,
    uint32_t count,uint32_t entry_lr) noexcept {
  return primitive==kOriginalRectList && count>=3u && count<=65535u &&
      count%3u==0u && stride && stride<=192u && stride%4u==0u &&
      entry_lr>=0x82000000u && entry_lr<0x84000000u && !(entry_lr&3u);
}
inline constexpr uint32_t kUsaLensFlareEndEntryLr=0x826653d0u;
inline constexpr uint32_t kUsaDebugEndEntryLr=0x82651964u;
inline constexpr bool IsUsaDebugLineLayout(uint32_t primitive,uint32_t stride,
    uint32_t count,uint32_t entry_lr) noexcept {
  return stride==12u && entry_lr==kUsaDebugEndEntryLr &&
      OriginalLineListIndexCount(primitive,count).has_value();
}
inline constexpr bool IsUsaLensFlarePointLayout(uint32_t primitive,
    uint32_t stride,uint32_t count,uint32_t entry_lr) noexcept {
  return primitive==1u && stride==48u && count==1u &&
      entry_lr==kUsaLensFlareEndEntryLr;
}
// These are original engine geometry wrappers, not a guessed direct
// BL caller: both wrappers tail-branch into the original XDK method.
// The retained LR therefore identifies their own source call site.
struct OriginalGeometryWrapperOwner {
  uint32_t geometry=0,engine=0,device=0,vertex=0,index=0,declaration=0;
  bool screen_quad=false;
  bool point_list=false;
  uint32_t element_count=0;
  uint32_t vertex_stride=0;
};
struct RawDraw {
  Kind kind{};
  uint32_t function = 0, lr = 0;
  std::array<uint32_t, 8> gpr{}; // r3..r10 from original USA PPC call.
  // Preserve the raw PPC r11 register for DrawIndexedVerticesUP analysis.
  // Its semantic role (including any stride interpretation) remains unproven.
  uint32_t source_r11=0;
  // Read BEFORE the guest Draw mutates the XDK device shadow state.
  // A missing snapshot is not a verified camera or constant ABI.
  std::optional<OriginalVsMatrices> observed_vs_matrices{};
  // Optional immutable full 256*float4 VS and PS banks. A shared pointer
  // avoids copying 8 KiB of guest data during mailbox/frame handoff.
  // Required for arbitrary original lighting/material constants, separate
  // from the c7..c25 camera/transform reflection.
  std::shared_ptr<const OriginalShaderRegisters> observed_shader_constants{};
  std::shared_ptr<const OriginalGuestBufferBytes> source_vb0{};
  std::shared_ptr<const OriginalGuestBufferBytes> source_ib{};
  // The original 6534 XDK device can bind 16 independent vertex-stream
  // objects. Capture actual bytes at every USED slot during opt-in direct
  // EoR Vulkan replay; do not mistake VB0 for the other vertex attributes.
  // Slot 0 aliases source_vb0 for historical source mesh verification.
  std::array<std::shared_ptr<const OriginalGuestBufferBytes>,16>
      source_vertex_streams{};
  // Source-proven original shader virtual-method scope, if the actual
  // source Draw occurred before the corresponding engine method returned.
  // This is NOT a fabricated VerifiedXdkResourceWitness.
  std::optional<OriginalEorShaderMethodAtDraw> original_engine_shader_method{};
  // Runtime content-addressed shader source identity from SAME Draw's
  // device stage objects, using their inline USA ShaderContainer headers.
  std::optional<aot::OriginalLiveXdkShaderHeaderWitness>
      observed_live_vertex_shader_header{};
  std::optional<aot::OriginalLiveXdkShaderHeaderWitness>
      observed_live_pixel_shader_header{};
  // Determined from TWO original live stage headers and the private
  // HEORMAT2 reverse VS/PS catalog at this exact PPC Draw, never inferred
  // from an unrelated shader class or adjacent EoR archive record.
  std::optional<aot::OriginalEffectPass> observed_live_eor_effect_pass{};
  std::array<uint32_t,16> original_pixel_texture_keys{};
  // Captured actual ERTexture identity at this Draw, including bindings
  // outside a material scope. A bare archive hash cannot authorize it.
  OriginalTextureOwners original_pixel_texture_owners{};
  // Source parameter+4 raw wrappers for null-asset entries. These are not
  // archive hashes; they authorize runtime byte capture only after wrapper+24
  // is rechecked against the same Draw's live XDK sampler object.
  xdk::OriginalRawTextureWrappers original_pixel_texture_raw_wrappers{};
  std::optional<OriginalInlineGlyphBatch> inline_glyphs{};
  // Pixel fetch constant s0, copied at the same Font_Main Draw as its atlas.
  std::optional<std::array<uint32_t,6>> original_font_fetch{};
  bool captured_vertex_bindings=false;
  std::array<std::optional<UsaVertexStreamBinding>,16> vertex_bindings{};
  std::optional<UsaIndexBufferBinding> index_binding{};
  std::optional<UsaVertexDeclaration> vertex_declaration{};
  std::optional<OriginalGeometryWrapperOwner> original_geometry_wrapper{};
  OriginalPixelStageKind original_pixel_stage=OriginalPixelStageKind::Unknown;
  std::array<OriginalTextureOwner,4> original_vertex_texture_owners{};
  // Non-owning static reason from the inline capture function. Never
  // retain an exception pointer, a guest address or a transient string.
  const char* inline_capture_failure=nullptr;
  std::optional<OriginalInlineVertexBatch> inline_vertices{};
  std::optional<OriginalInlineTopologyWitness> inline_topology_witness{};
  std::array<std::shared_ptr<const RuntimePixelImage>,16> original_runtime_pixel_images{};
  // These software pointers were null at capture; replay recovered the
  // exact still-programmed fetch owner via the source SetTexture witness.
  uint16_t original_retained_pixel_texture_mask=0;
};
inline bool HasCapturedRuntimePixelImage(const RawDraw& draw,uint32_t slot) noexcept {
  if(slot>=16u || !draw.observed_vs_matrices || !draw.observed_shader_constants ||
     !(draw.observed_shader_constants->valid_pixel_fetch&(1u<<slot)) ||
     draw.original_pixel_texture_keys[slot] || draw.original_pixel_texture_owners[slot].asset)return false;
  const auto& image=draw.original_runtime_pixel_images[slot];
  return image && MatchesRuntimePixelImage(*image,
      draw.observed_vs_matrices->original_texture_guest_objects[slot],
      draw.observed_shader_constants->pixel_fetch[slot]);
}
// This classification is not itself a GPU submission authorization.
inline bool IsVerifiedVertexOnlyDraw(const RawDraw& draw) noexcept {
  return IsOriginalVertexOnlyStage(draw.original_pixel_stage) &&
      draw.observed_vs_matrices && draw.observed_live_vertex_shader_header &&
      draw.observed_vs_matrices->original_vs_guest_object &&
      !draw.observed_live_pixel_shader_header && !draw.observed_live_eor_effect_pass &&
      !draw.observed_vs_matrices->original_ps_guest_object &&
      (draw.original_pixel_stage!=OriginalPixelStageKind::VertexOnlyDepthStencil ||
       draw.observed_vs_matrices->original_depth_guest_object);
}
// The capture gate precedes the heavy register snapshot. Replay rechecks
// the immutable original registers before binding the native pipeline.
inline bool MatchesOriginalVertexOnlyFixedState(const RawDraw& draw) noexcept {
  if(!IsVerifiedVertexOnlyDraw(draw) || !draw.observed_shader_constants ||
     !draw.observed_shader_constants->fixed_graphics_state)return false;
  const auto& live=*draw.observed_vs_matrices;
  const auto& fixed=*draw.observed_shader_constants->fixed_graphics_state;
  if(!live.original_guest_device || live.original_guest_device!=draw.gpr[0] ||
     fixed.original_guest_device!=live.original_guest_device)return false;
  const auto mask=fixed.ReadOriginalXenosRegister(0x2104u);
  const auto depth=fixed.ReadOriginalXenosRegister(0x2200u);
  const auto color=fixed.ReadOriginalXenosRegister(0x2202u);
  return mask && depth && color &&
      ClassifyOriginalPixelStage(live.original_vs_guest_object,live.original_ps_guest_object,
          live.original_depth_guest_object,*mask,*depth,*color)==draw.original_pixel_stage;
}
// A bound PS can perform discard/alpha test/depth output without any
// color attachment. Never replace it with a vertex-only pipeline.
// Admit only the exact captured VS/PS effect and D24S8. RB_COLOR_MASK is
// per-slot: nonzero bits for unbound upper RT slots are inert, so the
// independently captured empty attachment array is the relevant proof.
inline bool MatchesOriginalDetachedDepthDraw(const RawDraw& draw) noexcept {
  if(!draw.observed_vs_matrices || !draw.observed_shader_constants ||
     !draw.observed_shader_constants->fixed_graphics_state)return false;
  const auto& live=*draw.observed_vs_matrices;
  const auto& fixed=*draw.observed_shader_constants->fixed_graphics_state;
  if(!HasOriginalDepthOnlyFramebuffer(live) ||
     live.original_guest_device!=draw.gpr[0] ||
     fixed.original_guest_device!=live.original_guest_device)return false;
  if(!live.original_ps_guest_object)return MatchesOriginalVertexOnlyFixedState(draw);
  if(draw.original_pixel_stage!=OriginalPixelStageKind::BoundProgram ||
     !draw.observed_live_vertex_shader_header || !draw.observed_live_pixel_shader_header ||
     !draw.observed_live_eor_effect_pass)return false;
  const auto mask=fixed.ReadOriginalXenosRegister(0x2104u);
  const auto depth=fixed.ReadOriginalXenosRegister(0x2200u);
  const auto encoding=fixed.ReadOriginalXenosRegister(0x2002u);
  return mask && depth && (*depth&3u) &&
         encoding && !(*encoding&(1u<<16u));
}
inline bool HasOriginalDrawProgram(const RawDraw& draw) noexcept {
  return draw.observed_live_vertex_shader_header &&
      ((draw.observed_live_pixel_shader_header && draw.observed_live_eor_effect_pass) ||
       IsVerifiedVertexOnlyDraw(draw));
}
// Original USA Decal direct XDK call is at guest 0x8265B538.
// An engine render-item->geometry witness, if present, must match the
// SAME live original PPC Draw device's bound VB/IB guest object identity.
// Absent/partial evidence NEVER becomes a geometry authority.
inline bool ValidOriginalDecalGeometryBinding(const RawDraw& call) noexcept {
  if(!call.original_engine_shader_method)return true;
  const auto& owner=*call.original_engine_shader_method;
  if(!owner.original_decal_xdk_vb_ib_binding_verified)
    return owner.original_decal_render_item_guest==0 &&
           owner.original_decal_geometry_guest==0;
  if(owner.original_shader_method_guest!=0x8265B420u ||
     owner.original_shader_vtable_guest!=0x82066504u ||
     !owner.original_shader_method_vtable_verified ||
     call.kind!=Kind::DrawIndexedVertices ||
     call.function!=0x8288E318u || call.lr!=0x8265B53Cu ||
     !owner.original_decal_render_item_guest ||
     !owner.original_decal_geometry_guest ||
     owner.original_decal_geometry_guest>UINT32_MAX-0x38u ||
     !call.observed_vs_matrices)
    return false;
  const auto& gpu=*call.observed_vs_matrices;
  return gpu.original_guest_device==call.gpr[0] &&
         gpu.original_vertex_buffer_guest_objects[0]==
             owner.original_decal_geometry_guest+0x18u &&
         gpu.original_index_buffer_guest_object==
             owner.original_decal_geometry_guest+0x38u;
}
// Original Decal item->material binder is independent of VB/IB geometry.
// It can only certify source pointer identity (source shader this+48,
// virtual item method slot+48 return, native 0x825F8A50 r4 descriptor),
// never infer a ShaderEffects effect hash or pixel/vertex shader pair.
inline bool ValidOriginalDecalItemMaterialBinding(
    const RawDraw& call) noexcept {
  if(!call.original_engine_shader_method)return true;
  const auto& owner=*call.original_engine_shader_method;
  if(!owner.original_decal_item_material_binding_verified)
    return !owner.original_decal_material_descriptor_guest &&
           !owner.original_decal_material_context_guest &&
           !owner.original_decal_material_word0 &&
           !owner.original_decal_material_word8;
  return owner.original_shader_method_guest==0x8265B420u &&
         owner.original_shader_vtable_guest==0x82066504u &&
         owner.original_shader_method_vtable_verified &&
         call.kind==Kind::DrawIndexedVertices &&
         call.lr==0x8265B53Cu &&
         owner.original_decal_xdk_vb_ib_binding_verified &&
         owner.original_decal_render_item_guest &&
         owner.original_decal_geometry_guest &&
         owner.original_decal_material_descriptor_guest &&
         owner.original_decal_material_context_guest;
}
// Original 0x82642A88 virtual dispatch +44 is the genuine EoR
// per-model/surface item renderer, executed with guest r3=this shader,
// r4=render item and r5=source rendering context. The XDK Draw beneath
// it retains the exact guest pointer to its owner. If absent, no
// independent model hash or surface ordinal can be invented.
inline bool ValidOriginalEorSourceRenderItem(
    const RawDraw& call) noexcept {
  if(!call.original_engine_shader_method)return true;
  const auto& source=*call.original_engine_shader_method;
  if(!source.original_engine_item_abi_verified)
    return source.original_engine_item_method_guest==0u &&
           source.original_engine_render_item_guest==0u &&
           source.original_engine_render_item_context_guest==0u &&
           source.original_engine_render_item_vtable_guest==0u &&
           source.original_engine_render_item_material_guest==0u &&
           !source.original_engine_item_material_source_verified;
  return source.original_shader_method_vtable_verified &&
         source.original_shader_instance_guest!=0u &&
         source.original_engine_render_item_guest!=0u &&
         source.original_engine_render_item_vtable_guest>=0x82000000u &&
         source.original_engine_render_item_vtable_guest<=0x821B1FCCu &&
         (source.original_engine_item_material_source_verified ?
          source.original_engine_render_item_material_guest!=0u :
          source.original_engine_render_item_material_guest==0u) &&
         ProvenUsaEorRenderItemMethodVtablePair(
             source.original_engine_item_method_guest,
             source.original_shader_vtable_guest);
}
// Exact original source EoR state slot → two shader handles → XDK Draw.
// This verifies guest source program object identities, not the original
// ShaderEffects SHA/VS/PS microcode or its source PDB authored ordinal.
// Only the actual XDK Draw's live device shadow may set verified=true.
inline bool ValidOriginalShaderPassStageBinding(
    const RawDraw& call) noexcept {
  if(!call.original_engine_shader_method)return true;
  const auto& owner=*call.original_engine_shader_method;
  if(!owner.original_pass_material_context_guest)
    return owner.original_pass_state_one_based==0u &&
           owner.original_pass_vertex_handle_entry_guest==0u &&
           owner.original_pass_pixel_handle_entry_guest==0u &&
           owner.original_pass_vs_xdk_guest_object==0u &&
           owner.original_pass_ps_xdk_guest_object==0u &&
           !owner.original_pass_vs_ps_xdk_binding_verified;
  if(!owner.original_shader_method_vtable_verified ||
     !ProvenUsaEorShaderMethodVtablePair(
         owner.original_shader_method_guest,
         owner.original_shader_vtable_guest) ||
     !owner.original_pass_state_one_based ||
     !owner.original_pass_vertex_handle_entry_guest ||
     !owner.original_pass_pixel_handle_entry_guest ||
     !owner.original_pass_vs_xdk_guest_object ||
     !owner.original_pass_ps_xdk_guest_object ||
     !owner.original_pass_vs_ps_xdk_binding_verified ||
     !call.observed_vs_matrices)
    return false;
  const auto& live=*call.observed_vs_matrices;
  return live.original_guest_device==call.gpr[0] &&
         live.original_vs_guest_object==owner.original_pass_vs_xdk_guest_object &&
         live.original_ps_guest_object==owner.original_pass_ps_xdk_guest_object;
}
// Per-pass XDK sampler STATE register writes are source-verified from the
// original EoR source program's +87 count/+80 first index and material
// +196 table. Shader sampling all *active textures* is not established:
// a slot in the state table proves a stage sampler *state operation*,
// not which ShaderEffects fetch/pixel program reads that texture.
inline bool ValidOriginalShaderPassSamplerStateAtDraw(
    const RawDraw& call) noexcept {
  if(!call.original_engine_shader_method)return true;
  const auto& owner=*call.original_engine_shader_method;
  if(!owner.original_pass_sampler_slots_verified)
    return owner.original_pass_sampler_slot_mask==0u &&
           !owner.original_pass_live_texture_objects_present;
  if(!ValidOriginalShaderPassStageBinding(call))return false;
  if(owner.original_pass_live_texture_objects_present) {
    if(!call.observed_vs_matrices)return false;
    for(uint32_t slot=0;slot<16u;++slot) {
      if((owner.original_pass_sampler_slot_mask&
          (uint16_t(1u)<<slot)) &&
         !call.observed_vs_matrices->original_texture_guest_objects[slot])
        return false;
    }
  }
  // True presence requires the EXACT live original device state,
  // but false presence is not promoted to a GPU texture proof.
  return true;
}
// State-table writes are not shader reads. For inherited sampler state,
// require independently captured original shader use and live fetch data.
// Keep the aggregate state-write observation unchanged for provenance.
// The native scalar binder still verifies every sampled slot, exact
// shader identity, CTAB, reflection, and texture/Resolve ownership.
inline bool HasOriginalLiveSampledPixelSlots(const RawDraw& call,uint16_t sampled) noexcept {
  if(!call.original_engine_shader_method || !call.observed_vs_matrices ||
     !ValidOriginalShaderPassStageBinding(call) ||
     !ValidOriginalShaderPassSamplerStateAtDraw(call))return false;
  const auto& method=*call.original_engine_shader_method;
  if(!method.original_pass_vs_ps_xdk_binding_verified ||
     !method.original_pass_sampler_slots_verified)return false;
  const auto& pixel=call.observed_live_pixel_shader_header;
  const uint16_t actual_sampled=pixel && pixel->pixel_sampling?
      pixel->pixel_sampling->sampled_slots:0u;
  const uint16_t valid_fetch=call.observed_shader_constants?
      call.observed_shader_constants->valid_pixel_fetch:0u;
  return OriginalSampledPixelBindingsPresent(sampled,method.original_pass_sampler_slot_mask,
      actual_sampled,valid_fetch,call.observed_vs_matrices->original_texture_guest_objects);
}
// The original geometry wrapper source code is fingerprinted separately
// by the live bridge. This routine independently checks the current
// callee-saved register owners and hardware device bindings. The actual
// vertex declaration, buffers, shaders and texture proof are still
// required for a native submission.
// Verify an engine-entry snapshot against the transitional Draw observer.
inline std::optional<OriginalGeometryWrapperOwner> ValidateEngineGeometrySubmission(
    const RawDraw& call,const native::EngineGeometrySubmission& prepared) noexcept {
  if(!call.observed_vs_matrices || !prepared.geometry || !prepared.engine ||
     !prepared.device || !prepared.vertex || !prepared.declaration || !prepared.count)return {};
  const bool quad=prepared.kind==native::EngineGeometryKind::ScreenStrip;
  const bool points=prepared.kind==native::EngineGeometryKind::Points;
  if(quad || points) {
    if(call.function!=0x8288DF30u || call.kind!=Kind::DrawVertices ||
       call.lr!=(quad?0x8268BFE4u:0x82667718u) || prepared.index ||
       (quad && prepared.count!=4u))return {};
  } else if(prepared.kind!=native::EngineGeometryKind::IndexedTriangles ||
            call.function!=0x8288E318u || call.lr!=0x826676A8u ||
            call.kind!=Kind::DrawIndexedVertices || !prepared.index ||
            prepared.count%3u || prepared.count>INT32_MAX)return {};
  const auto& live=*call.observed_vs_matrices;
  // Transitional XDK observation verifies the independent engine geometry
  // contract. It does not derive its fields from hardware register state.
  if(prepared.device!=call.gpr[0] ||
     live.original_guest_device!=prepared.device ||
     prepared.declaration!=live.original_vertex_declaration_guest_object ||
     prepared.vertex!=live.original_vertex_buffer_guest_objects[0])return {};
  if(quad || points) {
    if(call.gpr[1]!=(quad?6u:1u) || call.gpr[2]!=0u ||
       call.gpr[3]!=prepared.count)return {};
  } else {
    if(call.gpr[1]!=4u || call.gpr[2] || call.gpr[3] ||
       call.gpr[4]!=prepared.count ||
       prepared.index!=live.original_index_buffer_guest_object)return {};
  }
  return OriginalGeometryWrapperOwner{prepared.geometry,prepared.engine,
      prepared.device,prepared.vertex,prepared.index,prepared.declaration,
      quad,points,prepared.count,prepared.vertex_stride};
}
// This authorization is deliberately narrower than "an indexed Draw".
// It is valid only after the original engine geometry wrapper has been
// re-read after its setters and matched against THIS Draw's live XDK device,
// declaration, VB0 and IB. It permits byte capture of a currently sampled
// XDK texture when an optional shader/material parent is absent; it does
// not derive an archive hash or a material owner.
inline bool HasVerifiedOriginalEngineIndexedGeometry(const RawDraw& call) noexcept {
  if(call.kind!=Kind::DrawIndexedVertices ||
     call.function!=0x8288E318u || call.lr!=0x826676A8u ||
     !call.original_geometry_wrapper || !call.observed_vs_matrices ||
     !call.observed_shader_constants)
    return false;
  const auto& geometry=*call.original_geometry_wrapper;
  const auto& live=*call.observed_vs_matrices;
  return geometry.geometry && geometry.engine && geometry.device &&
      geometry.vertex && geometry.index && geometry.declaration &&
      !geometry.screen_quad && !geometry.point_list &&
      geometry.element_count && geometry.element_count%3u==0u &&
      geometry.element_count<=INT32_MAX &&
      geometry.vertex_stride && geometry.vertex_stride<=1020u &&
      geometry.vertex_stride%4u==0u &&
      geometry.device==call.gpr[0] &&
      live.original_guest_device==geometry.device &&
      live.original_vertex_declaration_guest_object==geometry.declaration &&
      live.original_vertex_buffer_guest_objects[0]==geometry.vertex &&
      live.original_index_buffer_guest_object==geometry.index &&
      call.gpr[1]==4u && call.gpr[2]==0u && call.gpr[3]==0u &&
      call.gpr[4]==geometry.element_count;
}
inline std::optional<OriginalGeometryWrapperOwner> ReadOriginalGeometryWrapperOwner(
    const RawDraw& call,uint32_t r30,uint32_t r31,ReadGuestBytes read,void* user) noexcept {
  if(!read || !r30 || !r31 || !call.observed_vs_matrices)return {};
  const bool quad=call.function==0x8288DF30u && call.lr==0x8268BFE4u &&
                  call.kind==Kind::DrawVertices;
  const bool indexed=call.function==0x8288E318u && call.lr==0x826676A8u &&
                     call.kind==Kind::DrawIndexedVertices;
  const bool points=call.function==0x8288DF30u && call.lr==0x82667718u &&
                    call.kind==Kind::DrawVertices;
  if(!quad && !indexed && !points)return {};
  const uint32_t geometry=quad?r30:r31,engine=quad?r31:r30;
  const auto word=[&](uint32_t address)->std::optional<uint32_t>{
    std::array<std::byte,4> bytes{};
    if(!read(user,address,bytes.data(),bytes.size()))return {};
    return MaterialWord(bytes.data());
  };
  const auto prepared=native::PrepareEngineGeometrySubmission(
      quad?native::EngineGeometryKind::ScreenStrip:
           points?native::EngineGeometryKind::Points:
                  native::EngineGeometryKind::IndexedTriangles,geometry,engine,word);
  if(!prepared)return {};
  return ValidateEngineGeometrySubmission(call,*prepared);
}

inline bool OriginalGeometryWrapperHasValidParent(const RawDraw& call) noexcept {
  if(!call.original_engine_shader_method)return true;
  const auto& owner=*call.original_engine_shader_method;
  return owner.original_shader_method_vtable_verified &&
      owner.original_shader_instance_guest && owner.original_shader_vtable_guest &&
      owner.nesting_depth && owner.nesting_depth<=16u &&
      ProvenUsaEorShaderMethodVtablePair(owner.original_shader_method_guest,
                                          owner.original_shader_vtable_guest) &&
      ValidOriginalEorSourceRenderItem(call) &&
      ValidOriginalDecalGeometryBinding(call) &&
      ValidOriginalDecalItemMaterialBinding(call) &&
      ValidOriginalShaderPassStageBinding(call) &&
      ValidOriginalShaderPassSamplerStateAtDraw(call);
}
// Verified USA XDK 2.0.6534 method ABI from the original wrapper:
// DrawIndexedVertices(dev, prim, baseVertex, startIndex, indexCount).
// The primitive enum and guest buffer ownership remain real game state,
// NOT host Vulkan layout or model identity.
struct IndexedXdkCall {
  uint32_t xdk_function=0, caller_lr=0, guest_device=0;
  uint32_t primitive=0, first_index=0, index_count=0;
  int32_t base_vertex=0;
};
std::optional<IndexedXdkCall> DecodeOriginalIndexedXdkCall(const RawDraw& call);
// Verified XDK 6534 DrawVertices(dev, prim, startVertex, vertexCount).
// No UP/inline draw is inferred, and triangle-list topology must be
// independently matched to real source model/index data.
struct VerticesXdkCall {
  uint32_t xdk_function=0, caller_lr=0, guest_device=0;
  uint32_t primitive=0, start_vertex=0, vertex_count=0;
};
std::optional<VerticesXdkCall> DecodeOriginalVerticesXdkCall(const RawDraw& call);
// Recover the actual source instance from a verified Font wrapper/stack.
// Material and stage provenance must still be established by the caller.
std::optional<uint32_t> ReadUsaInlineFontOwner(
    const RawDraw& call,uint32_t wrapper,uint32_t sp,uint32_t wrapper_entry_lr,
    ReadGuestBytes read,void* state,bool observed_wrapper_entry=false);
// Keep the owner and the actual wrapper/stack evidence together. A stale
// entry-hook argument must not suppress a separately authenticated live
// stack route or select different bytes later in the same Draw.
struct UsaInlineFontWitness {
  uint32_t instance=0,wrapper=0,stack=0,entry_lr=0;
};
inline std::optional<UsaInlineFontWitness> ResolveUsaInlineFontWitness(
    const RawDraw& call,uint32_t entry_wrapper,uint32_t entry_stack,
    uint32_t entry_lr,uint32_t live_wrapper,uint32_t live_stack,
    ReadGuestBytes read,void* state) {
  if(entry_wrapper) {
    const uint32_t stack=entry_stack>=96u && live_stack==entry_stack-96u?
        live_stack:0u;
    // Only the observed wrapper hook argument can use the independently
    // authenticated inner BL when the outer LR is host-local in AOT.
    if(auto instance=ReadUsaInlineFontOwner(call,entry_wrapper,stack,entry_lr,
                                           read,state,true))
      return UsaInlineFontWitness{*instance,entry_wrapper,stack,entry_lr};
  }
  if(auto instance=ReadUsaInlineFontOwner(call,live_wrapper,live_stack,0u,read,state))
    return UsaInlineFontWitness{*instance,live_wrapper,live_stack,0u};
  return {};
}
std::optional<OriginalInlineGlyphBatch> CaptureUsaInlineGlyphs(
    const RawDraw& call,uint32_t wrapper,uint32_t wrapper_sp,
    ReadGuestBytes reader,void* state,OriginalGuestBufferSnapshots& buffers,
    const char** failure=nullptr,uint32_t observed_wrapper_entry_lr=0);
std::optional<std::array<uint32_t,6>> CaptureUsaFontFetch(
    uint32_t device, ReadGuestBytes read,void* state);
// A source-authenticated Font_Main program can own real vertex bytes
// even before its texture descriptors have been recovered. Do not couple
// acquisition of the transient allocation to later GPU material admission.
// At wrapper entry the live shader binding has been read, but the
// effect identity and final per-Draw verification flags are not populated
// yet. Keep a TLS parent only if it describes the actual Font_Main method
// and the live stage pair. A stale outer scope must not block recovery
// from the independently authenticated original inline wrapper.
// The entered original EFont method proves its instance independently of
// its material state. Use this only to recover the geometry owner, never
// to admit a Draw or to infer a sampler/shader pair.
inline bool IsCurrentUsaInlineFontMethodScope(const RawDraw& draw,
    const OriginalEorShaderMethodAtDraw* owner) noexcept {
  const auto& live=draw.observed_vs_matrices;
  return draw.kind==Kind::EndVertices && draw.function==0x8288D8F8u &&
      draw.lr==0x82676344u && owner && live && draw.gpr[0] &&
      live->original_guest_device==draw.gpr[0] &&
      owner->original_shader_method_guest==0x8266A0C0u &&
      owner->original_shader_vtable_guest==0x8206ED6Cu &&
      owner->original_shader_method_vtable_verified &&
      owner->original_shader_instance_guest && owner->nesting_depth &&
      owner->nesting_depth<=16u &&
      live->original_vs_guest_object && live->original_ps_guest_object;
}
inline bool HasCurrentUsaInlineFontMethodScope(const RawDraw& draw) noexcept {
  return IsCurrentUsaInlineFontMethodScope(draw,draw.original_engine_shader_method?
      &*draw.original_engine_shader_method:nullptr);
}
// The wrapper or independent declaration/allocation witness has already
// identified the actual instance. Its nearest active method can be below
// an unrelated nested shader. Never substitute another instance merely
// because its material happens to use the same VS/PS pair.
inline const OriginalEorShaderMethodAtDraw* FindUsaInlineFontMethodScope(
    const RawDraw& draw,uint32_t instance,
    std::span<const OriginalEorShaderMethodAtDraw> active_scopes) noexcept {
  if(!instance || active_scopes.size()>16u)return nullptr;
  const auto matches=[&](const OriginalEorShaderMethodAtDraw* owner) {
    return IsCurrentUsaInlineFontMethodScope(draw,owner) &&
           owner->original_shader_instance_guest==instance;
  };
  if(draw.original_engine_shader_method &&
     matches(&*draw.original_engine_shader_method))
    return &*draw.original_engine_shader_method;
  for(auto it=active_scopes.rbegin();it!=active_scopes.rend();++it)
    if(matches(&*it))return &*it;
  return nullptr;
}
inline bool HasCurrentUsaInlineFontScope(const RawDraw& draw) noexcept {
  if(!HasCurrentUsaInlineFontMethodScope(draw))return false;
  const auto& owner=*draw.original_engine_shader_method;
  const auto& live=*draw.observed_vs_matrices;
  return owner.original_pass_material_context_guest &&
      owner.original_pass_state_one_based &&
      owner.original_pass_sampler_slots_verified &&
      (owner.original_pass_sampler_slot_mask&1u) &&
      owner.original_pass_vs_xdk_guest_object==live.original_vs_guest_object &&
      owner.original_pass_ps_xdk_guest_object==live.original_ps_guest_object;
}
// An original pass setter can select another state in the SAME live EFont
// material while retaining the same bound VS/PS. The stage pair alone does
// not prove the old sampler/alpha state still applies to this glyph batch.
// The live instance's +48 pointer is authenticated separately from the
// last observed setter. A reused EFont object can change material context
// without changing its XDK shader pair. An unrelated setter is not proof.
// Recover the live font instance even when the compiled wrapper register is host-local.
// Requires a verified current method, real declaration and exact call evidence.
std::optional<UsaInlineFontWitness> RecoverUsaInlineFontScopeWitness(
    const RawDraw& draw,uint32_t live_stack,ReadGuestBytes read,void* state,
    bool reauthenticate_live_pass=false);
// The exact EFont EndVertices call can occur under another authenticated
// shader scope. Recover a uniquely evidenced font ancestor, not simply
// the topmost TLS entry or a shader with a similar name.
struct UsaInlineFontAncestorWitness {
  UsaInlineFontWitness geometry;
  OriginalEorShaderMethodAtDraw owner;
};
std::optional<UsaInlineFontAncestorWitness> RecoverUsaInlineFontAncestorWitness(
    const RawDraw& draw,uint32_t live_stack,
    std::span<const OriginalEorShaderMethodAtDraw> active_scopes,
    ReadGuestBytes read,void* state);
// An actual wrapper-entry observation can contradict the ancestor route.
// An unproved AOT nonvolatile register is not an entry observation.
std::optional<UsaInlineFontAncestorWitness> RecoverUsaInlineFontAncestorWithoutEntry(
    const RawDraw& draw,uint32_t live_stack,uint32_t entry_wrapper,uint32_t entry_lr,
    std::span<const OriginalEorShaderMethodAtDraw> active_scopes,
    ReadGuestBytes read,void* state);
inline bool UsaInlineFontMaterialContextChanged(const RawDraw& draw,
    uint32_t recovered_instance,uint32_t live_context) noexcept {
  if(!HasCurrentUsaInlineFontScope(draw))return false;
  const auto& owner=*draw.original_engine_shader_method;
  return recovered_instance==owner.original_shader_instance_guest &&
      live_context!=owner.original_pass_material_context_guest;
}
inline bool NeedsUsaInlineFontPassRefresh(const RawDraw& draw,
    uint32_t recovered_instance,uint32_t observed_context,
    uint32_t observed_state) noexcept {
  if(!HasCurrentUsaInlineFontScope(draw))return false;
  const auto& owner=*draw.original_engine_shader_method;
  return recovered_instance==owner.original_shader_instance_guest &&
      observed_context==owner.original_pass_material_context_guest &&
      observed_state && observed_state!=owner.original_pass_state_one_based;
}
// Select only a state observed for the current live material. The caller
// must re-read its full source record and validate both XDK shader objects.
inline std::optional<uint32_t> SelectUsaInlineFontPassState(
    const RawDraw& draw,uint32_t instance,uint32_t context,
    uint32_t last_state,bool last_matches) noexcept {
  if(!instance || !context)return {};
  if(last_matches)
    return last_state && last_state<=512u?std::optional<uint32_t>{last_state}:std::nullopt;
  // A previously observed exact state index is enough to request a
  // fresh read, not to authorize a Draw. Requiring its sampler snapshot
  // to be complete here prevents that read from repairing missing data.
  if(!HasCurrentUsaInlineFontMethodScope(draw))return {};
  const auto& owner=*draw.original_engine_shader_method;
  const auto& live=*draw.observed_vs_matrices;
  if(owner.original_shader_instance_guest!=instance ||
     owner.original_pass_material_context_guest!=context ||
     !owner.original_pass_state_one_based ||
     owner.original_pass_state_one_based>512u ||
     !owner.original_pass_state_record_captured ||
     (owner.original_pass_vs_xdk_guest_object &&
      owner.original_pass_vs_xdk_guest_object!=live.original_vs_guest_object) ||
     (owner.original_pass_ps_xdk_guest_object &&
      owner.original_pass_ps_xdk_guest_object!=live.original_ps_guest_object))return {};
  return owner.original_pass_state_one_based;
}
inline bool HasUsaFontStage(const RawDraw& draw) noexcept {
  const auto& parent=draw.original_engine_shader_method;
  const auto& live=draw.observed_vs_matrices;
  const auto& pass=draw.observed_live_eor_effect_pass;
  return parent && live && pass && draw.gpr[0] &&
      live->original_guest_device==draw.gpr[0] &&
      pass->effect_hash==ui::kOriginalFontMainEffectHash &&
      pass->pass_index==ui::kOriginalFontMainPassIndex &&
      parent->original_shader_method_guest==0x8266A0C0u &&
      parent->original_shader_vtable_guest==0x8206ED6Cu &&
      parent->original_shader_method_vtable_verified &&
      parent->original_shader_instance_guest &&
      parent->nesting_depth && parent->nesting_depth<=16u &&
      parent->original_pass_vs_ps_xdk_binding_verified &&
      parent->original_pass_vs_xdk_guest_object &&
      parent->original_pass_ps_xdk_guest_object &&
      live->original_vs_guest_object==parent->original_pass_vs_xdk_guest_object &&
      live->original_ps_guest_object==parent->original_pass_ps_xdk_guest_object;
}
// Source-proven Font_Main samples BaseMap s0. The original material
// state table can contain operations on other slots; their presence is
// not evidence that the Font_Main bytecode samples additional images.
// The aggregate live-texture flag covers ALL state-table slots, not just
// sampled s0. Keep that flag unchanged for generic provenance validation.
// Font admission independently checks the actual s0 object and exact pair.
inline bool HasUsaFontStageAndSampler(const RawDraw& draw) noexcept {
  if(!HasUsaFontStage(draw))return false;
  const auto& parent=*draw.original_engine_shader_method;
  const auto& live=*draw.observed_vs_matrices;
  return parent.original_pass_sampler_slots_verified &&
      (parent.original_pass_sampler_slot_mask&1u) &&
      live.original_texture_guest_objects[0];
}
inline bool RecoverUsaFontAtlasOwner(RawDraw& draw,const OriginalTextureOwnerCache& owners,
    ReadGuestBytes read,void* state) noexcept {
  if(!HasUsaFontStageAndSampler(draw))return false;
  if(draw.original_pixel_texture_keys[0])return true; // keep current direct source evidence
  const auto bound=draw.observed_vs_matrices->original_texture_guest_objects[0];
  if(draw.original_pixel_texture_owners[0].asset)return false;
  const auto owner=owners.Find(bound,read,state);
  if(!owner)return false;
  draw.original_pixel_texture_owners[0]=*owner;
  draw.original_pixel_texture_keys[0]=owner->hash;
  return true;
}
// Called only after the current Draw's texture owner recovery has finished.
inline std::optional<std::array<uint32_t,6>> CaptureUsaFontFetchAtDraw(
    const RawDraw& draw,ReadGuestBytes read,void* state) {
  if(!HasUsaFontStageAndSampler(draw) ||
     !draw.original_pixel_texture_keys[0])return {};
  return CaptureUsaFontFetch(draw.gpr[0],read,state);
}
std::optional<VerticesXdkCall> DecodeOriginalFontVertices(const RawDraw& call);
std::optional<OriginalInlineVertexBatch> CaptureUsaInlineRuntimeVertices(
    const RawDraw& call,uint32_t observed_entry_wrapper,
    ReadGuestBytes read,void* state,OriginalGuestBufferSnapshots& buffers,
    uint32_t observed_entry_lr=0,
    std::optional<OriginalInlineTopologyWitness>* topology_witness=nullptr);
std::optional<VerticesXdkCall> DecodeOriginalRuntimeInlineVertices(const RawDraw& call) noexcept;
inline bool HasRuntimeInlineFontGeometry(const RawDraw& call) noexcept {
  return DecodeOriginalRuntimeInlineVertices(call) &&
      call.inline_vertices->declaration.font_main_elements &&
      call.inline_vertices->stride==24u && call.inline_vertices->primitive==13u;
}
inline std::optional<VerticesXdkCall> DecodeOriginalRuntimeVertices(const RawDraw& call) {
  return call.kind==Kind::EndVertices ? DecodeOriginalRuntimeInlineVertices(call) :
                                      DecodeOriginalVerticesXdkCall(call);
}
// Mandatory data for the built-in Vulkan producer. This is only a negative
// admission gate: it does not authorize a material, pipeline or Present.
inline bool HasRequiredReplayRegisters(const RawDraw& draw) noexcept {
  return draw.observed_vs_matrices && draw.observed_shader_constants &&
      draw.observed_shader_constants->fixed_graphics_state;
}
// Reject a source index interval outside its captured allocation before
// expensive subsequent Draw snapshots, PSO preparation and GPU uploads.
// This does not replace per-index DMA decoding or effective vertex checks.
inline bool HasRequiredReplayIndexPayload(const RawDraw& draw) noexcept {
  const auto indexed=DecodeOriginalIndexedXdkCall(draw);
  if(!indexed || !draw.observed_vs_matrices || !draw.index_binding || !draw.source_ib ||
     !draw.index_binding->Matches(*draw.source_ib))return false;
  const auto& binding=*draw.index_binding;
  const auto& live=*draw.observed_vs_matrices;
  if(live.original_guest_device!=indexed->guest_device ||
     live.original_index_buffer_guest_object!=binding.object)return false;
  const uint64_t end=uint64_t(indexed->first_index)+indexed->index_count;
  if(!indexed->index_count || end>binding.bytes/binding.element_bytes)return false;
  // A 16-bit DMA lane exchange can address outside an allocation even
  // when its logical first/last indices are in range. Check the actual
  // edge elements before accepting the source snapshot. Interior lanes
  // remain bounded by the complete intervening DWORDs.
  return binding.Read(draw.source_ib->bytes,indexed->first_index).has_value() &&
         binding.Read(draw.source_ib->bytes,static_cast<uint32_t>(end-1u)).has_value();
}
// A buffered Draw needs at least one live stream captured from its actual
// declaration. Do not require all declared slots: some are not sampled by
// the bound vertex shader. The producer still checks every required input.
inline bool HasOriginalReplayVertexStream(const RawDraw& draw,size_t slot) noexcept {
  if(slot>=draw.source_vertex_streams.size() ||
     !draw.captured_vertex_bindings || !draw.vertex_declaration ||
     !draw.observed_vs_matrices)return false;
  const auto& declaration=*draw.vertex_declaration;
  const auto& state=*draw.observed_vs_matrices;
  if(!declaration.object ||
     declaration.object!=state.original_vertex_declaration_guest_object ||
     !(declaration.streams&(1u<<slot)))return false;
  const auto& binding=draw.vertex_bindings[slot];
  const auto* payload=draw.source_vertex_streams[slot].get();
  if(!payload && !slot)payload=draw.source_vb0.get();
  return binding && payload && binding->Matches(*payload) &&
      binding->object==state.original_vertex_buffer_guest_objects[slot];
}
inline bool HasRequiredReplayVertexPayload(const RawDraw& draw) noexcept {
  for(size_t slot=0;slot<draw.source_vertex_streams.size();++slot)
    if(HasOriginalReplayVertexStream(draw,slot))return true;
  return false;
}
inline bool HasRequiredReplaySnapshot(const RawDraw& draw) noexcept {
  if(!HasOriginalDrawProgram(draw) || !HasRequiredReplayRegisters(draw))return false;
  if(draw.kind==Kind::EndVertices)return bool(DecodeOriginalFontVertices(draw)) ||
      bool(DecodeOriginalRuntimeInlineVertices(draw));
  if(draw.kind!=Kind::DrawVertices && draw.kind!=Kind::DrawIndexedVertices)return false;
  if(!HasRequiredReplayVertexPayload(draw))return false;
  if(draw.kind==Kind::DrawIndexedVertices &&
     !HasRequiredReplayIndexPayload(draw))return false;
  return true;
}
// Buffered Font_Main also has an independently captured runtime path.
// This checks the geometry only, NOT shader identity, atlas or PSO.
// The generic producer must still decode every required vertex/index and
// validate the live source shader pair, sampler and texture owner.
inline bool HasRuntimeBufferedFontGeometry(const RawDraw& call) {
  if(!call.observed_vs_matrices || !call.gpr[0] ||
     call.observed_vs_matrices->original_guest_device!=call.gpr[0] ||
     !call.vertex_declaration || !call.vertex_declaration->font_main_elements ||
     call.vertex_declaration->streams!=1u ||
     !call.vertex_bindings[0] || call.vertex_bindings[0]->stride<24u ||
     call.vertex_bindings[0]->stride>192u || call.vertex_bindings[0]->stride%4u ||
     !HasRequiredReplayVertexPayload(call))return false;
  if(const auto indexed=DecodeOriginalIndexedXdkCall(call))
    return indexed->primitive==4u && indexed->index_count>=3u &&
        indexed->index_count%3u==0u && HasRequiredReplayIndexPayload(call);
  if(const auto plain=DecodeOriginalVerticesXdkCall(call))
    return plain->vertex_count>=3u && plain->vertex_count<=65535u &&
        ((plain->primitive==4u && plain->vertex_count%3u==0u) ||
         plain->primitive==6u) &&
        (uint64_t(plain->start_vertex)+plain->vertex_count)*
            call.vertex_bindings[0]->stride<=call.vertex_bindings[0]->length;
  return false;
}
inline bool HasRuntimeFontGeometry(const RawDraw& call) {
  return HasRuntimeInlineFontGeometry(call) || HasRuntimeBufferedFontGeometry(call);
}
// Original USA frontend DrawVertices prim=6 is Xenos TRIANGLE_STRIP.
// A four-vertex strip emits (0,1,2), (2,1,3), not a desktop D3D9 fan.
// Topology conversion is independent of archive/game resource ownership.
inline std::optional<uint32_t> VerifiedTriangleListCount(
    uint32_t primitive,uint32_t count) noexcept {
  if(primitive!=kOriginalTriangleList && primitive!=kOriginalTriangleStrip)return {};
  return OriginalTriangleListIndexCount(primitive,count);
}
// The genuine USA EoR 826676C0 wrapper sets primitive=1 and passes
// geometry+12 as vertex count via 826762C0 -> DrawVertices.
inline bool IsOriginalRuntimePointDraw(const RawDraw& call) noexcept {
  if(call.kind==Kind::EndVertices && call.inline_vertices &&
     call.inline_vertices->primitive==1u) {
    const auto decoded=DecodeOriginalRuntimeInlineVertices(call);
    return decoded && decoded->primitive==1u;
  }
  return call.kind==Kind::DrawVertices && call.function==0x8288DF30u &&
      call.lr==0x82667718u && call.gpr[0] && call.gpr[1]==1u &&
      call.gpr[2]==0u && call.gpr[3]!=0u;
}
inline bool IsOriginalRuntimeLineDraw(const RawDraw& call) noexcept {
  if(call.kind!=Kind::EndVertices || !call.inline_vertices ||
     !call.inline_vertices->original_line_entry_lr)return false;
  const auto decoded=DecodeOriginalRuntimeInlineVertices(call);
  return decoded && (decoded->primitive==kOriginalLineList ||
                     decoded->primitive==kOriginalLineStrip);
}
// The original USA element table establishes three inputs per rectangle.
// Actual buffered XDK calls or an authenticated immediate allocation
// may enter this path. Material and shader admission remain independent.
inline bool IsOriginalRuntimeRectDraw(const RawDraw& call) noexcept {
  if(call.kind==Kind::EndVertices) {
    const auto d=DecodeOriginalRuntimeInlineVertices(call);
    return d && d->primitive==kOriginalRectList;
  }
  if(const auto d=DecodeOriginalIndexedXdkCall(call))
    return d->primitive==kOriginalRectList && d->index_count>=3u && d->index_count%3u==0u;
  if(const auto d=DecodeOriginalVerticesXdkCall(call))
    return d->primitive==kOriginalRectList && d->vertex_count>=3u && d->vertex_count%3u==0u;
  return false;
}
inline std::optional<uint32_t> VerifiedRuntimeTriangleListCount(uint32_t primitive,uint32_t count) noexcept {
  return OriginalTriangleListIndexCount(primitive,count);
}
inline std::optional<uint32_t> VerifiedRuntimeIndexCount(
    const RawDraw& call,uint32_t primitive,uint32_t count) noexcept {
  if(primitive==kOriginalRectList) {
    if(!IsOriginalRuntimeRectDraw(call))return {};
    const auto indexed=DecodeOriginalIndexedXdkCall(call);
    const auto vertices=call.kind==Kind::EndVertices ? DecodeOriginalRuntimeInlineVertices(call) : DecodeOriginalVerticesXdkCall(call);
    if(!indexed && !vertices)return {};
    const uint32_t elements=indexed?indexed->index_count:vertices->vertex_count;
    return count==elements?std::optional<uint32_t>{count}:std::nullopt;
  }
  if(primitive==1u) {
    if(!IsOriginalRuntimePointDraw(call))return {};
    if(call.kind==Kind::EndVertices)
      return count==call.inline_vertices->vertex_count ?
          std::optional<uint32_t>{count}:std::nullopt;
    const auto decoded=DecodeOriginalVerticesXdkCall(call);
    return decoded && count==decoded->vertex_count ?
        std::optional<uint32_t>{count}:std::nullopt;
  }
  if(primitive==kOriginalLineList || primitive==kOriginalLineStrip) {
    if(!IsOriginalRuntimeLineDraw(call) ||
       call.inline_vertices->primitive!=primitive ||
       call.inline_vertices->vertex_count!=count)return {};
    return OriginalLineListIndexCount(primitive,count);
  }
  return VerifiedRuntimeTriangleListCount(primitive,count);
}
// The supported full-output geometry certificates require exactly one
// triangle, two triangles, or one RECTLIST. Reject only impossible shapes
// here; index payload, vertex bytes and shader ownership still need proof.
inline bool MayCoverOriginalFullscreen(const RawDraw& call) noexcept {
  const auto indexed=DecodeOriginalIndexedXdkCall(call);
  const auto vertices=DecodeOriginalRuntimeVertices(call);
  if(!indexed && !vertices)return false;
  const uint32_t primitive=indexed?indexed->primitive:vertices->primitive;
  const uint32_t count=indexed?indexed->index_count:vertices->vertex_count;
  if(count>6u || primitive==1u || primitive==kOriginalLineList || primitive==kOriginalLineStrip)
    return false;
  const auto indices=VerifiedRuntimeIndexCount(call,primitive,count);
  return indices && (primitive==kOriginalRectList ? *indices==3u :
      (*indices==3u || *indices==6u));
}
struct Frame {
  uint64_t sequence = 0;
  uint32_t dropped = 0;
  std::vector<RawDraw> calls{};
  // Explicit interleaved original XDK command order, optional only for
  // historical diagnostics. Required for future independent presentation.
  std::vector<RawCommand> commands{};
  uint32_t dropped_commands = 0;
  // Optional authentic standalone ticket issues, in original command-prefix order.
  std::vector<gpu::NativeSegmentBoundary> native_segment_boundaries{};
  std::shared_ptr<const uint8_t> native_prefix_epoch{};
};
// Immutable source command delta. It preserves absolute Draw ordinals,
// including ranges captured before Present. It is never GPU completion.
struct CapturedNativePrefix {
  std::vector<RawDraw> calls;
  std::vector<RawCommand> commands;
  std::shared_ptr<const uint8_t> native_prefix_epoch;
};
bool ValidateCapturedNativePrefix(const gpu::NativePrefixRange& range,
    const CapturedNativePrefix& prefix) noexcept;
// Bound the production transport from the source protocol, not an
// arbitrary 128-entry cap. FrameCapture::NativePrefixReady emits a normal
// delta every 64 commands (65,536 / 64 = 1,024). A frame may force one
// additional delta for each of the 256 authentic segment tickets and each
// ticket may then occupy one checkpoint entry at a distinct command prefix.
// Four slots cover short terminal Clear/Resolve/Present fragments.
// Worst-case single-frame source transport: 1,024 + 256 + 256 + 4 = 1,540.
inline constexpr std::size_t CapturedNativePrefixQueueCapacity=2048u;
inline constexpr std::size_t CapturedNativePrefixWorstCaseEntries=
    (65536u+63u)/64u+2u*gpu::NativeSegmentCompletion::Capacity+4u;
static_assert(CapturedNativePrefixQueueCapacity>=CapturedNativePrefixWorstCaseEntries);
using CapturedNativePrefixQueue=gpu::NativePrefixQueue<
    CapturedNativePrefix,CapturedNativePrefixQueueCapacity,65536u,8192u>;
// A complete native frame must include EXACTLY the recorded Draw subsequence
// and one terminal Present; discarded commands invalidate the full scene.
bool ValidateOriginalCommandTimeline(const Frame& original) noexcept;
// A cumulative source prefix starting at ordinal zero; never authorizes Present.
bool ValidateOriginalOpenCommandTimeline(const Frame& original) noexcept;
// Single-slot frame handoff for the native renderer. Never block guest
// Present waiting for Vulkan; any overwritten frame is explicitly counted.
struct DeliveredFrame {
  Frame frame;
  uint64_t overwritten_since_take=0;
};
class CompletedFrameMailbox {
 public:
  explicit CompletedFrameMailbox(gpu::OriginalSegmentAuthority* authority=nullptr) noexcept
      :authority_(authority) {}
  void Publish(Frame frame);
  std::optional<DeliveredFrame> Take();
  // Immutable preview outlives the mailbox lock, allowing Vulkan source
  // eligibility checks without blocking the guest PPC Present thread.
  // Drop all previews before calling TakeIfSequence.
  std::shared_ptr<const Frame> Peek() const noexcept {return pending_;}
  uint64_t MissedSinceTake() const noexcept {return missed_since_take_;}
  // Atomically reject a stale frame after another original guest Present.
  std::optional<DeliveredFrame> TakeIfSequence(uint64_t source_sequence);
  // Claim one complete, non-overwritten Present without moving its storage.
  // A later guest Present can now publish independently while the sole
  // renderer builds PSOs/materials for this immutable frame.
  std::shared_ptr<const Frame> ClaimCleanIfSequence(uint64_t source_sequence) noexcept;
  // The independent complete-target-graph producer may claim the latest
  // immutable epoch even when an older complete Present was overwritten.
  // This is a reservation, NOT authorization: the caller must verify
  // every clear, attachment, Resolve, Draw and shader of the claimed frame.
  // External source-witness/legacy replay still requires ClaimClean.
  std::shared_ptr<const Frame> ClaimLatestIndependentIfSequence(
      uint64_t source_sequence) noexcept;
  // Remove a known incomplete Present without admitting it to Vulkan.
  // Return the immutable snapshot solely for diagnostics/aborting an
  // already recorded live prefix. Do not clear a newer or valid frame.
  std::shared_ptr<const Frame> ClaimRejectedIfSequence(uint64_t source_sequence) noexcept;
  // A missed Present cannot be replayed. Drop the pending epoch by its
  // exact source sequence EVEN WHILE other threads retain read-only Peek()
  // snapshots. Unlike Take(), this never moves data still being inspected.
  // Used only for loss recovery, not to authorize any native GPU Draw.
  bool DiscardIfSequence(uint64_t source_sequence) noexcept;
  uint64_t TotalOverwritten() const noexcept {return total_overwritten_;}
  void Reset() noexcept;
 private:
  void AbandonPendingWriteback() noexcept {
    if(authority_ && pending_ && !pending_->native_segment_boundaries.empty())
      authority_->AbandonPhysicalWriteback();
  }
  gpu::OriginalSegmentAuthority* authority_;
  std::shared_ptr<Frame> pending_;
  uint64_t total_overwritten_=0;
  uint64_t missed_since_take_=0;
};
class FrameCapture {
 public:
  static constexpr std::size_t kMaxDraws = 8192;
  static constexpr std::size_t kMaxCommands = 65536;
  // Only call under the same collector mutex as Record()/Finish().
  // These values label the authentic next Present and Draw, not a
  // synthetic draw-order index created by the Vulkan worker.
  uint64_t NextFrameSequence() const noexcept {return seq_+1;}
  uint32_t NextDrawOrdinal() const noexcept {
    return static_cast<uint32_t>(calls_.size());
  }
  // Producer-side I/O admission only: a prior native Resolve means
  // guest backing bytes are not the authoritative image. Graph validation
  // still proves ownership, initialization, format and timeline separately.
  bool HasPriorResolveDestination(uint32_t device,uint32_t destination) const noexcept {
    if(!device || !destination)return false;
    for(auto it=commands_.rbegin();it!=commands_.rend();++it)
      if(it->kind==CommandKind::Resolve && it->gpr[0]==device &&
         it->gpr[3]==destination && it->gpr[1]<=4u &&
         !it->gpr[5] && !it->gpr[6])return true;
    return false;
  }
  bool HasRecordedPresent() const noexcept {
    for(const auto& c:commands_)if(c.kind==CommandKind::Present)return true;
    return false;
  }
  uint32_t NextCommandPrefix() const noexcept {return static_cast<uint32_t>(commands_.size());}
  // A Resolve/Present boundary must be transferred immediately even if
  // the ordinary Draw batch is short. Nested source scopes still have
  // to finish before this method is used by the producer.
  bool NativePrefixReady(uint32_t first,bool force) const noexcept;
  bool HasCompletePrefix() const noexcept {return !dropped_ && !dropped_commands_;}
  std::optional<CapturedNativePrefix> SnapshotNativePrefix(gpu::NativePrefixPosition begin) const;
  void RecordNativeSegmentBoundary(uint64_t frame,gpu::NativeSegmentBoundary mark) noexcept;
  bool HasRecordedNativeSegmentBoundary(gpu::NativeSegmentBoundary mark) const noexcept {
    return !native_segments_invalid_ && !native_segment_boundaries_.empty() &&
        native_segment_boundaries_.back()==mark;
  }
  void Record(RawDraw call);
  void RecordCommand(const RawCommand& command);
  Frame Finish();
  void Reset();
 private:
  uint64_t seq_ = 0;
  uint32_t dropped_ = 0;
  uint32_t dropped_commands_ = 0;
  std::vector<RawDraw> calls_;
  std::vector<RawCommand> commands_;
  std::vector<gpu::NativeSegmentBoundary> native_segment_boundaries_;
  gpu::NativeSegmentChronology native_segment_chronology_;
  bool native_segments_invalid_=false;
  mutable std::shared_ptr<const uint8_t> native_prefix_epoch_;
};
// Read-only source-proven guest callsite frequency and ABI variability.
// An LR identifies a callsite lead, NOT an original engine method or layout.
struct CallsiteEvidenceRecord {
  Kind kind{};
  uint32_t xdk_function=0;
  uint32_t caller_lr=0;
  uint64_t recorded_draws=0;
  uint64_t frames_seen=0;
  uint64_t first_frame=0;
  uint64_t last_frame=0;
  uint32_t varying_gpr_mask=0;
  uint32_t nonzero_gpr_mask=0;
  std::array<uint32_t,8> first_gpr{};
};
class XdkCallsiteEvidence {
 public:
  static constexpr std::size_t kMaxCallsites=256;
  void Observe(const Frame& frame);
  std::vector<CallsiteEvidenceRecord> HotCallsites(std::size_t count=8) const;
  uint64_t DroppedDraws() const noexcept {return dropped_draws_;}
  uint64_t UntrackedCalls() const noexcept {return untracked_calls_;}
  void Reset() noexcept;
 private:
  using Key=std::tuple<Kind,uint32_t,uint32_t>;
  std::map<Key,CallsiteEvidenceRecord> records_;
  uint64_t last_sequence_=0;
  uint64_t dropped_draws_=0;
  uint64_t untracked_calls_=0;
};
// These methods are only called from verified hulk_native_x_profile.ini
// addresses in the AOT USA wrappers. Raw PPC r3..r10 are not host VB/IB
// identities or rasterizable shader programs.
}  // namespace hulk::eor::xdk
