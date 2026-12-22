#pragma once
// Owned host-native color/depth scene images and MSAA resolve for EoR frames.
// No Xenos EDRAM aliasing; no guessed game render-state, sampler or PSO.
// Must run on the render thread of an existing DiligentCore/Vulkan device.
#include "eor_native_frame.h"
#include "native_resolution.h"
#include "eor_original_target_storage.h"
#include "eor_original_clear_coverage.h"
#include "eor_native_sample_relayout.h"
#include "eor_color_resolve_grid.h"
#include "eor_original_surface_handoff.h"
#include "eor_native_independent_surface_import.h"
#include "eor_xdk_draw_capture.h"
#include "eor_rectlist_raster_policy.h"
#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>
#include <algorithm>
#include <cmath>
#include <set>
#include <map>
#include <utility>
namespace Diligent {
struct IRenderDevice;
struct IDeviceContext;
struct ITextureView;
struct ITexture;
struct GraphicsPipelineDesc;
}
namespace hulk::eor::gpu {
// Explicit original EoR game color/depth format evidence must be converted
// to these host formats by the caller; never select one from surface size.
// Xenos format 1 is kept in linear 16-bit UNORM so host blending stays
// linear. It is distinct from ordinary RGBA8 and true FP16.
enum class NativeColorFormat : uint8_t { Unknown, Rgba8, Rgba16Float, GammaRgba16Unorm };
constexpr NativeColorFormat NativeColorFormatFromXenos(uint32_t format) noexcept {
  switch(format) {
    case 0u:return NativeColorFormat::Rgba8;
    case 1u:return NativeColorFormat::GammaRgba16Unorm;
    case 7u:return NativeColorFormat::Rgba16Float;
    default:return NativeColorFormat::Unknown;
  }
}
constexpr uint32_t XenosColorEncodingFromNative(NativeColorFormat format) noexcept {
  switch(format) {
    case NativeColorFormat::Rgba8:return 0u;
    case NativeColorFormat::GammaRgba16Unorm:return 1u;
    case NativeColorFormat::Rgba16Float:return 7u;
    default:return 0xffffffffu;
  }
}
constexpr NativeColorFormat NativeResolvedColorFormat(NativeColorFormat source) noexcept {
  // Xenos Resolve writes the guest texture representation, not the private
  // linear working attachment. Gamma targets are encoded back to RGBA8 so
  // the original TFETCH kGamma sign performs its normal inverse PWL transfer.
  switch(source) {
    case NativeColorFormat::Rgba8:
    case NativeColorFormat::GammaRgba16Unorm:return NativeColorFormat::Rgba8;
    case NativeColorFormat::Rgba16Float:return NativeColorFormat::Rgba16Float;
    default:return NativeColorFormat::Unknown;
  }
}
enum class NativeDepthFormat : uint8_t { Unknown, D24S8, D32Float, None, D24FS8 };
// A scalar AOT sampler consumes the logical components returned by its
// source TFETCH. For a native RGBA Resolve, the original format-6 B,G,R,A
// mapping is a view, not a second copy or a guest-memory texture.
enum class OriginalResolvedView : uint8_t { Invalid, Identity, BlueFirst, DepthRR11, DepthFloatRR11 };
inline constexpr OriginalResolvedView ClassifyOriginalResolvedView(
    uint32_t format,uint32_t sampling,bool fp16,bool depth24,bool float24=false) noexcept {
  const auto layout=sampling&0x7ffffu;
  if(float24)return depth24 && format==23u && layout==0x1690u ?
      OriginalResolvedView::DepthFloatRR11:OriginalResolvedView::Invalid;
  if(depth24)return format==22u && layout==0x1690u ?
      OriginalResolvedView::DepthRR11:OriginalResolvedView::Invalid;
  if(fp16)return format==29u && layout==0xd11u ?
      OriginalResolvedView::Identity:OriginalResolvedView::Invalid;
  if(format!=6u)return OriginalResolvedView::Invalid;
  if(layout==0xd10u)return OriginalResolvedView::Identity;
  if(layout==0xc14u)return OriginalResolvedView::BlueFirst;
  return OriginalResolvedView::Invalid;
}
// Original XDK device/screen identities must come from an independent
// USA executable memory proof. Renderer must NEVER derive them from a
// shader name, material hash or nearest active PM4 target.
struct VerifiedOriginalXdkScreen {
  uint32_t guest_device=0;
  uint32_t guest_rt0=0;
  uint32_t guest_depth=0;
  uint32_t guest_front_buffer=0;
  bool exact_guest_to_native_targets_verified=false;
  bool final_resolve_to_front_buffer_verified=false;
  bool original_tiling_has_no_host_aliases_verified=false;
};

 // A live USA Draw must still reference the SAME original RT0 and depth
 // surface that this native Vulkan render pass owns. Matching only model,
 // material and shader digests cannot detect guest target switches that
 // bypass the observed SetRenderTarget chronology.
inline bool MatchesVerifiedOriginalXdkMainDrawTargets(
    const xdk::OriginalVsMatrices& observed,
    const VerifiedOriginalXdkScreen& screen,bool depth_bound=true,bool vertex_only=false) noexcept {
  return screen.exact_guest_to_native_targets_verified &&
         screen.guest_device && screen.guest_rt0 && (!depth_bound || screen.guest_depth) &&
         observed.original_guest_device == screen.guest_device &&
         observed.original_rt0_guest_object == screen.guest_rt0 &&
         observed.original_depth_guest_object == (depth_bound ? screen.guest_depth : 0u) &&
         observed.original_vertex_declaration_guest_object &&
         observed.original_vs_guest_object &&
         (vertex_only ? !observed.original_ps_guest_object :
                        observed.original_ps_guest_object!=0u);
}
// Each original XDK surface object owns a distinct native image. Sequential
// passes share the host extent and format only if every real Draw and Clear
// proves that contract. Intermediate Resolve destinations are separate
// images, never aliases of the currently bound color attachment.
struct OriginalNativeTargetGraph {
  std::vector<uint32_t> colors,depths,resolves;
  std::map<uint32_t,xdk::OriginalSurfaceExtent> extents;
  std::map<uint32_t,NativeColorFormat> color_formats;
  // Source depth encoding is distinct from a physical VkFormat. A D24
  // UNORM owner can also use physical D32S8 as a driver fallback.
  std::set<uint32_t> float24_depth_owners;
  NativeDepthFormat DepthFormat(uint32_t id,NativeDepthFormat fallback) const noexcept {
    return float24_depth_owners.contains(id)?NativeDepthFormat::D24FS8:fallback;
  }
  std::map<uint32_t,uint32_t> sample_counts;
  std::set<uint32_t> partial_msaa_sources;
  // Every intermediate color Resolve retains its observed source owner(s).
  // Its single-sample image must inherit the source's physical grid, not
  // independently select the original low-resolution extent.
  std::map<uint32_t,std::set<uint32_t>> color_resolve_sources;
  // Depth copies are independent single-sample snapshots, not color images.
  std::map<uint32_t,uint32_t> depth_resolves; // destination -> first verified source epoch
  std::set<std::pair<uint32_t,uint32_t>> additional_depth_resolve_sources;
  // Defined native padding for the observed USA three-cascade atlas.
  // Actual source rectangles overwrite their exact destination texels.
  std::set<uint32_t> three_cascade_atlas_padding;
  bool HasDepthResolveSource(uint32_t dest,uint32_t src) const noexcept {
    const auto it=depth_resolves.find(dest);
    return it!=depth_resolves.end() && (it->second==src || additional_depth_resolve_sources.contains({dest,src}));
  }
  bool HasDepthResolve(uint32_t id) const noexcept {return depth_resolves.contains(id);}
  bool HasFloat24DepthResolve(uint32_t id) const noexcept {
    const auto it=depth_resolves.find(id);return it!=depth_resolves.end() && float24_depth_owners.contains(it->second);
  }
  // Proven identical source color layout: distinct logical XDK owners,
  // a single ordinary native Vulkan texture. No guest memory is allocated.
  std::map<uint32_t,uint32_t> identical_color_backing;
  // A verified first bind may consume the complete preceding attachment
  // through a different sample layout. These are copies, not aliases.
  std::map<uint32_t,uint32_t> color_sample_relayouts,depth_sample_relayouts;
  // Per-frame values from authenticated full source Clears, not storage
  // identity. A uniform transfer needs no sample permutation shader.
  std::map<uint32_t,NativeUniformClearColor> uniform_color_relayouts;
  // Physical grid equivalence of authenticated simultaneous 4x attachments.
  // These owners share the screen lattice but do not imply a copy/alias.
  std::set<uint32_t> native_sample_grid_owners;
  // Only fully initialized source stencil may authorize its own transfer.
  std::set<uint32_t> stencil_sample_relayouts;
  bool RelayoutParticipant(uint32_t id) const noexcept {
    const auto contains=[id](const auto& m){return m.contains(id) ||
        std::any_of(m.begin(),m.end(),[id](const auto& e){return e.second==id;});};
    return contains(color_sample_relayouts) || contains(depth_sample_relayouts);
  }
  bool SharesNativeSampleGrid(uint32_t id) const noexcept {
    return RelayoutParticipant(id) || native_sample_grid_owners.contains(id);
  }
  uint32_t ColorBacking(uint32_t id) const noexcept {
    const auto it=identical_color_backing.find(id);
    return it==identical_color_backing.end()?id:it->second;
  }
  // Retained depth identities can be observed in color-only clears,
  // resolves and draws with depth/stencil disabled. Only a proven
  // compatible attachment can be bound to a Vulkan graphics pipeline.
  std::set<uint32_t> unused_depth_bindings;
  // RT0 can be selected and replaced without any consuming command.
  // Such a logical selection owns no Vulkan image.
  std::set<uint32_t> unused_color_bindings;
  uint32_t first_color=0,first_depth=0,final_color=0,front_buffer=0;
  // Exact additional-slot selections for which every Draw/Clear/Resolve
  // is proven not to write or copy those surfaces. Logical state changes
  // require no Vulkan attachment; active MRT writes remain unsupported.
  std::set<std::pair<uint32_t,uint32_t>> unused_upper_color_bindings;
  bool operator==(const OriginalNativeTargetGraph&) const=default;
  // A verified open shadow pass may own only depth images. The closed
  // frame contract still separately requires a real final color.
  bool active() const noexcept {return !colors.empty() || !depths.empty();}
  bool HasColor(uint32_t id) const noexcept {
    return std::binary_search(colors.begin(),colors.end(),id);
  }
  // Null RT0 is an explicit detached selection, not a guest resource.
  // Reuse the logical-only binding path without adding a zero image owner.
  bool HasUnusedColor(uint32_t id) const noexcept {
    return id ? unused_color_bindings.contains(id) : active();
  }
  bool HasUnusedUpperColor(uint32_t slot,uint32_t id) const noexcept {
    return slot>=1u && slot<=3u && id && unused_upper_color_bindings.contains({slot,id});
  }
  bool HasDepthImage(uint32_t id) const noexcept {
    return id && std::binary_search(depths.begin(),depths.end(),id);
  }
  bool HasDepth(uint32_t id) const noexcept {
    return !id || HasDepthImage(id) || unused_depth_bindings.contains(id);
  }
  native::Size SourceExtent(uint32_t id,native::Size fallback) const noexcept {
    const auto it=extents.find(id);
    return it==extents.end()?fallback:native::Size{it->second.width,it->second.height};
  }
  native::Size HostExtent(uint32_t id,const native::FrameGeometry& frame) const noexcept {
    const auto source=SourceExtent(id,frame.original_guest);
    const auto map_owner=[&](uint32_t owner,native::Size logical)
        ->std::optional<NativeSampleGrid> {
      if(logical.width==frame.original_guest.width && logical.height==frame.original_guest.height)
        return NativeSampleGrid{frame.world.width,frame.world.height};
      return MapOriginalOffscreenSampleGrid({logical.width,logical.height},
          {frame.original_guest.width,frame.original_guest.height},
          {frame.world.width,frame.world.height},SharesNativeSampleGrid(owner),Samples(owner,0));
    };
    const auto resolved=color_resolve_sources.find(id);
    if(resolved!=color_resolve_sources.end()) {
      if(resolved->second.empty())return {};
      std::optional<ColorResolveGrid> inherited;
      for(uint32_t owner:resolved->second) {
        const auto extent=extents.find(owner);
        if(extent==extents.end() || !HasColor(owner))return {};
        const native::Size logical{extent->second.width,extent->second.height};
        const auto mapped=map_owner(owner,logical);
        if(!mapped)return {};
        const auto dst=InheritColorResolveGrid({logical.width,logical.height},
            {mapped->width,mapped->height},{source.width,source.height});
        if(!dst || (inherited && *inherited!=*dst))return {};
        inherited=dst;
      }
      return {inherited->width,inherited->height};
    }
    const auto mapped=map_owner(id,source);
    return mapped?native::Size{mapped->width,mapped->height}:native::Size{};
  }
  NativeColorFormat ColorFormat(uint32_t id,NativeColorFormat fallback) const noexcept {
    const auto it=color_formats.find(id);return it==color_formats.end()?fallback:it->second;
  }
  uint32_t Samples(uint32_t id,uint32_t fallback) const noexcept {
    const auto it=sample_counts.find(id);return it==sample_counts.end()?fallback:it->second;
  }
  bool HasCompatibleDepthImage(uint32_t color,uint32_t depth) const noexcept {
    if(!HasDepthImage(depth))return false;
    const auto c=extents.find(color),d=extents.find(depth);
    const auto cs=sample_counts.find(color),ds=sample_counts.find(depth);
    return c!=extents.end() && d!=extents.end() && c->second==d->second &&
           cs!=sample_counts.end() && ds!=sample_counts.end() && cs->second==ds->second;
  }
  bool HasCompatibleNativeDepthImage(uint32_t color,uint32_t depth,
      const native::FrameGeometry& frame) const noexcept {
    if(!HasColor(color) || !HasCompatibleDepthImage(color,depth))return false;
    const auto c=HostExtent(color,frame),d=HostExtent(depth,frame);
    return c.width && c.height && c.width==d.width && c.height==d.height;
  }
  bool HasResolve(uint32_t id) const noexcept {
    return std::binary_search(resolves.begin(),resolves.end(),id);
  }
  // Physical compatibility alone cannot establish the source of a color
  // snapshot. Require the exact logical owner observed in this timeline.
  bool HasColorResolveSource(uint32_t dest,uint32_t src) const noexcept {
    if(!src || !dest || !HasColor(src) || !HasResolve(dest) || HasDepthResolve(dest))return false;
    const auto it=color_resolve_sources.find(dest);
    return it!=color_resolve_sources.end() && it->second.contains(src);
  }
  // Format-1 color Resolves are PWL-encoded to RGBA8 on output. Permit
  // inverse gamma only when every recorded source owner is a real format-1 target.
  bool HasGammaColorResolve(uint32_t dest) const noexcept {
    if(!HasResolve(dest) || HasDepthResolve(dest) ||
       ColorFormat(dest,NativeColorFormat::Unknown)!=NativeColorFormat::Rgba8)
      return false;
    const auto it=color_resolve_sources.find(dest);
    if(it==color_resolve_sources.end() || it->second.empty())return false;
    return std::all_of(it->second.begin(),it->second.end(),[this](uint32_t source) {
      return HasColor(source) &&
          ColorFormat(source,NativeColorFormat::Unknown)==NativeColorFormat::GammaRgba16Unorm;
    });
  }
  bool HasFinalColorResolveSource(uint32_t dest,uint32_t src) const noexcept {
    return src && dest && dest==front_buffer && src==final_color && HasColor(src);
  }
};
// Original USA selector 4: single-sample packed depth snapshot. The exact
// rectangle and destination POINT may name a shadow atlas subregion.
struct OriginalDepthSnapshotSource {
  uint32_t owner=0;
  xdk::OriginalSurfaceExtent extent{};
  uint32_t encoding=0;
};
inline std::optional<OriginalDepthSnapshotSource> OriginalDepthResolveLayout(
    const xdk::RawCommand& cmd,bool independent_epochs=false) noexcept {
  if(cmd.kind!=xdk::CommandKind::Resolve || cmd.gpr[1]!=4u || !cmd.gpr[0] || !cmd.gpr[3] ||
     cmd.gpr[5] || cmd.gpr[6] ||
     ((cmd.gpr[2] || cmd.gpr[4]) && !cmd.captured_resolve) ||
     !cmd.captured_resolve_targets)return {};
  const auto& live=*cmd.captured_resolve_targets;
  const auto* fixed=cmd.captured_resolve_fixed.get();
  if(live.original_guest_device!=cmd.gpr[0] ||
     (fixed && fixed->original_guest_device!=cmd.gpr[0]) || !live.original_depth_guest_object ||
     !live.original_depth_extent)return {};
  const auto size=*live.original_depth_extent;
  const auto owner=live.original_depth_guest_object;
  if(!size.width || !size.height || size.width>8192u || size.height>8192u)return {};
  if(independent_epochs && live.original_depth_description) {
    // The exact logical image owns its depth encoding and sample count.
    // The captured register shadow only corroborates this when present.
    const auto logical=fixed?xdk::ReadIndependentLogicalSurfaceShape(*live.original_depth_description,
        owner,size,true,fixed->ReadOriginalXenosRegister(0x2000u),fixed->ReadOriginalXenosRegister(0x2002u)):
        xdk::ReadIndependentLogicalSurfaceShape(*live.original_depth_description,owner,size,true);
    if(!logical || logical->samples!=1u)return {};
    return OriginalDepthSnapshotSource{owner,size,logical->encoding};
  }
  // Retained compatibility handoffs still require original backing proof.
  if(!fixed)return {};
  const auto surface=fixed->ReadOriginalXenosRegister(0x2000u);
  const auto depth=fixed->ReadOriginalXenosRegister(0x2002u);
  if(!surface || !depth || ((*surface>>16u)&3u) || (*surface&0x3fffu)<size.width)return {};
  const auto encoding=(*depth>>16u)&1u;
  if(live.original_depth_description &&
     !xdk::MatchesLogicalSurface(*live.original_depth_description,owner,size,1u,encoding,true))return {};
  return OriginalDepthSnapshotSource{owner,size,encoding};
}
inline std::optional<uint32_t> OriginalDepthResolveSource(const xdk::RawCommand& cmd,
    bool independent_epochs=false) noexcept {
  const auto layout=OriginalDepthResolveLayout(cmd,independent_epochs);
  return layout?std::optional<uint32_t>{layout->owner}:std::nullopt;
}
// Playback must consume the same independently verified layout contract
// as the target planner. Still require the exact graph-owned source and
// destination, including depth encoding, extent and sample count.
inline std::optional<uint32_t> OriginalGraphDepthResolveSource(
    const OriginalNativeTargetGraph& graph,const xdk::RawCommand& cmd,
    bool independent_epochs) noexcept {
  const auto layout=OriginalDepthResolveLayout(cmd,independent_epochs);
  if(!layout)return {};
  const auto id=layout->owner;
  if(!graph.HasDepthImage(id) || !graph.HasDepthResolveSource(cmd.gpr[3],id) ||
     graph.Samples(id,0u)!=1u || graph.Samples(cmd.gpr[3],0u)!=1u)return {};
  const auto extent=graph.extents.find(id);
  if(extent==graph.extents.end() || extent->second!=layout->extent)return {};
  const bool float24=layout->encoding!=0u;
  if(graph.float24_depth_owners.contains(id)!=float24 ||
     graph.HasFloat24DepthResolve(cmd.gpr[3])!=float24)return {};
  return id;
}
// RB_COLOR_MASK may retain write bits for an explicitly unbound slot.
// Only the independently captured full XDK attachment shadow can prove
// that those bits cannot write an image. Preserve the original mask when
// that snapshot is absent; legacy callers must retain their shader proof.
inline std::optional<uint32_t> EffectiveOriginalColorWriteMask(
    const xdk::OriginalVsMatrices& live,uint32_t mask) noexcept {
  // RB_COLOR_MASK defines four 4-bit render-target fields. Bits above the
  // low 16 are reserved and ignored by Xenos; they are present in the
  // authentic USA shadow-pass register snapshot.
  mask &= 0xffffu;
  // With every color slot independently observed unbound, no RB_COLOR_MASK
  // field can produce a color write. Do not reject a valid detached DSV pass
  // merely because stale per-slot masks remain set.
  if(xdk::HasOriginalDepthOnlyFramebuffer(live))return std::optional<uint32_t>{0u};
  if(!live.original_color_attachments)return mask;
  const auto& colors=*live.original_color_attachments;
  if(!live.original_rt0_guest_object ||
     colors[0].guest_object!=live.original_rt0_guest_object ||
     colors[0].extent!=live.original_color_extent)return {};
  for(uint32_t slot=1;slot<4;++slot) {
    if(!colors[slot].guest_object) {
      if(colors[slot].extent)return {};
      mask&=~(15u<<(4u*slot));
    }
  }
  return mask;
}
// Only attachments up to the highest written slot must be part of the
// native render pass. A retained, write-masked trailing slot may be
// sparse or have another extent, without affecting the consumed prefix.
inline bool VerifiedOriginalColorAttachmentPrefix(
    const xdk::OriginalVsMatrices& live,uint32_t count) noexcept {
  if(!count || count>4u || !live.original_color_attachments ||
     !live.original_rt0_guest_object || !live.original_color_extent)return false;
  const auto& colors=*live.original_color_attachments;
  if(colors[0].guest_object!=live.original_rt0_guest_object ||
     colors[0].extent!=live.original_color_extent)return false;
  for(uint32_t slot=0;slot<count;++slot) {
    const auto& a=colors[slot];
    if(!a.guest_object || (a.guest_object&3u) || !a.extent ||
       a.extent!=colors[0].extent || a.guest_object==live.original_depth_guest_object)return false;
    for(uint32_t prev=0;prev<slot;++prev)
      if(colors[prev].guest_object==a.guest_object)return false;
  }
  return true;
}
inline std::optional<uint32_t> OriginalDrawColorAttachmentCount(
    const xdk::OriginalVsMatrices& live,uint32_t mask) noexcept {
  if(xdk::HasOriginalDepthOnlyFramebuffer(live))return 0u;
  const auto effective=EffectiveOriginalColorWriteMask(live,mask);
  if(!effective)return {};
  if(!live.original_color_attachments)return 1u;
  uint32_t count=1u;
  for(uint32_t slot=1;slot<4;++slot)
    if(*effective&(15u<<(4u*slot)))count=slot+1u;
  if(count>1u && !VerifiedOriginalColorAttachmentPrefix(live,count))return {};
  return count;
}
inline bool MatchOriginalUpperColorSelections(const xdk::OriginalVsMatrices& live,
    std::array<std::optional<uint32_t>,3>& selected,uint32_t& bound) noexcept {
  if(!live.original_color_attachments)return true;
  auto next=selected;
  uint32_t next_bound=0;
  for(uint32_t slot=1;slot<4;++slot) {
    const auto id=(*live.original_color_attachments)[slot].guest_object;
    if(next[slot-1] && *next[slot-1]!=id)return false;
    next[slot-1]=id;
    if(id)next_bound|=1u<<slot;
  }
  selected=next;bound=next_bound;
  return true;
}
// ClearF is replayed as independent native image clears. Unlike a
// simultaneous Draw it needs no contiguous attachment prefix. Verify
// every selected original owner, including the RT0 rectangle basis;
// do not demand storage or format evidence from unselected slots.
inline bool VerifiedOriginalClearColorSlots(const xdk::OriginalVsMatrices& live,
    uint32_t flags) noexcept {
  if(!flags || (flags&~0x3fu))return false;
  if(!(flags&0xeu))return true;
  if(!VerifiedOriginalColorAttachmentPrefix(live,1u))return false;
  const auto& colors=*live.original_color_attachments;
  for(uint32_t slot=1;slot<4;++slot) {
    if(!(flags&(1u<<slot)))continue;
    const auto& a=colors[slot];
    if(!a.guest_object || (a.guest_object&3u) || !a.extent ||
       a.extent!=colors[0].extent || a.guest_object==live.original_depth_guest_object ||
       a.guest_object==colors[0].guest_object)return false;
    for(uint32_t prev=1;prev<slot;++prev)
      if((flags&(1u<<prev)) && colors[prev].guest_object==a.guest_object)return false;
  }
  return true;
}
struct OriginalNativeClearOperation {uint32_t owner=0;xdk::OriginalXdkClearF clear;};
struct OriginalNativeClearPlan {std::array<OriginalNativeClearOperation,4> operations{};uint32_t count=0;};
inline std::optional<OriginalNativeClearPlan> PlanOriginalNativeClearOperations(
    const OriginalNativeTargetGraph& graph,const xdk::RawCommand& cmd,uint32_t rt0) noexcept {
  if(cmd.kind!=xdk::CommandKind::ClearF || !cmd.captured_clear ||
     !cmd.captured_clear->flags || (cmd.captured_clear->flags&~0x3fu))return {};
  const auto flags=cmd.captured_clear->flags;
  // Actual USA menu frame 264 (489 draws): ClearF(0x30) with
  // RT0 detached and a 1024x1024 depth/stencil attachment. No color
  // allocation is consumed. The exact live DSV owns the clear.
  if(!rt0) {
    if((flags&~0x30u) || !cmd.captured_clear_targets ||
       cmd.captured_clear_targets->original_rt0_guest_object ||
       cmd.captured_clear_targets->original_color_extent)return {};
    const auto& live=*cmd.captured_clear_targets;
    const auto id=live.original_depth_guest_object;
    const auto extent=graph.extents.find(id);
    if(!graph.HasDepthImage(id) || extent==graph.extents.end() ||
       live.original_depth_extent!=extent->second ||
       !xdk::IsValidOriginalTargetClear(*cmd.captured_clear,extent->second.width,extent->second.height))return {};
    OriginalNativeClearPlan result{};
    result.operations[0]={id,*cmd.captured_clear};result.count=1;
    return result;
  }
  if(!graph.HasColor(rt0))return {};
  uint32_t count=1;
  if(flags&0xeu) {
    if(!cmd.captured_clear_targets || cmd.captured_clear_targets->original_rt0_guest_object!=rt0)return {};
    if(!VerifiedOriginalClearColorSlots(*cmd.captured_clear_targets,flags))return {};
    count=4u;
  }
  OriginalNativeClearPlan result{};
  for(uint32_t slot=0;slot<count;++slot) {
    const auto selected=slot==0 ? flags&0x31u : ((flags&(1u<<slot))?1u:0u);
    if(!selected)continue;
    const auto id=slot==0 ? rt0 : (*cmd.captured_clear_targets->original_color_attachments)[slot].guest_object;
    const auto extent=graph.extents.find(id);
    if(!graph.HasColor(id) || extent==graph.extents.end())return {};
    if(slot && (*cmd.captured_clear_targets->original_color_attachments)[slot].extent!=extent->second)return {};
    auto single=*cmd.captured_clear;single.flags=selected;
    if(!xdk::IsValidOriginalTargetClear(single,extent->second.width,extent->second.height))return {};
    result.operations[result.count++]={id,single};
  }
  return result.count?std::optional<OriginalNativeClearPlan>{result}:std::nullopt;
}
struct OriginalNativeMrtAttachments {
  std::array<uint32_t,4> owners{};
  std::array<NativeColorFormat,4> formats{};
  uint32_t count=0,samples=0;
};
inline std::optional<OriginalNativeMrtAttachments> PlanOriginalNativeMrtAttachments(
    const OriginalNativeTargetGraph& graph,const xdk::OriginalVsMatrices& live,
    uint32_t expected_count) noexcept {
  if(!graph.active() || expected_count<2u ||
     !VerifiedOriginalColorAttachmentPrefix(live,expected_count))return {};
  OriginalNativeMrtAttachments result{};
  result.count=expected_count;
  for(uint32_t slot=0;slot<result.count;++slot) {
    const auto& a=(*live.original_color_attachments)[slot];
    const auto id=a.guest_object;
    if(!graph.HasColor(id) || graph.HasDepth(id) || graph.HasResolve(id) ||
       id==graph.front_buffer)return {};
    const auto extent=graph.extents.find(id);
    const auto format=graph.color_formats.find(id);
    const auto samples=graph.sample_counts.find(id);
    if(extent==graph.extents.end() || extent->second!=*a.extent ||
       format==graph.color_formats.end() ||
       (format->second!=NativeColorFormat::Rgba8 && format->second!=NativeColorFormat::Rgba16Float &&
         format->second!=NativeColorFormat::GammaRgba16Unorm) ||
       samples==graph.sample_counts.end() ||
       (samples->second!=1u && samples->second!=2u && samples->second!=4u))return {};
    if(slot && result.samples!=samples->second)return {};
    result.samples=samples->second;
    result.owners[slot]=id;result.formats[slot]=format->second;
  }
  return result;
}
// The retail city post stack may require more than sixteen independent
// Resolve destinations. Keep each resource distinct, with a physical
// byte budget rather than lowering the scene to an incomplete subset.
inline constexpr size_t kMaxOriginalColorTargets=16;
inline constexpr size_t kMaxOriginalUnusedColorBindings=64;
// Track additional color slots independently of RT0. An active binding
// alone does not prove a write: the Draw's four-component masks and the
// exact ClearF/Resolve flags determine whether these images are consumed.
inline bool RecordUnusedUpperColorSelection(OriginalNativeTargetGraph& graph,uint32_t& bound_upper_slots,
    uint32_t slot,uint32_t id) {
  if(slot<1u || slot>3u)return false;
  const auto bit=1u<<slot;
  if(!id) {bound_upper_slots&=~bit;return true;}
  bound_upper_slots|=bit;
  graph.unused_upper_color_bindings.emplace(slot,id);
  return graph.unused_upper_color_bindings.size()<=kMaxOriginalUnusedColorBindings;
}
// Xenos RB_COLOR_MASK has four bits per color target. This is a negative
// admission test only: a nonzero mask for any additional bound target
// still needs the native MRT path. The pixel program's actual outputs
// are checked independently at pipeline preflight.
// OriginalUpperColorWritesDisabled is shared with the independent lifetime proof.
inline constexpr size_t kMaxOriginalDepthTargets=16;
inline constexpr size_t kMaxOriginalResolveTargets=32;
inline constexpr uint64_t kMaxOriginalSceneImageBytes=uint64_t{2}<<30;
inline bool OriginalTargetGraphFitsBudget(const OriginalNativeTargetGraph& graph,
    const native::FrameGeometry& frame,
    uint64_t budget=kMaxOriginalSceneImageBytes,bool open=false) noexcept {
  if(open && (graph.final_color || graph.front_buffer ||
      !graph.identical_color_backing.empty() || !graph.color_sample_relayouts.empty() ||
      !graph.depth_sample_relayouts.empty() || !graph.stencil_sample_relayouts.empty() ||
      !graph.uniform_color_relayouts.empty()))
    return false;
  if(!graph.active() || (!open && !graph.HasColor(graph.final_color)) ||
     graph.colors.size()>kMaxOriginalColorTargets ||
     graph.unused_color_bindings.size()>kMaxOriginalUnusedColorBindings ||
     graph.unused_upper_color_bindings.size()>kMaxOriginalUnusedColorBindings ||
     graph.depths.size()+graph.unused_depth_bindings.size()>kMaxOriginalDepthTargets ||
     graph.resolves.size()>kMaxOriginalResolveTargets)return false;
  for(const auto id:graph.unused_color_bindings)
    if(!id || id==graph.front_buffer || graph.HasColor(id) ||
       graph.HasDepth(id) || graph.HasResolve(id) ||
       graph.extents.contains(id) || graph.sample_counts.contains(id) ||
       graph.color_formats.contains(id))return false;
  for(const auto& [slot,id]:graph.unused_upper_color_bindings)
    if(slot<1u || slot>3u || !id)return false;
  uint64_t remaining=budget;
  const auto charge=[&](uint32_t id,bool depth,bool single_sample) {
    if(!id || !graph.extents.contains(id) || !graph.sample_counts.contains(id))return false;
    const auto size=graph.HostExtent(id,frame);
    const auto samples=single_sample?1u:graph.Samples(id,0);
    if(!size.width || !size.height || size.width>16384 || size.height>16384 ||
       (samples!=1 && samples!=2 && samples!=4 && samples!=8))return false;
    const auto format=graph.ColorFormat(id,NativeColorFormat::Unknown);
    if(!depth && format!=NativeColorFormat::Rgba8 &&
       format!=NativeColorFormat::Rgba16Float &&
       format!=NativeColorFormat::GammaRgba16Unorm)return false;
    const uint64_t bytes=uint64_t(size.width)*size.height*samples*
        (depth?8u:format==NativeColorFormat::Rgba8?4u:8u);
    if(bytes>remaining)return false;
    remaining-=bytes;
    return true;
  };
  const auto check_relayouts=[&](const auto& transfers,bool depth) {
    for(const auto& [dest,src]:transfers) {
      if(dest==src || !(depth ? graph.HasDepthImage(dest) && graph.HasDepthImage(src) :
          graph.HasColor(dest) && graph.HasColor(src)) ||
          (depth && graph.float24_depth_owners.contains(dest)!=graph.float24_depth_owners.contains(src)) ||
          (!depth && (graph.ColorFormat(dest,NativeColorFormat::Unknown)!=
                          graph.ColorFormat(src,NativeColorFormat::Unknown) ||
                      (graph.ColorFormat(dest,NativeColorFormat::Unknown)!=NativeColorFormat::Rgba8 &&
                       graph.ColorFormat(dest,NativeColorFormat::Unknown)!=NativeColorFormat::GammaRgba16Unorm))))return false;
      const auto a=graph.HostExtent(src,frame),b=graph.HostExtent(dest,frame);
      const auto sa=graph.Samples(src,0),sb=graph.Samples(dest,0);
      if(!((sa==1u && sb==4u && MatchesNativeFourSampleGrid({a.width,a.height},{b.width,b.height})) ||
           (sa==4u && sb==1u && MatchesNativeFourSampleGrid({b.width,b.height},{a.width,a.height}))))return false;
    }
    return true;
  };
  for(const auto id:graph.float24_depth_owners)
    if(!graph.HasDepthImage(id) || (graph.Samples(id,0)!=1u && graph.Samples(id,0)!=2u && graph.Samples(id,0)!=4u))return false;
  if(!check_relayouts(graph.color_sample_relayouts,false) ||
     !check_relayouts(graph.depth_sample_relayouts,true))return false;
  for(const auto& [dest,rgba]:graph.uniform_color_relayouts) {
    const auto transfer=graph.color_sample_relayouts.find(dest);
    if(transfer==graph.color_sample_relayouts.end() ||
       graph.ColorBacking(dest)!=dest ||
       graph.ColorBacking(transfer->second)!=transfer->second ||
       !IsNativeUniformClearColor(rgba))return false;
  }
  for(const auto id:graph.stencil_sample_relayouts)
    if(!graph.depth_sample_relayouts.contains(id))return false;
  for(const auto id:graph.native_sample_grid_owners)
    if((!graph.HasColor(id) && !graph.HasDepthImage(id)) || graph.Samples(id,0)!=4u ||
       !graph.extents.contains(id))return false;
  for(auto id:graph.colors) {
    const auto backing=graph.ColorBacking(id);
    if(backing!=id) {
      if(!graph.HasColor(backing) || graph.ColorBacking(backing)!=backing ||
         graph.ColorBacking(graph.final_color)!=backing ||
         !graph.extents.contains(id) || !graph.extents.contains(backing) ||
         graph.extents.at(id)!=graph.extents.at(backing) ||
         graph.Samples(id,0)!=1u || graph.Samples(backing,0)!=1u ||
         graph.ColorFormat(id,NativeColorFormat::Unknown)!=graph.ColorFormat(backing,NativeColorFormat::Unknown) ||
         (graph.ColorFormat(id,NativeColorFormat::Unknown)!=NativeColorFormat::Rgba8 &&
          graph.ColorFormat(id,NativeColorFormat::Unknown)!=NativeColorFormat::GammaRgba16Unorm))return false;
      continue;
    }
    if(!charge(id,false,false))return false;
  }
  for(auto id:graph.depths)if(!charge(id,true,false))return false;
  for(const auto& [dest,src]:graph.depth_resolves)
    if(!graph.HasResolve(dest) || !graph.HasDepthImage(src) || graph.Samples(src,0)!=1u ||
       graph.Samples(dest,0)!=1u || graph.HasColor(dest) || graph.HasDepth(dest) ||
       graph.color_formats.contains(dest) ||
       !graph.extents.contains(dest) || !graph.extents.contains(src) ||
       !graph.extents.at(dest).width || !graph.extents.at(dest).height ||
       graph.extents.at(dest).width>8192u || graph.extents.at(dest).height>8192u)return false;
  // Regional depth Resolve may copy into a separately sized atlas.
  // Source/destination dimensions and mapped copy phase are verified
  // independently by the command planner and executor. Charge each
  // actual destination allocation, not the source DSV's extent.
  for(const auto& [dest,src]:graph.additional_depth_resolve_sources)
    if(!graph.HasDepthResolve(dest) || !graph.HasDepthImage(src) || graph.HasFloat24DepthResolve(dest)!=graph.float24_depth_owners.contains(src) ||
       graph.Samples(src,0)!=1u || !graph.extents.contains(src))return false;
  for(auto id:graph.three_cascade_atlas_padding)
    if(!graph.HasDepthResolve(id) || graph.HasFloat24DepthResolve(id) || !graph.HasResolve(id) || !graph.extents.contains(id) ||
       graph.extents.at(id)!=xdk::OriginalSurfaceExtent{2048u,2048u})return false;
  for(auto id:graph.resolves) {
    if(!charge(id,graph.HasDepthResolve(id),true))return false;
    if(graph.HasFloat24DepthResolve(id)) {
      const auto size=graph.HostExtent(id,frame);
      const auto bytes=uint64_t(size.width)*size.height*4u;
      if(bytes>remaining)return false;
      remaining-=bytes;
    }
  }
  for(auto id:graph.partial_msaa_sources)
    if(!graph.HasColor(id) || graph.Samples(id,0)<=1)return false; // direct region Resolve, no scratch
  // The final scene has an additional single-sample image only for MSAA.
  if(!open && graph.Samples(graph.final_color,0)>1 && !charge(graph.final_color,false,true))return false;
  return true;
}
struct OriginalTargetContentState {
  // Source-authenticated contents retained by the same native target images.
  // Only a frame that reached the real host Present may publish this state.
  std::set<uint32_t> initialized_color,initialized_depth,initialized_stencil;
  std::map<std::pair<uint32_t,uint32_t>,OriginalClearCoverage> partial_clears;
  std::set<uint32_t> completed_resolves;
  std::map<uint32_t,OriginalClearCoverage> resolve_coverage;
  std::set<uint32_t> far_cleared_shadow_sources;
  std::map<uint32_t,uint32_t> shadow_atlas_tiles;
};
struct OriginalTargetContentHistory {
  bool valid=false;
  uint32_t device=0,guest_depth=0,samples=0;
  native::Size logical_screen{},physical{};
  NativeColorFormat color=NativeColorFormat::Unknown;
  NativeDepthFormat depth=NativeDepthFormat::Unknown;
  OriginalNativeTargetGraph graph;
  OriginalTargetContentState content;
};
struct VerifiedSceneFormat {
  NativeColorFormat color = NativeColorFormat::Unknown;
  NativeDepthFormat depth = NativeDepthFormat::Unknown;
  bool original_color_format_verified = false;
  bool original_depth_format_verified = false;
  VerifiedOriginalXdkScreen original_screen;
  OriginalNativeTargetGraph original_graph;
  OriginalFullColorOverwrites full_color_overwrites;
  OriginalTargetContentState target_content;
  bool inherited_target_content=false;
  // A per-source admission result, not an allocation identity or a GPU setting.
  bool original_independent_surface_epochs=false;
};
// Read genuine RB_COLOR0_INFO (0x2001), RB_DEPTH_INFO (0x2002) and
// RB_SURFACE_INFO (0x2000) from the SAME original game XDK Draw.
// This returns the actual GPU surface *formats* for the common supported
// RGBA8, RGBA16F and D24S8 cases. The guest frontbuffer/resolve and
// tiling ownership remain independent, mandatory XDK witnesses: never
// promote this format decoder alone to a permitted Vulkan Present.
inline bool OriginalDrawDepthAttachment(const OriginalNativeTargetGraph& graph,
    const xdk::OriginalVsMatrices& live) noexcept {
  if(graph.active() && xdk::HasOriginalDepthOnlyFramebuffer(live)) {
    const auto id=live.original_depth_guest_object;
    const auto size=graph.extents.find(id);
    return graph.HasDepthImage(id) && size!=graph.extents.end() &&
           size->second==*live.original_depth_extent && graph.Samples(id,0)!=0;
  }
  return graph.active() ? graph.HasCompatibleDepthImage(live.original_rt0_guest_object,
      live.original_depth_guest_object) : live.original_depth_guest_object!=0;
}
// The native render pass owns its attachment samples and physical grid.
// Do not inherit a material's cached PSO sample count, or use a console
// surface register as the allocation descriptor. A graph without a native
// owner must stay on the separately validated compatibility path.
inline std::optional<uint32_t> PlanOriginalNativePipelineSamples(
    const OriginalNativeTargetGraph& graph,const xdk::OriginalVsMatrices& live,
    uint32_t count,const native::FrameGeometry* frame=nullptr) noexcept {
  if(!graph.active() || !live.original_guest_device || count>4u)return {};
  uint32_t samples=0;
  xdk::OriginalSurfaceExtent logical{};
  native::Size host{};
  const auto check=[&](uint32_t owner,const std::optional<xdk::OriginalSurfaceExtent>& extent,
      const std::optional<xdk::OriginalSurfaceObject>& description,bool depth) {
    if(!owner || !extent || !extent->width || !extent->height ||
       (depth ? !graph.HasDepthImage(owner) : !graph.HasColor(owner)))return false;
    const auto size=graph.extents.find(owner);
    const auto n=graph.Samples(owner,0u);
    if(size==graph.extents.end() || size->second!=*extent ||
       (n!=1u && n!=2u && n!=4u))return false;
    uint32_t encoding=0;
    if(depth)encoding=graph.float24_depth_owners.contains(owner)?1u:0u;
    else {
      const auto format=graph.ColorFormat(owner,NativeColorFormat::Unknown);
      if(format!=NativeColorFormat::Rgba8 && format!=NativeColorFormat::Rgba16Float &&
         format!=NativeColorFormat::GammaRgba16Unorm)return false;
      encoding=XenosColorEncodingFromNative(format);
    }
    if(description && !xdk::MatchesLogicalSurface(*description,owner,*extent,n,encoding,depth))return false;
    if(samples && (samples!=n || logical!=*extent))return false;
    if(frame) {
      const auto physical=graph.HostExtent(owner,*frame);
      if(!physical.width || !physical.height ||
         (samples && (host.width!=physical.width || host.height!=physical.height)))return false;
      host=physical;
    }
    samples=n;logical=*extent;
    return true;
  };
  if(count) {
    if(count>1u && !VerifiedOriginalColorAttachmentPrefix(live,count))return {};
    if(live.original_color_attachments) {
      const auto& slots=*live.original_color_attachments;
      if(slots[0].guest_object!=live.original_rt0_guest_object || slots[0].extent!=live.original_color_extent)return {};
      for(uint32_t slot=0;slot<count;++slot) {
        const auto& a=slots[slot];
        if(!check(a.guest_object,a.extent,a.description,false))return {};
      }
    } else if(count!=1u || !check(live.original_rt0_guest_object,live.original_color_extent,{},false))return {};
  } else if(!xdk::HasOriginalDepthOnlyFramebuffer(live))return {};
  const bool depth_bound=OriginalDrawDepthAttachment(graph,live);
  if(!count && !depth_bound)return {};
  if(depth_bound && !check(live.original_depth_guest_object,live.original_depth_extent,
                           live.original_depth_description,true))return {};
  return samples?std::optional<uint32_t>{samples}:std::nullopt;
}
struct OriginalSourceTargetFormat {
  VerifiedSceneFormat format;
  uint32_t samples=0;
};
inline std::optional<OriginalTargetContentHistory> CapturePresentedOriginalTargetContent(
    const VerifiedSceneFormat& format,native::Size logical,native::Size physical,
    uint32_t samples) {
  const auto& screen=format.original_screen;
  const auto& graph=format.original_graph;
  if(!screen.exact_guest_to_native_targets_verified ||
     !screen.final_resolve_to_front_buffer_verified ||
     !screen.guest_device || !screen.guest_rt0 || !screen.guest_front_buffer ||
     !samples || !logical.width || !logical.height || !physical.width || !physical.height ||
     !graph.active() || graph.final_color!=screen.guest_rt0 ||
     graph.front_buffer!=screen.guest_front_buffer ||
     graph.Samples(graph.final_color,samples)!=samples)
    return {};
  OriginalTargetContentHistory history{};
  history.valid=true;
  history.device=screen.guest_device;
  history.guest_depth=screen.guest_depth;
  history.samples=samples;
  history.logical_screen=logical;
  history.physical=physical;
  history.color=format.color;
  history.depth=format.depth;
  history.graph=graph;
  history.content=format.target_content;
  return history;
}
template<class Map>
inline bool SameOriginalTargetMapExceptFront(const Map& a,const Map& b,
    uint32_t front_a,uint32_t front_b) noexcept {
  size_t left=0,right=0;
  for(const auto& [id,value]:a) {
    if(id==front_a)continue;
    ++left;
    const auto found=b.find(id);
    if(found==b.end() || id==front_b || found->second!=value)return false;
  }
  for(const auto& [id,_]:b)if(id!=front_b)++right;
  return left==right;
}
inline bool HasCompatibleOriginalTargetContentPrefix(
    const OriginalTargetContentHistory& prior,uint32_t device,
    native::Size logical,native::Size physical,
    const OriginalNativeTargetGraph& graph,
    const std::set<uint32_t>& declared_resolves) noexcept {
  if(!prior.valid || !device || prior.device!=device ||
     prior.logical_screen.width!=logical.width ||
     prior.logical_screen.height!=logical.height ||
     prior.physical.width!=physical.width || prior.physical.height!=physical.height ||
     !graph.active() || !graph.final_color || !graph.front_buffer ||
     prior.graph.colors!=graph.colors || prior.graph.depths!=graph.depths ||
     prior.graph.first_color!=graph.first_color ||
     prior.graph.first_depth!=graph.first_depth ||
     prior.guest_depth!=(graph.depths.empty()?0u:graph.depths.front()) ||
     prior.graph.resolves.size()!=declared_resolves.size() ||
     !std::equal(prior.graph.resolves.begin(),prior.graph.resolves.end(),declared_resolves.begin()) ||
     prior.graph.identical_color_backing!=graph.identical_color_backing ||
     prior.graph.color_sample_relayouts!=graph.color_sample_relayouts ||
     prior.graph.depth_sample_relayouts!=graph.depth_sample_relayouts ||
     prior.graph.float24_depth_owners!=graph.float24_depth_owners ||
     prior.graph.partial_msaa_sources!=graph.partial_msaa_sources ||
     prior.graph.native_sample_grid_owners!=graph.native_sample_grid_owners ||
     prior.graph.stencil_sample_relayouts!=graph.stencil_sample_relayouts ||
     prior.graph.color_resolve_sources!=graph.color_resolve_sources ||
     prior.graph.depth_resolves!=graph.depth_resolves ||
     prior.graph.additional_depth_resolve_sources!=graph.additional_depth_resolve_sources ||
     prior.graph.three_cascade_atlas_padding!=graph.three_cascade_atlas_padding ||
     prior.graph.unused_color_bindings!=graph.unused_color_bindings ||
     prior.graph.unused_upper_color_bindings!=graph.unused_upper_color_bindings ||
     prior.graph.unused_depth_bindings!=graph.unused_depth_bindings)
    return false;
  if(!SameOriginalTargetMapExceptFront(prior.graph.extents,graph.extents,
       prior.graph.front_buffer,graph.front_buffer) ||
     !SameOriginalTargetMapExceptFront(prior.graph.color_formats,graph.color_formats,
       prior.graph.front_buffer,graph.front_buffer) ||
     !SameOriginalTargetMapExceptFront(prior.graph.sample_counts,graph.sample_counts,
       prior.graph.front_buffer,graph.front_buffer))return false;
  const auto front_extent_a=prior.graph.extents.find(prior.graph.front_buffer);
  const auto front_extent_b=graph.extents.find(graph.front_buffer);
  if((front_extent_a==prior.graph.extents.end())!=(front_extent_b==graph.extents.end()) ||
     (front_extent_a!=prior.graph.extents.end() && front_extent_a->second!=front_extent_b->second))
    return false;
  const auto final_extent_a=prior.graph.extents.find(prior.graph.final_color);
  const auto final_extent_b=graph.extents.find(graph.final_color);
  const auto final_format_a=prior.graph.color_formats.find(prior.graph.final_color);
  const auto final_format_b=graph.color_formats.find(graph.final_color);
  const auto final_samples_a=prior.graph.sample_counts.find(prior.graph.final_color);
  const auto final_samples_b=graph.sample_counts.find(graph.final_color);
  const auto depth_format=graph.depths.empty()?NativeDepthFormat::None:
      graph.DepthFormat(graph.depths.front(),NativeDepthFormat::D24S8);
  return final_extent_a!=prior.graph.extents.end() &&
      final_extent_b!=graph.extents.end() && final_extent_a->second==final_extent_b->second &&
      final_format_a!=prior.graph.color_formats.end() &&
      final_format_b!=graph.color_formats.end() && final_format_a->second==final_format_b->second &&
      final_samples_a!=prior.graph.sample_counts.end() &&
      final_samples_b!=graph.sample_counts.end() && final_samples_a->second==final_samples_b->second &&
      prior.samples==final_samples_b->second && prior.color==final_format_b->second &&
      prior.depth==depth_format;
}
inline bool MatchesPresentedOriginalTargetContent(
    const OriginalTargetContentHistory& prior,const VerifiedSceneFormat& current,
    native::Size logical,native::Size physical,uint32_t samples) noexcept {
  const auto& graph=current.original_graph;
  return prior.valid && graph.active() &&
      prior.device==current.original_screen.guest_device &&
      prior.guest_depth==current.original_screen.guest_depth &&
      prior.logical_screen.width==logical.width &&
      prior.logical_screen.height==logical.height &&
      prior.physical.width==physical.width && prior.physical.height==physical.height &&
      prior.samples==samples && prior.color==current.color && prior.depth==current.depth &&
      SameOriginalTargetStorage(prior.graph,graph);
}

class PresentedOriginalTargetContentStore final {
 public:
  const OriginalTargetContentHistory* Get() const noexcept {
    return history_ ? &*history_ : nullptr;
  }
  void Reset() noexcept { history_.reset(); }
  // Call only after the native executor has completed the original Present.
  // Any failed/ambiguous submission invalidates the retained image contents.
  bool RecordAfterPresent(bool presented,const VerifiedSceneFormat& format,
      native::Size logical,native::Size physical,uint32_t samples) noexcept {
    if(!presented) { Reset(); return false; }
    try {
      auto captured=CapturePresentedOriginalTargetContent(
          format,logical,physical,samples);
      if(!captured) { Reset(); return false; }
      history_=std::move(*captured);
      return true;
    } catch(...) {
      Reset();
      return false;
    }
  }
 private:
  std::optional<OriginalTargetContentHistory> history_;
};

inline std::optional<OriginalSourceTargetFormat>
ResolveOriginalXdkSurfaceFormats(
    const xdk::OriginalVsMatrices& guest,
    const xdk::OriginalXdkFixedGraphicsState& registers,
    bool depth_consumed=true,bool allow_float24_msaa_storage=false) noexcept {
  if(!guest.original_guest_device || !guest.original_rt0_guest_object ||
     registers.original_guest_device!=guest.original_guest_device)
    return std::nullopt;
  const auto surface=registers.ReadOriginalXenosRegister(0x2000u);
  const auto color=registers.ReadOriginalXenosRegister(0x2001u);
  const auto depth=registers.ReadOriginalXenosRegister(0x2002u);
  if(!surface || !color || !depth)return std::nullopt;
  const uint32_t msaa=(*surface>>16u)&3u;
  if(msaa>2u)return std::nullopt;
  uint32_t color_code=(*color>>16u)&15u;
  uint32_t depth_code=(*depth>>16u)&1u;
  uint32_t samples=1u<<msaa;
  // Native allocation is described by the resource object, not a
  // console backing address. On the transitional import path compare
  // its logical format/sample properties with the current draw shadow.
  // Fixtures without captured objects retain the original decoder.
  if(guest.original_color_attachments) {
    const auto& rt0=(*guest.original_color_attachments)[0];
    if(rt0.description) {
      if(!guest.original_color_extent ||
         !xdk::MatchesLogicalSurface(*rt0.description,guest.original_rt0_guest_object,
             *guest.original_color_extent,samples,color_code,false))return std::nullopt;
      samples=rt0.description->samples;
      color_code=rt0.description->color_encoding;
    }
  }
  if(depth_consumed && guest.original_depth_guest_object && guest.original_depth_description) {
    if(!guest.original_depth_extent ||
       !xdk::MatchesLogicalSurface(*guest.original_depth_description,guest.original_depth_guest_object,
           *guest.original_depth_extent,samples,depth_code,true))return std::nullopt;
    depth_code=guest.original_depth_description->depth_encoding;
  }
  OriginalSourceTargetFormat result{};
  // Xbox original color format 1 is GAMMA, not RGBA8 linear.
  // 7 is true FP16x4; 0 is UNORM8x4. Other original Xenos formats
  // (10:10:10:2, signed FP10, 16:16 etc.) require explicit conversion.
  result.format.color=NativeColorFormatFromXenos(color_code);
  if(result.format.color==NativeColorFormat::Unknown)return std::nullopt;
  if(guest.original_depth_guest_object && depth_consumed) {
    // Multisampled storage is independent of shader execution. The graph
    // planner authenticates the attachment here; the immutable pixel
    // module/PSO preflight independently rejects implicit float24 MSAA.
    if(depth_code && msaa && !allow_float24_msaa_storage)return std::nullopt;
    result.format.depth=depth_code?NativeDepthFormat::D24FS8:NativeDepthFormat::D24S8;
  } else {
    result.format.depth=NativeDepthFormat::None;
  }
  result.format.original_color_format_verified=true;
  // A color-only pass has not authenticated the retained depth format.
  // The graph will authenticate it separately if a later command uses it.
  result.format.original_depth_format_verified=
      depth_consumed || !guest.original_depth_guest_object;
  result.format.original_screen.guest_device=guest.original_guest_device;
  result.format.original_screen.guest_rt0=guest.original_rt0_guest_object;
  result.format.original_screen.guest_depth=guest.original_depth_guest_object;
  result.samples=samples;
  // Deliberately do not set exact_guest_to_native_targets_verified,
  // final_resolve_to_front_buffer_verified or
  // original_tiling_has_no_host_aliases_verified.
  return result;
}
// Build the actual ordered same-extent target graph from XDK command and
// per-Draw device state. No PM4 packet, EDRAM tile or guessed resource hash.
// Different extents/formats, depth resolves and partial resolves still
// require independent source descriptor evidence.
// Both shader stages read the same native target graph. An intermediate
// image is readable only after its original Resolve in this frame.
struct OriginalSampledTargetFailure {
  const char* reason=nullptr;
  uint32_t slot=UINT32_MAX,object=0,mask=0,valid=0;
  uint32_t fetch_width=0,fetch_height=0,fetch_dimension=0,fetch_depth=0;
  uint32_t resolve_width=0,resolve_height=0;
  bool declared=false,completed=false;
};
template<size_t N>
inline bool OriginalSampledTargetsReady(uint32_t mask,uint32_t valid,
    const std::array<uint32_t,N>& objects,
    const std::array<std::array<uint32_t,6>,N>& fetches,
    const std::set<uint32_t>& colors,const std::set<uint32_t>& depths,
    const std::set<uint32_t>& declared_resolves,const std::set<uint32_t>& completed_resolves,
    const std::map<uint32_t,xdk::OriginalSurfaceExtent>& extents,
    OriginalSampledTargetFailure* witness=nullptr) {
  static_assert(N>0 && N<32);
  if(witness)*witness={};
  const auto fail=[&](const char* reason,size_t slot) {
    if(witness) {
      witness->reason=reason;witness->mask=mask;witness->valid=valid;
      if(slot<N) {
        witness->slot=static_cast<uint32_t>(slot);witness->object=objects[slot];
        witness->declared=declared_resolves.contains(objects[slot]);
        witness->completed=completed_resolves.contains(objects[slot]);
        if(valid&(1u<<slot)) {
          const auto& fetch=fetches[slot];
          witness->fetch_width=(fetch[2]&8191u)+1u;
          witness->fetch_height=((fetch[2]>>13)&8191u)+1u;
          witness->fetch_dimension=(fetch[5]>>9)&3u;
          witness->fetch_depth=fetch[2]>>26;
        }
        if(const auto extent=extents.find(objects[slot]);extent!=extents.end()) {
          witness->resolve_width=extent->second.width;witness->resolve_height=extent->second.height;
        }
      }
    }
    return false;
  };
  if(mask&~((uint32_t{1}<<N)-1u))return fail("sample mask out of range",N);
  for(size_t slot=0;slot<N;++slot) {
    if(!(mask&(1u<<slot)))continue;
    const auto texture=objects[slot];
    if(!texture)return fail("null texture object",slot);
    if(colors.contains(texture))return fail("color surface alias",slot);
    if(depths.contains(texture))return fail("depth surface alias",slot);
    if(!declared_resolves.contains(texture))continue;
    if(!completed_resolves.contains(texture))return fail("resolve not completed",slot);
    if(!(valid&(1u<<slot)))return fail("missing texture fetch",slot);
    const auto extent=extents.find(texture);
    if(extent==extents.end())return fail("missing resolve extent",slot);
    const auto& fetch=fetches[slot];
    if((fetch[5]>>9&3u)!=1u || (fetch[2]>>26))return fail("unsupported fetch dimension",slot);
    if((fetch[2]&8191u)+1u!=extent->second.width ||
       ((fetch[2]>>13)&8191u)+1u!=extent->second.height)return fail("resolve extent differs",slot);
  }
  return true;
}
// Only a texture slot consumed by the authentic shader can establish
// the sampled depth destination layout. Unused retained TFETCH slots
// are not current shader inputs and must not veto an independent copy.
template<size_t N>
inline void ObserveOriginalDepthResolveExtent(uint32_t destination,uint32_t sampled,
    uint32_t valid,const std::array<uint32_t,N>& objects,
    const std::array<std::array<uint32_t,6>,N>& fetches,
    std::optional<xdk::OriginalSurfaceExtent>& found,bool& conflict,uint32_t expected_format=22u) noexcept {
  static_assert(N>0 && N<32);
  for(size_t slot=0;slot<N;++slot) {
    if(!(sampled&(1u<<slot)) || objects[slot]!=destination)continue;
    const auto& fetch=fetches[slot];
    if(!(valid&(1u<<slot)) || (fetch[5]>>9&3u)!=1u ||
       (fetch[2]>>26) || (fetch[1]&63u)!=expected_format) {
      conflict=true;continue;
    }
    const xdk::OriginalSurfaceExtent extent{(fetch[2]&8191u)+1u,
        ((fetch[2]>>13)&8191u)+1u};
    if(found && *found!=extent)conflict=true;
    else found=extent;
  }
}
// Attachment initialization is a dependency of the actual operation,
// not simply of an enabled attachment. NEVER/ALWAYS depth comparisons
// do not observe the previous depth value. Stencil with a constant
// comparison and independent operations likewise needs no old value.
// Keep the existing initialization state: these are NOT full clears.
// OriginalDepthReadsPrior is shared with the independent lifetime proof.
// Stencil/depth pass and read predicates are shared with the independent importer.
// OriginalColorReadsPrior is shared with the independent surface importer.

// Fixed-function half of a full-image overwrite proof. Shader writes and
// exact clip-space geometry are independently verified by the live producer.
inline bool OriginalFullColorOverwriteState(const xdk::OriginalVsMatrices& live,
    const xdk::OriginalXdkFixedGraphicsState& fixed,bool rect_list=false) noexcept {
  if(!live.original_color_extent || !live.raster ||
     live.original_guest_device!=fixed.original_guest_device ||
     !native::CoversFullRaster(*live.raster,
         {live.original_color_extent->width,live.original_color_extent->height}))return false;
  const auto mask=fixed.ReadOriginalXenosRegister(0x2104u);
  const auto depth=fixed.ReadOriginalXenosRegister(0x2200u);
  const auto color=fixed.ReadOriginalXenosRegister(0x2202u);
  auto raster=fixed.ReadOriginalXenosRegister(0x2205u);
  const auto clip=fixed.ReadOriginalXenosRegister(0x2204u);
  const auto surface=fixed.ReadOriginalXenosRegister(0x2000u);
  if(!mask || !depth || !color || !raster || !clip || !surface)return false;
  if(rect_list)*raster=xdk::ReferenceRectRasterWord(*raster);
  const auto effective=EffectiveOriginalColorWriteMask(live,*mask);
  // The independently verified fullscreen geometry covers all native
  // sample positions, not only pixel centers. The actual PSO must keep
  // SampleMask all ones, and the shader proof rejects coverage exports.
  // Alpha-to-coverage, rejecting tests and partial masks still fail.
  return effective && *effective==15u && !OriginalColorReadsPrior(fixed,0u) &&
      (!(*depth&3u) || live.original_depth_guest_object) &&
      OriginalStencilCannotReject(fixed,*depth) && (!(*depth&2u) || ((*depth>>4u)&7u)==7u) &&
      !(*color&16u) && (!(*color&8u) || (*color&7u)==7u) &&
      !(*raster&3u) && !(*raster&(3u<<3u)) && !(*raster&(7u<<11u)) &&
      (rect_list || !xdk::RectPerspectiveDisabled(*raster)) && !(*clip&0x3fu) && ((*surface>>16u)&3u)<=2u;
}
// A continuous empty intersection remains empty at any positive native
// scale, including the independently fitted HUD viewport. Unlike a
// rounded zero-pixel rectangle at the original resolution, it cannot
// acquire fragments at a higher output resolution.
inline bool OriginalRasterHasNoCoverage(const xdk::OriginalRasterWindow& v,
    xdk::OriginalSurfaceExtent extent) noexcept {
  if(!extent.width || !extent.height || !std::isfinite(v.x) ||
     !std::isfinite(v.y) || !std::isfinite(v.width) ||
     !std::isfinite(v.height) || v.width<0.f || v.height<0.f)return false;
  double left=std::max(0.0,double(v.x)),top=std::max(0.0,double(v.y));
  double right=std::min(double(extent.width),double(v.x)+double(v.width));
  double bottom=std::min(double(extent.height),double(v.y)+double(v.height));
  if(v.scissor_enabled) {
    left=std::max(left,double(v.scissor[0]));
    top=std::max(top,double(v.scissor[1]));
    right=std::min(right,double(v.scissor[2]));
    bottom=std::min(bottom,double(v.scissor[3]));
  }
  return right<=left || bottom<=top;
}
// Optional private QA witness. Never participates in acceptance.
// Only derived metadata and the source identity, never shader bytecode
// or original constant values, are exported by the private recorder.
struct OriginalProjectionFailureDetails {
  struct MatrixCandidate {
    uint32_t index=UINT32_MAX,count=0;
    bool reads_all=false,complete=false,pixel_space=false;
    uint32_t perspective_convention=0;
  };
  std::array<uint8_t,32> vertex_digest{};
  bool static_clip=false,unit_w_program=false,unit_w_geometry=false;
  bool pixel_ui=false,complete_float_banks=false;
  std::array<MatrixCandidate,2> candidates{};
};
struct OriginalTargetFailureWitness {
  const char* phase="validate";
  size_t command=SIZE_MAX;
  uint32_t draw=UINT32_MAX,rt0=0,depth=0;
  bool depth_known=false,color_ready=false,depth_ready=false,stencil_ready=false;
  std::optional<OriginalProjectionFailureDetails> projection;
  OriginalSampledTargetFailure sampled_target;
};

// A fixed rejection label never contains private resource addresses or data.
namespace target_planning_detail {
// For an open prefix the logical screen must be known independently of
// the pending Present. Never infer it from the last arbitrary command.
struct OpenScreen {uint32_t device=0,front=0;};
inline std::optional<OriginalSourceTargetFormat> Plan(
    const xdk::Frame& source,uint32_t width,uint32_t height,
    const char** rejection,const OriginalFullColorOverwrites* overwrites,
    OriginalTargetFailureWitness* witness,native::Size physical,
    std::optional<OpenScreen> open={},
  const OriginalTargetContentHistory* previous_content=nullptr) {
  if(witness)*witness={};
  if(rejection)*rejection=nullptr;
  const auto reject=[&](const char* reason)->std::optional<OriginalSourceTargetFormat> {
    if(rejection)*rejection=reason;
    return {};
  };
  // With no requested source extent, the terminal authenticated Resolve
  // defines the logical screen. This does not determine physical pixels:
  // PlanFrame uses the native swapchain independently. Existing callers
  // may still enforce a known source extent explicitly.
  if(bool(width)!=bool(height) || bool(physical.width)!=bool(physical.height) ||
     (physical.width && !display::IsSupportedHostSize(physical.width,physical.height)))
    return reject("invalid requested extent");
  if(open) {
    if(!width || !height || width>8192u || height>8192u || !physical.width ||
       !open->device ||
       !xdk::ValidateOriginalOpenCommandTimeline(source))
      return reject("invalid open prefix or independent screen identity");
  } else if(!xdk::ValidateOriginalCommandTimeline(source))return reject("invalid command timeline");
  OriginalSourceTargetFormat output{};
  if(overwrites && overwrites->frame==source.sequence)output.format.full_color_overwrites=*overwrites;
  auto& graph=output.format.original_graph;
  auto& screen=output.format.original_screen;
  std::set<uint32_t> colors,depths,resolve_destinations;
  struct DeferredDepth {
    uint32_t object;
    std::optional<xdk::OriginalSurfaceExtent> extent;
  };
  std::vector<DeferredDepth> deferred_depth;
  const bool independent_epochs=open ?
      HasIndependentOriginalOpenSurfaceEpochs(source,open->device,open->front,
          &output.format.full_color_overwrites,OriginalFullColorOverwriteState) :
      HasIndependentOriginalSurfaceEpochs(source,&output.format.full_color_overwrites,
          OriginalFullColorOverwriteState);
  // The open path cannot depend on a future EDRAM handoff, terminal
  // backing equivalence, or a later change of sample-grid ownership.
  if(open && !independent_epochs)return reject("open prefix lacks independent surface lifetimes");
  output.format.original_independent_surface_epochs=independent_epochs;
  OriginalSharedColorEvidence shared_color_evidence;
  auto register_extent=[&](uint32_t id,xdk::OriginalSurfaceExtent size) {
    if(!id || !size.width || !size.height || size.width>8192u || size.height>8192u)return false;
    const auto [it,inserted]=graph.extents.emplace(id,size);
    return inserted || it->second==size;
  };
  auto register_samples=[&](uint32_t id,uint32_t count) {
    const auto [it,inserted]=graph.sample_counts.emplace(id,count);
    return inserted || it->second==count;
  };
  std::map<uint32_t,NativeDepthFormat> depth_encoding_witnesses;
  auto register_depth=[&](uint32_t id,NativeDepthFormat format) {
    if(!id || (format!=NativeDepthFormat::D24S8 && format!=NativeDepthFormat::D24FS8))return false;
    const auto [it,inserted]=depth_encoding_witnesses.emplace(id,format);
    if(!inserted && it->second!=format)return false;
    if(format==NativeDepthFormat::D24FS8)graph.float24_depth_owners.insert(id);
    return true;
  };
  auto register_color=[&](uint32_t id,NativeColorFormat format) {
    const auto [it,inserted]=graph.color_formats.emplace(id,format);
    return inserted || it->second==format;
  };
  // If the depth destination is bound by the original game, its exact
  // live texture-fetch descriptor proves the allocation extent independently
  // of the DSV. Never infer a larger shadow atlas from the RECT/POINT alone.
  const auto observed_depth_destination=[&](const xdk::RawCommand& resolve,uint32_t expected_format,bool& conflict)
      ->std::optional<xdk::OriginalSurfaceExtent> {
    std::optional<xdk::OriginalSurfaceExtent> found;
    if(const auto& live=resolve.captured_resolve_destination) {
      if(live->object!=resolve.gpr[3] || live->format!=expected_format ||
         !live->width || !live->height || live->width>8192u || live->height>8192u) {
        conflict=true;return {};
      }
      found=xdk::OriginalSurfaceExtent{live->width,live->height};
    }
    // A live descriptor suffices for allocation in the open path. Later
    // actual shader reads, when available, still verify format/extent.
    const auto first=static_cast<size_t>(&resolve-source.commands.data())+1u;
    for(size_t i=first;i<source.commands.size();++i) {
      const auto& cmd=source.commands[i];
      if(cmd.draw_ordinal==UINT32_MAX)continue;
      const auto& draw=source.calls[cmd.draw_ordinal];
      if(!draw.observed_vs_matrices || !draw.observed_shader_constants)continue;
      const auto& live=*draw.observed_vs_matrices;
      const auto& regs=*draw.observed_shader_constants;
      if(draw.observed_live_pixel_shader_header &&
         draw.observed_live_pixel_shader_header->pixel_sampling)
        ObserveOriginalDepthResolveExtent(resolve.gpr[3],
            draw.observed_live_pixel_shader_header->pixel_sampling->sampled_slots,
            regs.valid_pixel_fetch,live.original_texture_guest_objects,regs.pixel_fetch,found,conflict,expected_format);
      if(draw.observed_live_vertex_shader_header &&
         draw.observed_live_vertex_shader_header->vertex_sampling)
        ObserveOriginalDepthResolveExtent(resolve.gpr[3],
            draw.observed_live_vertex_shader_header->vertex_sampling->sampled_slots,
            regs.valid_vertex_fetch,live.original_vertex_texture_guest_objects,regs.vertex_fetch,found,conflict,expected_format);
    }
    return found;
  };
  const char* surface_failure=nullptr;
  const auto register_targets=[&](const xdk::OriginalVsMatrices& state,
      const xdk::OriginalXdkFixedGraphicsState& fixed,const xdk::RawDraw* draw,bool depth_consumed,uint32_t clear_flags=0u) {
    const auto fail=[&](const char* why){surface_failure=why;return false;};
    surface_failure=nullptr;
    if(!state.original_rt0_guest_object) {
      const bool operation=draw ?
          xdk::MatchesOriginalDetachedDepthDraw(*draw) :
          (clear_flags && !(clear_flags&~0x30u));
      if(!operation || !depth_consumed ||
         !state.original_guest_device || fixed.original_guest_device!=state.original_guest_device ||
         state.original_color_extent || !state.original_depth_guest_object ||
         !state.original_depth_extent)
        return fail("detached RT0 lacks verified depth-only Draw or ClearF");
      const auto surface=fixed.ReadOriginalXenosRegister(0x2000u);
      const auto depth=fixed.ReadOriginalXenosRegister(0x2002u);
      const auto extent=*state.original_depth_extent;
      const bool independent_storage=independent_epochs && state.original_depth_description &&
          xdk::ReadIndependentLogicalSurfaceShape(*state.original_depth_description,
              state.original_depth_guest_object,extent,true,surface,depth).has_value();
      if(!surface || !depth || ((*surface>>16u)&3u)>2u ||
         (((*depth>>16u)&1u) && draw) ||
         (!independent_storage && (*surface&0x3fffu)<extent.width))
        return fail("detached depth surface format, pitch or samples unsupported");
      if(draw && (!state.raster || !native::MapRasterWindow(*state.raster,
          {extent.width,extent.height},{0,0,extent.width,extent.height})))
        return fail("original depth-only viewport or depth range invalid");
      const auto samples=1u<<((*surface>>16u)&3u);
      if(state.original_depth_description &&
         !xdk::MatchesLogicalSurface(*state.original_depth_description,state.original_depth_guest_object,
             extent,samples,(*depth>>16u)&1u,true))
        return fail("detached native depth description differs from source draw");
      if(!output.samples) {
        output.samples=samples;
        screen.guest_device=state.original_guest_device;
        graph.first_color=0;
        graph.first_depth=state.original_depth_guest_object;
      }
      if(screen.guest_device!=state.original_guest_device ||
         !register_extent(state.original_depth_guest_object,extent) ||
         !register_samples(state.original_depth_guest_object,samples) ||
         !register_depth(state.original_depth_guest_object,((*depth>>16u)&1u)?NativeDepthFormat::D24FS8:NativeDepthFormat::D24S8))
        return fail("detached depth owner, extent, samples or encoding changed");
      depths.insert(state.original_depth_guest_object);
      output.format.depth=NativeDepthFormat::D24S8;
      // A depth-only pass cannot establish identical color backing.
      shared_color_evidence.Invalidate();
      return true;
    }
    const auto format=ResolveOriginalXdkSurfaceFormats(state,fixed,depth_consumed,true);
    const auto mask=fixed.ReadOriginalXenosRegister(0x2104u);
    const auto surface=fixed.ReadOriginalXenosRegister(0x2000u);
    if(!format || !surface)return fail("original target color/depth format or samples unsupported");
    // Upper component masks are not MRT bindings. The actual SetRenderTarget
    // commands still forbid unsupported MRT; frame preflight separately
    // checks the exact compiled fragment interface for upper write masks.
    if(draw && (!mask || (*mask&~0xffffu)))return fail("original target color mask contains reserved bits");
    if(!state.original_color_extent ||
       !register_extent(state.original_rt0_guest_object,*state.original_color_extent))
      return fail("original color attachment extent unavailable or inconsistent");
    const auto extent=*state.original_color_extent;
    // Independently initialized attachments allocate ordinary native
    // images from the authentic wrapper. The console pitch only belongs
    // to the legacy physical-content handoff proof, never native storage.
    const auto& slots=state.original_color_attachments;
    const bool independent_storage=independent_epochs && slots &&
        (*slots)[0].guest_object==state.original_rt0_guest_object &&
        (*slots)[0].extent==state.original_color_extent && (*slots)[0].description &&
        xdk::ReadIndependentLogicalSurfaceShape(*(*slots)[0].description,
            state.original_rt0_guest_object,extent,false,surface,
            fixed.ReadOriginalXenosRegister(0x2001u)).has_value();
    if(!independent_storage && (*surface&0x3fffu)<extent.width)
      return fail("original surface pitch smaller than attachment");
    if(draw && (!state.raster ||
        !native::MapRasterWindow(*state.raster,{extent.width,extent.height},
                                               {0,0,extent.width,extent.height})))
      return fail("original viewport or depth range invalid");
    if(!output.samples) {
      output.samples=format->samples;output.format.color=format->format.color;
      output.format.depth=NativeDepthFormat::None;
      screen.guest_device=state.original_guest_device;
      graph.first_color=state.original_rt0_guest_object;
      graph.first_depth=state.original_depth_guest_object;
    }
    if(screen.guest_device!=state.original_guest_device ||
       !register_samples(state.original_rt0_guest_object,format->samples) ||
       !register_color(state.original_rt0_guest_object,format->format.color))
      return fail("original color device/format/sample ownership changed");
    colors.insert(state.original_rt0_guest_object);
    if(!independent_epochs)shared_color_evidence.Observe(state,fixed,format->samples,
        format->format.color==NativeColorFormat::Rgba8,depth_consumed,clear_flags);
    if(draw || (clear_flags&0xeu)) {
      const auto count=draw ? OriginalDrawColorAttachmentCount(state,*mask) :
          VerifiedOriginalClearColorSlots(state,clear_flags) ? std::optional<uint32_t>{4u} : std::nullopt;
      if(!count)return fail("unverified original MRT binding");
      for(uint32_t slot=1;slot<*count;++slot) {
        if(!draw && !(clear_flags&(1u<<slot)))continue;
        const auto& a=(*state.original_color_attachments)[slot];
        const auto color=xdk::ReadOriginalColorSlotState(fixed,slot);
        if(!color || !a.extent)return fail("missing MRT format or extent");
        if(a.description && !xdk::MatchesLogicalSurface(*a.description,a.guest_object,
            *a.extent,format->samples,color->format,false))
          return fail("MRT logical image description differs from source draw");
        const auto native_format=NativeColorFormatFromXenos(color->format);
        if(native_format==NativeColorFormat::Unknown ||
           !register_extent(a.guest_object,*a.extent) ||
           !register_samples(a.guest_object,format->samples) ||
           !register_color(a.guest_object,native_format))
          return fail("MRT image ownership or format changed");
        colors.insert(a.guest_object);
      }
    }
    if(state.original_depth_guest_object) {
      // A color-only operation does not access the selected depth image.
      // The guest pointer is enough to preserve binding chronology. Its
      // extent can be unreadable until a later depth-consuming operation.
      if(!depth_consumed) {
        deferred_depth.push_back({state.original_depth_guest_object,
            state.original_depth_extent});
        return true;
      }
      if(!state.original_depth_extent ||
         (format->format.depth!=NativeDepthFormat::D24S8 && format->format.depth!=NativeDepthFormat::D24FS8) ||
         *state.original_depth_extent!=extent)return fail("original consumed depth extent or format mismatch");
      if(format->format.depth==NativeDepthFormat::D24FS8 && draw && xdk::IsVerifiedVertexOnlyDraw(*draw))
        return fail("D24FS8 vertex-only rasterization is not established");
      if(!register_extent(state.original_depth_guest_object,*state.original_depth_extent) ||
         !register_samples(state.original_depth_guest_object,format->samples) ||
         !register_depth(state.original_depth_guest_object,format->format.depth))
        return fail("original consumed depth sample/extent/encoding ownership changed");
      depths.insert(state.original_depth_guest_object);
      output.format.depth=NativeDepthFormat::D24S8;
    }
    return true;
  };
  // Chronological first binding can be a Clear-only pass rather than
  // the first Draw. Learn only independently captured target identities.
  if(witness)witness->phase="collect_surfaces";
  for(const auto& cmd:source.commands) {
    if(witness) {
      witness->command=static_cast<size_t>(&cmd-source.commands.data());
      witness->draw=cmd.draw_ordinal;
    }
    if(cmd.draw_ordinal!=UINT32_MAX) {
      const auto& draw=source.calls[cmd.draw_ordinal];
      if(!draw.observed_vs_matrices || !draw.observed_shader_constants ||
         !draw.observed_shader_constants->fixed_graphics_state)return reject("missing Draw target or fixed state");
      const auto& live=*draw.observed_vs_matrices;
      const auto& fixed=*draw.observed_shader_constants->fixed_graphics_state;
      const auto control=fixed.ReadOriginalXenosRegister(0x2200u);
      if(!control)return reject("missing Draw depth control");
      // A retained depth binding is not accessed by a draw with both
      // depth and stencil tests disabled. Matching extents do NOT prove
      // matching samples or a valid depth encoding. Only a genuine
      // consuming Draw or Clear can establish physical depth storage.
      const bool consumes_depth=(*control&3u)!=0u;
      if(!register_targets(live,fixed,&draw,consumes_depth))
        return reject(surface_failure?surface_failure:"Draw surface format, extent, samples or raster");
    } else if(cmd.kind==xdk::CommandKind::ClearF &&
              (cmd.captured_clear_targets || cmd.captured_clear_fixed)) {
      if(!cmd.captured_clear_targets || !cmd.captured_clear ||
         cmd.captured_clear_targets->original_guest_device!=cmd.gpr[0])
        return reject("Clear lacks original logical target or arguments");
      const auto& live=*cmd.captured_clear_targets;
      const auto flags=cmd.captured_clear->flags;
      if(independent_epochs && !cmd.captured_clear_fixed) {
        const auto images=xdk::ReadLogicalClearImages(live,flags);
        if(!images)return reject("independent Clear logical image layout unavailable");
        if(!output.samples) {
          output.samples=images->colors[0]?images->colors[0]->samples:images->depth->samples;
          if(images->colors[0]) {
            output.format.color=NativeColorFormatFromXenos(images->colors[0]->encoding);
            if(output.format.color==NativeColorFormat::Unknown)
              return reject("independent Clear has unsupported Xenos color encoding");
            output.format.depth=NativeDepthFormat::None;
          }
          screen.guest_device=live.original_guest_device;
          graph.first_color=live.original_rt0_guest_object;
          graph.first_depth=live.original_depth_guest_object;
        }
        if(screen.guest_device!=live.original_guest_device)return reject("independent Clear device changed");
        for(uint32_t slot=0;slot<4u;++slot) {
          if(!images->colors[slot])continue;
          const auto& shape=*images->colors[slot];
          const auto owner=(*live.original_color_attachments)[slot].guest_object;
          if(!register_extent(owner,shape.extent) || !register_samples(owner,shape.samples) ||
             !register_color(owner,NativeColorFormatFromXenos(shape.encoding)))
            return reject("independent Clear color image layout changed");
          colors.insert(owner);
        }
        if(images->depth) {
          const auto& shape=*images->depth;
          const auto owner=live.original_depth_guest_object;
          if(!register_extent(owner,shape.extent) || !register_samples(owner,shape.samples) ||
             !register_depth(owner,shape.encoding?NativeDepthFormat::D24FS8:NativeDepthFormat::D24S8))
            return reject("independent Clear depth image layout changed");
          depths.insert(owner);output.format.depth=NativeDepthFormat::D24S8;
        } else if(live.original_depth_guest_object) {
          deferred_depth.push_back({live.original_depth_guest_object,live.original_depth_extent});
        }
        shared_color_evidence.Invalidate();
      } else if(!cmd.captured_clear_fixed ||
         !register_targets(live,*cmd.captured_clear_fixed,nullptr,(flags&0x30u)!=0,flags))
        return reject(surface_failure?surface_failure:"Clear surface format, extent or samples");
    } else if(cmd.kind==xdk::CommandKind::Resolve) {
      if(cmd.gpr[1]==4u) {
        shared_color_evidence.Invalidate();
        const auto layout=OriginalDepthResolveLayout(cmd,independent_epochs);
        if(!layout || !register_extent(layout->owner,layout->extent) ||
           !register_samples(layout->owner,1u) || !register_depth(layout->owner,layout->encoding?NativeDepthFormat::D24FS8:NativeDepthFormat::D24S8))return reject("unverified original depth Resolve surface or encoding");
        depths.insert(layout->owner);output.format.depth=NativeDepthFormat::D24S8;
        continue;
      }
      // Independent color snapshots consume only their logical native
      // image. Blend masks, EDRAM pitch and tile placement are not a
      // property of the copy. Contradictory optional shadows still fail.
      if(independent_epochs && cmd.gpr[1]<4u && cmd.captured_resolve_targets) {
        const auto& live=*cmd.captured_resolve_targets;
        const auto slot=cmd.gpr[1];
        if(live.original_color_attachments && (*live.original_color_attachments)[slot].description) {
          const auto owner=cmd.captured_resolve_color_owner;
          const auto shape=xdk::ReadLogicalColorSnapshot(live,slot,owner,cmd.captured_resolve_fixed.get());
          if(!shape || live.original_guest_device!=cmd.gpr[0] || !output.samples ||
             screen.guest_device!=live.original_guest_device)
            return reject("independent color Resolve logical image identity or format");
          const auto format=NativeColorFormatFromXenos(shape->encoding);
          if(!register_extent(owner,shape->extent) || !register_samples(owner,shape->samples) ||
             !register_color(owner,format))return reject("independent color Resolve image layout changed");
          colors.insert(owner);
          if(!slot && live.original_depth_guest_object)
            deferred_depth.push_back({live.original_depth_guest_object,live.original_depth_extent});
          shared_color_evidence.Invalidate();
          continue;
        }
      }
      // The selected upper slot owns its own format and extent. RT0
      // may be detached or have an unrelated layout. Capture and check
      // the actual RB_COLOR_INFO for that slot, not the RT0 register.
      if(cmd.gpr[1]>=1u && cmd.gpr[1]<=3u) {
        shared_color_evidence.Invalidate();
        if(!cmd.captured_resolve_targets && !cmd.captured_resolve_fixed)
          continue; // older complete Draw/Clear evidence still required below
        if(!cmd.captured_resolve_targets || !cmd.captured_resolve_fixed)
          return reject("incomplete upper color Resolve state");
        const auto& live=*cmd.captured_resolve_targets;
        const auto& fixed=*cmd.captured_resolve_fixed;
        if(live.original_guest_device!=cmd.gpr[0] ||
           fixed.original_guest_device!=cmd.gpr[0] ||
           !live.original_color_attachments)
          return reject("upper color Resolve device or attachment witness");
        const auto slot=cmd.gpr[1];
        const auto& a=(*live.original_color_attachments)[slot];
        const auto surface=fixed.ReadOriginalXenosRegister(0x2000u);
        const auto color=xdk::ReadOriginalColorSlotState(fixed,slot);
        if(!a.guest_object || a.guest_object!=cmd.captured_resolve_color_owner ||
           !a.extent || !surface || !color || ((*surface>>16u)&3u)>2u)
          return reject("upper color Resolve source layout");
        // An independently initialized upper image uses the exact XDK
        // object's logical dimensions, not the obsolete EDRAM pitch.
        // Preserve the physical-pitch guard for legacy content handoffs.
        const bool independent_storage=independent_epochs && a.description &&
            xdk::MatchesLogicalSurface(*a.description,a.guest_object,*a.extent,
                1u<<((*surface>>16u)&3u),color->format,false);
        if(!independent_storage && (*surface&0x3fffu)<a.extent->width)
          return reject("upper color Resolve source pitch");
        if(a.description && !xdk::MatchesLogicalSurface(*a.description,a.guest_object,*a.extent,
             1u<<((*surface>>16u)&3u),color->format,false))
          return reject("upper color Resolve logical image description");
        const auto format=NativeColorFormatFromXenos(color->format);
        if(format==NativeColorFormat::Unknown ||
           !register_extent(a.guest_object,*a.extent) ||
           !register_samples(a.guest_object,1u<<((*surface>>16u)&3u)) ||
           !register_color(a.guest_object,format))
          return reject("upper color Resolve ownership or format changed");
        colors.insert(a.guest_object);
        // A Resolve is a read, never a proof of initialized contents.
        // The same chronological Clear/Draw coverage gates below apply.
        continue;
      }
      if(!cmd.captured_resolve_targets || !cmd.captured_resolve_fixed || cmd.gpr[1]) {
        if(cmd.captured_resolve_targets && !cmd.captured_resolve_fixed)
          return reject("color Resolve lacks independent layout or compatibility shadow");
        shared_color_evidence.Invalidate();
        continue;
      }
      if(cmd.captured_resolve_targets->original_guest_device!=cmd.gpr[0] ||
         cmd.captured_resolve_targets->original_rt0_guest_object!=cmd.captured_resolve_color_owner ||
         !register_targets(*cmd.captured_resolve_targets,*cmd.captured_resolve_fixed,nullptr,false))
        return reject(surface_failure?surface_failure:"Resolve surface format, extent or samples");
      shared_color_evidence.MarkResolve();
    } else if(cmd.kind==xdk::CommandKind::ClearF)shared_color_evidence.Invalidate();
  }
  // Only a complete single-layout sequence with independently captured
  // Resolve storage can share its host image. Other layouts stay strict.
  if(!independent_epochs)graph.identical_color_backing=shared_color_evidence.SharedOwners(colors);
  // A mixed-size frame can still have a proven final-only color handoff.
  // A fully initialized native content epoch never inherits another image.
  if(!independent_epochs && graph.identical_color_backing.empty()) {
    if(const auto handoff=OriginalTerminalColorHandoff(source);handoff &&
       colors.contains(handoff->first) && colors.contains(handoff->second))
      graph.identical_color_backing.emplace(handoff->first,handoff->second);
  }
  // Only actual Draw/Clear depth consumers establish physical storage.
  // Equal extents alone do not establish format or sample count, either.
  // Retained unconsumed depth identities must not force Vulkan allocation
  // or reject an otherwise complete original color pass.
  if(witness){*witness={};witness->phase="validate_owners";}
  std::set<uint32_t> depth_owners=depths;
  std::set<uint32_t> ambiguous_unused_extents;
  for(const auto& observed:deferred_depth) {
    depth_owners.insert(observed.object);
    // An inactive binding cannot establish or invalidate the physical
    // size of an attachment. Its size is informational only. Real depth
    // consumers above must still agree on extent and samples.
    if(depths.contains(observed.object))continue;
    graph.unused_depth_bindings.insert(observed.object);
    if(observed.extent && !ambiguous_unused_extents.contains(observed.object) &&
       !register_extent(observed.object,*observed.extent)) {
      graph.extents.erase(observed.object);
      ambiguous_unused_extents.insert(observed.object);
    }
  }
  // The original XDK can select and replace a depth surface between
  // two color operations without ever consuming it. Keep the actual
  // recorded selection, but do not allocate guessed native storage.
  const auto front=open?open->front:source.commands.back().gpr[1];
  for(const auto& cmd:source.commands) {
    // No depth binding after the terminal Resolve is consumed by this
    // frame. Do not add a next-frame attachment to its physical graph.
    if(cmd.kind==xdk::CommandKind::Resolve && cmd.gpr[3]==front)break;
    if(cmd.kind!=xdk::CommandKind::SetDepthStencilSurface || !cmd.gpr[1])continue;
    if(cmd.gpr[0]!=screen.guest_device)return {};
    depth_owners.insert(cmd.gpr[1]);
    if(!depths.contains(cmd.gpr[1]))
      graph.unused_depth_bindings.insert(cmd.gpr[1]);
  }
  for(auto id:depth_owners)if(colors.contains(id))return {};
  if((graph.first_depth && !depth_owners.contains(graph.first_depth)) ||
     !output.samples || (colors.empty() && (!open || depths.empty())) ||
     colors.size()>kMaxOriginalColorTargets || depth_owners.size()>kMaxOriginalDepthTargets)return {};
  if((!front && !open) || colors.contains(front) || depth_owners.contains(front) ||
     (open && screen.guest_device!=open->device))return {};
  // All physical Draw/Clear owners are now known; later chronology uses
  // this immutable set to split original multi-color clears safely.
  graph.colors.assign(colors.begin(),colors.end());
  graph.depths.assign(depths.begin(),depths.end());
  if(!independent_epochs) {
    auto handoffs=ImportOriginalSampleHandoffs(source,screen.guest_device,colors,depths,
        [&](uint32_t id) {return graph.ColorFormat(id,NativeColorFormat::Unknown)==NativeColorFormat::Rgba8;});
    graph.color_sample_relayouts=std::move(handoffs.color);
    graph.depth_sample_relayouts=std::move(handoffs.depth);
    graph.uniform_color_relayouts=std::move(handoffs.uniform_color);
    // The existing terminal backing alias path can share host storage.
    // Keep its old sampled transfer contract, never clear an alias.
    for(auto it=graph.uniform_color_relayouts.begin();it!=graph.uniform_color_relayouts.end();) {
      const auto from=graph.color_sample_relayouts.at(it->first);
      if(graph.ColorBacking(it->first)!=it->first || graph.ColorBacking(from)!=from)
        it=graph.uniform_color_relayouts.erase(it);
      else ++it;
    }
  }
  // Build the complete native allocation equivalence before chronological
  // coverage checks. A proven 4x screen relayout can later be used with
  // another DSV or MRT slot. Equal dimensions alone do not authorize
  // scaling an independent shadow/post target.
  std::set<std::pair<uint32_t,uint32_t>> paired_grids;
  const auto link_grid=[&](uint32_t a,uint32_t b) {
    if(!a || !b || a==b || graph.Samples(a,0)!=4u || graph.Samples(b,0)!=4u)return;
    const auto x=graph.extents.find(a),y=graph.extents.find(b);
    if(x==graph.extents.end() || y==graph.extents.end() || x->second!=y->second)return;
    paired_grids.emplace(std::min(a,b),std::max(a,b));
  };
  uint32_t bound_color=graph.first_color,bound_depth=graph.first_depth;
  for(const auto& event:source.commands) {
    if(event.kind==xdk::CommandKind::Resolve && event.gpr[3]==front)break;
    if(event.kind==xdk::CommandKind::SetRenderTarget && event.gpr[1]==0u)bound_color=event.gpr[2];
    if(event.kind==xdk::CommandKind::SetDepthStencilSurface)bound_depth=event.gpr[1];
    if(event.draw_ordinal!=UINT32_MAX) {
      const auto& draw=source.calls[event.draw_ordinal];
      const auto& live=*draw.observed_vs_matrices;
      const auto& fixed=*draw.observed_shader_constants->fixed_graphics_state;
      const auto rt=live.original_rt0_guest_object,ds=live.original_depth_guest_object;
      // The original draw and independently collected storage witness
      // establish a compatible framebuffer even when its depth test is off.
      if(graph.HasColor(rt) && graph.HasCompatibleDepthImage(rt,ds))link_grid(rt,ds);
      const auto mask=fixed.ReadOriginalXenosRegister(0x2104u);
      if(mask) {
        const auto count=OriginalDrawColorAttachmentCount(live,*mask);
        if(count && *count>1u)
          for(uint32_t slot=1;slot<*count;++slot) {
            const auto id=(*live.original_color_attachments)[slot].guest_object;
            if(graph.HasColor(rt) && graph.HasColor(id))link_grid(rt,id);
          }
      }
    } else if(event.kind==xdk::CommandKind::ClearF && event.captured_clear &&
              (event.captured_clear->flags&0x30u)) {
      const auto* live=event.captured_clear_targets.get();
      const auto rt=live?live->original_rt0_guest_object:bound_color;
      const auto ds=live?live->original_depth_guest_object:bound_depth;
      if(graph.HasColor(rt) && graph.HasCompatibleDepthImage(rt,ds))link_grid(rt,ds);
    }
  }
  for(auto id:graph.colors)
    if(graph.Samples(id,0)==4u && graph.RelayoutParticipant(id))
      graph.native_sample_grid_owners.insert(id);
  for(auto id:graph.depths)
    if(graph.Samples(id,0)==4u && graph.RelayoutParticipant(id))
      graph.native_sample_grid_owners.insert(id);
  PropagateNativeSampleGridOwners(graph.native_sample_grid_owners,paired_grids);
  uint32_t active_color=graph.first_color;
  std::optional<uint32_t> active_depth=graph.first_depth;
  // Do not infer a binding backwards across an explicit earlier rebind.
  for(const auto& cmd:source.commands) {
    if(cmd.draw_ordinal!=UINT32_MAX ||
       (cmd.kind==xdk::CommandKind::ClearF && cmd.captured_clear_targets))break;
    if(cmd.kind==xdk::CommandKind::SetRenderTarget && cmd.gpr[1]==0)active_color=0;
    if(cmd.kind==xdk::CommandKind::SetDepthStencilSurface)active_depth.reset();
  }
  // Establish the expected terminal color extent from actual selections.
  // The replay below independently validates every binding and Resolve.
  // The terminal source extent defines the screen lattice. Ordinary
  // offscreen images retain their original size; a proven sample
  // relayout participant can instead inherit half the native screen.
  std::optional<xdk::OriginalSurfaceExtent> terminal_extent;
  if(open)terminal_extent=xdk::OriginalSurfaceExtent{width,height};
  uint32_t terminal_rt0=active_color;
  for(const auto& cmd:source.commands) {
    if(cmd.kind==xdk::CommandKind::SetRenderTarget && cmd.gpr[1]==0u)
      terminal_rt0=cmd.gpr[2];
    if(cmd.kind==xdk::CommandKind::Resolve && cmd.gpr[3]==front) {
      const auto id=xdk::OriginalColorResolveSource(cmd,terminal_rt0);
      if(id && graph.extents.contains(*id))terminal_extent=graph.extents.at(*id);
      break;
    }
  }
  native::FrameGeometry physical_layout{};
  const bool verify_physical_grid=physical.width && terminal_extent.has_value();
  if(verify_physical_grid) {
    physical_layout.original_guest={terminal_extent->width,terminal_extent->height};
    physical_layout.world=physical;
  }
  std::set<uint32_t> initialized_color,initialized_depth,initialized_stencil;
  std::set<uint32_t> completed_color_relayouts,completed_depth_relayouts;
  std::map<std::pair<uint32_t,uint32_t>,OriginalClearCoverage> partial_clears;
  std::set<uint32_t> declared_resolves,completed_resolves;
  std::map<uint32_t,OriginalClearCoverage> resolve_coverage;
  std::set<uint32_t> far_cleared_shadow_sources;
  std::map<uint32_t,uint32_t> shadow_atlas_tiles;
  for(const auto& cmd:source.commands)
    if(cmd.kind==xdk::CommandKind::Resolve && cmd.gpr[3]!=front)
      declared_resolves.insert(cmd.gpr[3]);
  // Scene targets are persistent native images. Carry source contents only
  // from the last successfully presented frame and only if the immutable
  // attachment storage matches this graph's exact ownership and dimensions.
  auto candidate_graph=graph;
  candidate_graph.colors.assign(colors.begin(),colors.end());
  candidate_graph.depths.assign(depths.begin(),depths.end());
  candidate_graph.final_color=terminal_rt0;
  candidate_graph.front_buffer=front;
  candidate_graph.resolves.assign(declared_resolves.begin(),declared_resolves.end());
  // Reconstruct intermediate color-Resolve ownership before asking whether
  // the previous Present can authorize retained image contents. The closed
  // planner normally records this map while replaying the timeline below,
  // but content admission happens earlier because that history is required
  // to validate the first read/Resolve of this very frame.
  uint32_t candidate_active_color=graph.first_color;
  std::array<std::optional<uint32_t>,3> candidate_upper_owners{};
  bool candidate_storage_valid=true;
  for(const auto& cmd:source.commands) {
    if(cmd.kind==xdk::CommandKind::SetRenderTarget) {
      if(cmd.gpr[1]==0u)candidate_active_color=cmd.gpr[2];
      else if(cmd.gpr[1]<=3u)candidate_upper_owners[cmd.gpr[1]-1u]=cmd.gpr[2];
      continue;
    }
    if(cmd.kind!=xdk::CommandKind::Resolve)continue;
    if(cmd.gpr[1]==4u || cmd.gpr[1]>3u || !cmd.gpr[3])continue;
    const auto selected=xdk::OriginalColorResolveSource(cmd,candidate_active_color);
    if(!selected)continue;
    if(cmd.gpr[1] &&
       (!candidate_upper_owners[cmd.gpr[1]-1u] ||
        *candidate_upper_owners[cmd.gpr[1]-1u]!=*selected))continue;
    const auto dest=cmd.gpr[3];
    if(!graph.extents.contains(*selected) || !graph.color_formats.contains(*selected)) {
      candidate_storage_valid=false;break;
    }
    auto extent=graph.extents.at(*selected);
    const auto format=NativeResolvedColorFormat(graph.color_formats.at(*selected));
    if(dest!=front && cmd.captured_resolve_destination) {
      const auto& live=*cmd.captured_resolve_destination;
      const auto expected=(graph.color_formats.at(*selected)==NativeColorFormat::Rgba16Float)?29u:6u;
      if(live.object!=dest || !live.width || !live.height || live.width>8192u || live.height>8192u ||
         ((live.width!=extent.width || live.height!=extent.height) && live.format!=expected)) {
        candidate_storage_valid=false;break;
      }
      extent={live.width,live.height};
    }
    const auto add=[&](auto& map,const auto& value) {
      const auto [it,inserted]=map.emplace(dest,value);
      return inserted || it->second==value;
    };
    if(!xdk::DecodeOriginalColorResolveRegion(cmd,graph.extents.at(*selected).width,
         graph.extents.at(*selected).height,extent.width,extent.height) ||
       !add(candidate_graph.extents,extent) || !add(candidate_graph.color_formats,format) ||
       !add(candidate_graph.sample_counts,1u)) {
      candidate_storage_valid=false;break;
    }
    if(dest==front)break;
    candidate_graph.color_resolve_sources[dest].insert(*selected);
  }
  if(previous_content && candidate_storage_valid && terminal_extent &&
     HasCompatibleOriginalTargetContentPrefix(*previous_content,screen.guest_device,
       {terminal_extent->width,terminal_extent->height},physical_layout.world,
       candidate_graph,declared_resolves)) {
    const auto& prior=previous_content->content;
    for(const auto id:prior.initialized_color)
      if(std::any_of(graph.colors.begin(),graph.colors.end(),
          [&](uint32_t color){return graph.ColorBacking(color)==id;}))
        initialized_color.insert(id);
    for(const auto id:prior.initialized_depth)
      if(depth_owners.contains(id))initialized_depth.insert(id);
    for(const auto id:prior.initialized_stencil)
      if(depth_owners.contains(id))initialized_stencil.insert(id);
    for(const auto& [key,coverage]:prior.partial_clears)
      if(graph.extents.contains(key.first))partial_clears.emplace(key,coverage);
    for(const auto id:prior.completed_resolves)
      if(declared_resolves.contains(id) && graph.extents.contains(id))completed_resolves.insert(id);
    for(const auto& [id,coverage]:prior.resolve_coverage)
      if(declared_resolves.contains(id) && graph.extents.contains(id))resolve_coverage.emplace(id,coverage);
    for(const auto id:prior.far_cleared_shadow_sources)
      if(depth_owners.contains(id))far_cleared_shadow_sources.insert(id);
    for(const auto& [id,tiles]:prior.shadow_atlas_tiles)
      if(declared_resolves.contains(id) && graph.extents.contains(id))shadow_atlas_tiles.emplace(id,tiles);
    output.format.inherited_target_content=true;
  }
  const auto record_clear=[&](std::set<uint32_t>& initialized,uint32_t owner,
      uint32_t aspect,const xdk::OriginalXdkClearF& clear,xdk::OriginalSurfaceExtent size) {
    if(aspect==1u)owner=graph.ColorBacking(owner);
    if(initialized.contains(owner))return;
    const auto key=std::pair{owner,aspect};
    if(xdk::IsOriginalFullTargetClear(clear,size.width,size.height) ||
       partial_clears[key].Add(clear.rect,size.width,size.height)) {
      initialized.insert(owner);partial_clears.erase(key);
    }
  };
  const auto region_ready=[&](const std::set<uint32_t>& initialized,uint32_t owner,
      uint32_t aspect,const OriginalClearCoverage::Rect& rect) {
    if(aspect==1u)owner=graph.ColorBacking(owner);
    if(initialized.contains(owner))return true;
    const auto it=partial_clears.find({owner,aspect});
    if(it==partial_clears.end() || !graph.extents.contains(owner))return false;
    const auto extent=graph.extents.at(owner);
    return it->second.Covers(rect,extent.width,extent.height);
  };
  // Resolve declarations were collected before content-history admission.
  // Identify logical color selections before checking any shader reads:
  // even a Draw preceding the temporary bind cannot claim that RT object
  // as an unrelated archive texture without independent ownership.
  auto color_owners=colors;
  std::set<uint32_t> logical_color_owners;
  const auto remember_color=[&](uint32_t id) {
    if(!id)return true;
    if(id==front || depth_owners.contains(id) || declared_resolves.contains(id))return false;
    color_owners.insert(id);
    if(!colors.contains(id))logical_color_owners.insert(id);
    return logical_color_owners.size()<=kMaxOriginalUnusedColorBindings;
  };
  for(const auto& cmd:source.commands) {
    if(cmd.kind==xdk::CommandKind::Resolve && cmd.gpr[3]==front)break;
    // All four original color bindings are resource owners, even
    // when their masks are zero and no native allocation is needed.
    // Include inherited bindings from authenticated device snapshots.
    // Never reinterpret a masked render surface as an archive SRV.
    const xdk::OriginalVsMatrices* live=nullptr;
    if(cmd.draw_ordinal!=UINT32_MAX)
      live=&*source.calls[cmd.draw_ordinal].observed_vs_matrices;
    else if(cmd.kind==xdk::CommandKind::ClearF && cmd.captured_clear_targets)
      live=cmd.captured_clear_targets.get();
    if(live && live->original_color_attachments)
      for(const auto& attachment:*live->original_color_attachments)
        if(!remember_color(attachment.guest_object))
          return reject("captured color owner aliases another target or exceeds binding limit");
    if(cmd.kind!=xdk::CommandKind::SetRenderTarget || !cmd.gpr[2])continue;
    if(!remember_color(cmd.gpr[2]))return reject("color selection aliases another target or exceeds binding limit");
    if(cmd.gpr[1]==0u && !colors.contains(cmd.gpr[2]))
      graph.unused_color_bindings.insert(cmd.gpr[2]);
  }
  bool final_resolved=false;
  uint32_t bound_upper_slots=0;
  std::array<std::optional<uint32_t>,3> upper_owners{};
  if(witness)witness->phase="replay_timeline";
  for(const auto& cmd:source.commands) {
    if(witness) {
      witness->command=static_cast<size_t>(&cmd-source.commands.data());
      witness->draw=cmd.draw_ordinal;
      witness->rt0=active_color;
      witness->depth=active_depth.value_or(0u);
      witness->depth_known=active_depth.has_value();
      witness->color_ready=initialized_color.contains(graph.ColorBacking(active_color));
      witness->depth_ready=active_depth && initialized_depth.contains(*active_depth);
      witness->stencil_ready=active_depth && initialized_stencil.contains(*active_depth);
    }
    if(cmd.gpr[0]!=screen.guest_device)return {};
    // Draws and clears are validated against the captured slot identities.
    // Simple color Resolves name their exact source through the same timeline.
    if(cmd.draw_ordinal!=UINT32_MAX) {
      const auto& draw=source.calls[cmd.draw_ordinal];
      const auto& gpu=*draw.observed_vs_matrices;
      if(final_resolved || (!active_color && !xdk::HasOriginalDepthOnlyFramebuffer(gpu)) || !active_depth ||
         active_color!=gpu.original_rt0_guest_object ||
         *active_depth!=gpu.original_depth_guest_object ||
         (*active_depth && !depth_owners.contains(*active_depth)))return reject("Draw target chronology");
      const auto& fixed=*draw.observed_shader_constants->fixed_graphics_state;
      const auto control=fixed.ReadOriginalXenosRegister(0x2200u);
      const auto color_mask=fixed.ReadOriginalXenosRegister(0x2104u);
      const auto color_control=fixed.ReadOriginalXenosRegister(0x2202u);
      if(!control || !color_mask || !color_control)return reject("Draw fixed registers");
      if(!MatchOriginalUpperColorSelections(gpu,upper_owners,bound_upper_slots))
        return reject("Draw upper color target chronology");
      // Prove coverage on the same physical lattice as SceneTargets.
      // For screen-sized surfaces consider BOTH possible viewport
      // mappings (world/postprocess and fitted HUD). A proven offscreen
      // sample relayout can be scaled, but never use a fitted HUD.
      std::optional<OriginalClearCoverage::Rect> accessed;
      const auto raster_owner=active_color ? active_color : *active_depth;
      const auto extent=graph.extents.at(raster_owner);
      const bool no_fragments=gpu.raster && OriginalRasterHasNoCoverage(*gpu.raster,extent);
      native::Size offscreen_host{extent.width,extent.height};
      if(terminal_extent && extent!=*terminal_extent && gpu.raster) {
        if(verify_physical_grid) {
          offscreen_host=graph.HostExtent(raster_owner,physical_layout);
          if(!offscreen_host.width || !offscreen_host.height)
            return reject("invalid physical offscreen sample extent");
        }
        const auto raster=native::MapRasterWindow(*gpu.raster,
            {extent.width,extent.height},{0,0,offscreen_host.width,offscreen_host.height});
        if(raster) {
          const auto& r=raster->scissor;
          accessed=OriginalClearCoverage::Rect{int32_t(r.left),int32_t(r.top),
              int32_t(r.left+r.width),int32_t(r.top+r.height)};
        }
      }
      std::optional<OriginalClearCoverage::Rect> screen_access, hud_access;
      bool screen_access_checked=false;
      const auto map_screen_access=[&]() {
        if(screen_access_checked)return;
        screen_access_checked=true;
        if(!terminal_extent || extent!=*terminal_extent || !gpu.raster || !physical.width)return;
        const auto raster_rect=[&](native::Rect viewport)
            ->std::optional<OriginalClearCoverage::Rect> {
          const auto mapped=native::MapRasterWindow(*gpu.raster,
              {extent.width,extent.height},viewport);
          if(!mapped)return {};
          const auto& rect=mapped->scissor;
          return OriginalClearCoverage::Rect{int32_t(rect.left),int32_t(rect.top),
              int32_t(rect.left+rect.width),int32_t(rect.top+rect.height)};
        };
        screen_access=raster_rect({0,0,physical.width,physical.height});
        const auto fit=display::FitOriginalPicture(physical.width,physical.height,
            extent.width,extent.height);
        if(fit.valid)hud_access=raster_rect({fit.x,fit.y,fit.width,fit.height});
      };
      const auto draw_ready=[&](const std::set<uint32_t>& initialized,
          uint32_t owner,uint32_t aspect) {
        if(aspect==1u)owner=graph.ColorBacking(owner);
        if(initialized.contains(owner) || no_fragments)return true;
        if(!graph.extents.contains(owner) || graph.extents.at(owner)!=extent)return false;
        // Normal fully initialized render passes avoid all extra mapping.
        map_screen_access();
        if(screen_access && hud_access) {
          const auto found=partial_clears.find({owner,aspect});
          const auto covered=[&](const OriginalClearCoverage::Rect& rect) {
            return rect[0]==rect[2] || rect[1]==rect[3] ||
                (found!=partial_clears.end() &&
                 found->second.CoversMapped(rect,extent.width,extent.height,
                                            physical.width,physical.height));
          };
          return covered(*screen_access) && covered(*hud_access);
        }
        if(!accessed)return false;
        if((*accessed)[0]==(*accessed)[2] || (*accessed)[1]==(*accessed)[3])return true;
        if(offscreen_host.width==extent.width && offscreen_host.height==extent.height)
          return region_ready(initialized,owner,aspect,*accessed);
        const auto found=partial_clears.find({owner,aspect});
        return found!=partial_clears.end() &&
            found->second.CoversMapped(*accessed,extent.width,extent.height,
                                       offscreen_host.width,offscreen_host.height);
      };
      // A fragment that cannot reach the color stage cannot blend with
      // the destination. Keep the actual Draw and attachment validation;
      // do not treat rejection of every fragment as an initialization.
      const auto stencil_faces=OriginalStencilRasterFaces(draw,fixed);
      const bool stencil_may_pass=OriginalStencilMayPass(fixed,*control,stencil_faces);
      const bool color_may_write=stencil_may_pass && OriginalDepthMayPass(*control);
      if(!OriginalUpperColorWritesDisabled(bound_upper_slots,*color_mask)) {
        const auto count=OriginalDrawColorAttachmentCount(gpu,*color_mask);
        if(!count || *count<2u)return reject("missing actual MRT Draw attachments");
        for(uint32_t slot=1;slot<*count;++slot) {
          const auto id=(*gpu.original_color_attachments)[slot].guest_object;
          if(!colors.contains(id) || !graph.extents.contains(id) ||
             graph.extents.at(id)!=graph.extents.at(active_color) ||
             graph.sample_counts.at(id)!=graph.sample_counts.at(active_color))
            return reject("MRT attachment mismatch");
          if(verify_physical_grid) {
            const auto a=graph.HostExtent(active_color,physical_layout);
            const auto b=graph.HostExtent(id,physical_layout);
            if(!a.width || !a.height || a.width!=b.width || a.height!=b.height)
              return reject("MRT physical native grid mismatch");
          }
          if(color_may_write && !draw_ready(initialized_color,id,1u) && OriginalColorReadsPrior(fixed,slot))
            return reject("Draw blends with uninitialized upper color attachment");
        }
      }
      if((*control&3u) && (!*active_depth || !depths.contains(*active_depth) ||
          graph.extents.at(*active_depth)!=extent ||
          graph.sample_counts.at(*active_depth)!=graph.sample_counts.at(raster_owner)))return reject("Draw depth attachment mismatch");
      if(verify_physical_grid && active_color &&
         graph.HasCompatibleDepthImage(active_color,*active_depth) &&
         !graph.HasCompatibleNativeDepthImage(active_color,*active_depth,physical_layout))
        return reject("Draw depth physical native grid mismatch");
      // Do not require prior contents for a destination-independent Draw.
      // Geometry can write some samples before a later original full Clear.
      // Neither an opaque Draw nor a constant depth/stencil comparison
      // establishes full-image initialization; Resolve and subsequent
      // genuinely dependent operations still require proven contents.
      if(active_color && color_may_write && !draw_ready(initialized_color,active_color,1u) && OriginalColorReadsPrior(fixed,0u))
        return reject("Draw blends with uninitialized RT0");
      if(stencil_may_pass && OriginalDepthReadsPrior(*control) && !draw_ready(initialized_depth,*active_depth,0x10u))
        return reject("Draw compares uninitialized depth");
      if(OriginalStencilReadsPrior(fixed,*control,stencil_faces) && !draw_ready(initialized_stencil,*active_depth,0x20u))
        return reject("Draw reads uninitialized stencil");
      // Read-after-write is tied to the exact sampled XDK object. A stale
      // SRV from an earlier source frame may not authorize this Draw.
      const auto& registers=*draw.observed_shader_constants;
      // #306 Draw 382: authenticated effect/pass samples scene depth
      // and the 2048-square atlas. #287 records three original copies
      // at (0,0), (1024,0), (0,1024) from far-cleared DSVs.
      // Define the untouched quadrant using the original depth clear
      // value before any source copy. This is native padding, NOT a
      // claim about unobserved guest bytes. All actual shadow writes
      // and all ordinary incomplete-texture checks remain mandatory.
      if(draw.observed_live_eor_effect_pass &&
         draw.observed_live_eor_effect_pass->effect_hash==0xd6f16287u &&
         draw.observed_live_eor_effect_pass->pass_index==0u &&
         draw.observed_live_pixel_shader_header &&
         draw.observed_live_pixel_shader_header->pixel_sampling &&
         draw.observed_live_pixel_shader_header->pixel_sampling->sampled_slots==3u &&
         (registers.valid_pixel_fetch&3u)==3u) {
        const auto scene_depth=gpu.original_texture_guest_objects[0];
        const auto atlas=gpu.original_texture_guest_objects[1];
        const auto tiles=shadow_atlas_tiles.find(atlas);
        const auto& fetch=registers.pixel_fetch[1];
        const auto& scene_fetch=registers.pixel_fetch[0];
        if(scene_depth!=atlas && completed_resolves.contains(scene_depth) &&
           graph.HasDepthResolve(scene_depth) && !graph.HasFloat24DepthResolve(scene_depth) &&
           ClassifyOriginalResolvedView(scene_fetch[1]&63u,scene_fetch[3],false,true)==OriginalResolvedView::DepthRR11 &&
           tiles!=shadow_atlas_tiles.end() && tiles->second==7u &&
           !completed_resolves.contains(atlas) && graph.HasDepthResolve(atlas) && !graph.HasFloat24DepthResolve(atlas) &&
           ClassifyOriginalResolvedView(fetch[1]&63u,fetch[3],false,true)==OriginalResolvedView::DepthRR11 &&
           (fetch[5]>>9&3u)==1u && fetch[2]==(2047u|(2047u<<13))) {
          graph.three_cascade_atlas_padding.insert(atlas);
          completed_resolves.insert(atlas);
          resolve_coverage.erase(atlas);
        }
      }
      if(draw.observed_live_pixel_shader_header &&
         draw.observed_live_pixel_shader_header->pixel_sampling &&
         !OriginalSampledTargetsReady(
             draw.observed_live_pixel_shader_header->pixel_sampling->sampled_slots,
             registers.valid_pixel_fetch,gpu.original_texture_guest_objects,
             registers.pixel_fetch,color_owners,depth_owners,declared_resolves,completed_resolves,graph.extents,
             witness?&witness->sampled_target:nullptr))
        return reject("Draw pixel texture target not ready");
      if(draw.observed_live_vertex_shader_header &&
         draw.observed_live_vertex_shader_header->vertex_sampling &&
         !OriginalSampledTargetsReady(
             draw.observed_live_vertex_shader_header->vertex_sampling->sampled_slots,
             registers.valid_vertex_fetch,gpu.original_vertex_texture_guest_objects,
             registers.vertex_fetch,color_owners,depth_owners,declared_resolves,completed_resolves,graph.extents,
             witness?&witness->sampled_target:nullptr))
        return reject("Draw vertex texture target not ready");
      if(output.format.full_color_overwrites.Contains(source.sequence,cmd.draw_ordinal)) {
        if(!OriginalFullColorOverwriteState(gpu,fixed,xdk::IsOriginalRuntimeRectDraw(draw)))return reject("full overwrite fixed state changed");
        initialized_color.insert(graph.ColorBacking(active_color));
      }
      continue;
    }
    // The guest can select its next attachments after the final copy.
    // The current frame's graph and final color identity remain frozen.
    // Device identity and command ABI were already checked above.
    if(final_resolved && xdk::IsOriginalTerminalTargetSelection(cmd.kind,cmd.gpr[1]))continue;
    switch(cmd.kind) {
      case xdk::CommandKind::SetRenderTarget:
        if(final_resolved)return {};
        if(cmd.gpr[1]!=0) {
          if(!RecordUnusedUpperColorSelection(graph,bound_upper_slots,cmd.gpr[1],cmd.gpr[2]))
            return reject("invalid additional color selection or logical binding limit");
          upper_owners[cmd.gpr[1]-1u]=cmd.gpr[2];
          break;
        }
        // A temporary RT0 detach can precede a real rebind. Clear, Draw
        // and Resolve still require a proven nonzero physical attachment.
        if(cmd.gpr[2] && !color_owners.contains(cmd.gpr[2]))
          return reject("unregistered RT0 binding");
        if(const auto transfer=graph.color_sample_relayouts.find(cmd.gpr[2]);
           transfer!=graph.color_sample_relayouts.end() && !completed_color_relayouts.contains(cmd.gpr[2])) {
          const auto from=graph.ColorBacking(transfer->second),to=graph.ColorBacking(transfer->first);
          if(from==to || !initialized_color.contains(from))return reject("sample relayout source color uninitialized");
          initialized_color.erase(from);partial_clears.erase({from,1u});
          initialized_color.insert(to);completed_color_relayouts.insert(cmd.gpr[2]);
        }
        active_color=cmd.gpr[2];break;
      case xdk::CommandKind::SetDepthStencilSurface:
        if(final_resolved || (cmd.gpr[1] && !depth_owners.contains(cmd.gpr[1])))return {};
        if(const auto transfer=graph.depth_sample_relayouts.find(cmd.gpr[1]);
           transfer!=graph.depth_sample_relayouts.end() && !completed_depth_relayouts.contains(cmd.gpr[1])) {
          const auto from=transfer->second,to=transfer->first;
          if(!initialized_depth.contains(from))return reject("sample relayout source depth uninitialized");
          const bool stencil_ready=initialized_stencil.contains(from);
          initialized_depth.erase(from);initialized_stencil.erase(from);
          partial_clears.erase({from,0x10u});partial_clears.erase({from,0x20u});
          initialized_depth.insert(to);
          initialized_stencil.erase(to);partial_clears.erase({to,0x20u});
          if(stencil_ready) {
            graph.stencil_sample_relayouts.insert(to);
            initialized_stencil.insert(to);
          }
          completed_depth_relayouts.insert(to);
        }
        active_depth=cmd.gpr[1];break;
      case xdk::CommandKind::ClearF: {
        if(final_resolved || !cmd.captured_clear)
          return reject("Clear missing or after final Resolve");
        const bool detached_depth=!active_color &&
            cmd.captured_clear->flags && !(cmd.captured_clear->flags&~0x30u);
        if(!detached_depth &&
           (!active_color || !colors.contains(active_color) || !graph.extents.contains(active_color)))
          return reject("Clear requires actual color target");
        if(cmd.captured_clear_targets &&
           !MatchOriginalUpperColorSelections(*cmd.captured_clear_targets,upper_owners,bound_upper_slots))
          return reject("Clear upper color target chronology");
        if(cmd.captured_clear_targets &&
           (cmd.captured_clear_targets->original_rt0_guest_object!=active_color ||
            !active_depth ||
            cmd.captured_clear_targets->original_depth_guest_object!=*active_depth))return reject("Clear target chronology");
        const auto flags=cmd.captured_clear->flags;
        const auto clear_plan=PlanOriginalNativeClearOperations(graph,cmd,active_color);
        if(!clear_plan ||
           ((flags&0x30u) &&
             (!active_depth || !*active_depth || !depths.contains(*active_depth) || !graph.extents.contains(*active_depth) ||
              (!detached_depth &&
               (graph.extents.at(*active_depth)!=graph.extents.at(active_color) ||
                graph.sample_counts.at(*active_depth)!=graph.sample_counts.at(active_color))))))
          return reject("Clear attachment or region unsupported");
        if(verify_physical_grid && !detached_depth && (flags&0x30u) &&
           !graph.HasCompatibleNativeDepthImage(active_color,*active_depth,physical_layout))
          return reject("Clear depth physical native grid mismatch");
        for(uint32_t i=0;i<clear_plan->count;++i) {
          const auto& operation=clear_plan->operations[i];
          const auto size=graph.extents.at(operation.owner);
          const auto selected=operation.clear.flags;
          // Clear writes its selected aspect; it does not depend on
          // previous contents INSIDE the rectangle. Uncovered pixels
          // remain undefined until another proven operation covers them.
          // Resolve and dependent Draw gates below still require full
          // initialization of the exact image/aspect they consume.
          if(selected&1u)record_clear(initialized_color,operation.owner,1u,operation.clear,size);
          if(selected&0x10u) {
            if(operation.clear.depth==1.0f &&
               xdk::IsOriginalFullTargetClear(operation.clear,size.width,size.height))
              far_cleared_shadow_sources.insert(*active_depth);
            else far_cleared_shadow_sources.erase(*active_depth);
            record_clear(initialized_depth,*active_depth,0x10u,operation.clear,size);
          }
          if(selected&0x20u)record_clear(initialized_stencil,*active_depth,0x20u,operation.clear,size);
        }
        break;
      }
      case xdk::CommandKind::Resolve: {
        const auto dest=cmd.gpr[3];
        if(cmd.gpr[1]==4u) {
          const auto id=OriginalDepthResolveSource(cmd,independent_epochs);
          if(final_resolved || !id || !active_depth || *active_depth!=*id ||
             !depths.contains(*id) || dest==front || !dest ||
             colors.contains(dest) || depth_owners.contains(dest) || graph.color_formats.contains(dest))
            return reject("original depth Resolve needs matching D24S8 source");
          const auto src=graph.extents.at(*id);
          bool conflict=false;
          // The first copy to this destination validates all later VS/PS reads.
          // Subsequent tiles reuse that extent and still check their source and region.
          std::optional<xdk::OriginalSurfaceExtent> sampled_extent;
          if(!graph.HasDepthResolve(dest))sampled_extent=observed_depth_destination(cmd,
              graph.float24_depth_owners.contains(*id)?23u:22u,conflict);
          else if(const auto& live=cmd.captured_resolve_destination) {
            const auto expected_format=graph.float24_depth_owners.contains(*id)?23u:22u;
            if(live->object!=dest || live->format!=expected_format ||
               !live->width || !live->height || live->width>8192u || live->height>8192u)
              conflict=true;
            else sampled_extent=xdk::OriginalSurfaceExtent{live->width,live->height};
          }
          if(conflict)return reject("original depth Resolve destination fetch format or extent changed");
          // A full source RECT alone does not establish the destination
          // allocation for an open frame. Wait for an actual descriptor
          // witness rather than guessing a smaller shadow atlas.
          if(open && !sampled_extent && !graph.extents.contains(dest))
            return reject("open depth Resolve destination extent not observed");
          auto dst=sampled_extent.value_or(src);
          if(graph.extents.contains(dest)) {
            if(sampled_extent && graph.extents.at(dest)!=*sampled_extent)
              return reject("original depth Resolve destination extent changed");
            dst=graph.extents.at(dest);
          }
          const auto region=xdk::DecodeOriginalDepthResolveRegion(cmd,src.width,src.height,dst.width,dst.height);
          if(!region)return reject("original depth Resolve rectangle or POINT unsupported");
          const bool full=src==dst && region->IsFull(src.width,src.height);
          // Preserve the established full-image path. For a different or
          // partial destination require its independently observed size.
          if(!full && !sampled_extent && !graph.extents.contains(dest))
            return reject("original depth Resolve missing destination fetch extent");
          if(!full) {
            if(!cmd.captured_resolve_raster)
              return reject("original depth Resolve lacks raster witness");
            const auto raster=native::MapRasterWindow(*cmd.captured_resolve_raster,
                {src.width,src.height},{0,0,src.width,src.height});
            if(!raster)return reject("original depth Resolve raster unsupported");
            const auto& sc=raster->scissor;
            const auto& rect=region->source;
            if(int64_t(rect[0])<sc.left || int64_t(rect[1])<sc.top ||
               int64_t(rect[2])>int64_t(sc.left)+sc.width ||
               int64_t(rect[3])>int64_t(sc.top)+sc.height)
              return reject("original depth Resolve rectangle is clipped");
          }
          // Selector 4 snapshots are sampled ONLY through DepthRR11:
          // R24_UNORM_X8_TYPELESS (or its R32 depth equivalent), R,R,1,1.
          // They cannot be rebound as depth/stencil attachments. #301
          // command 335 clears depth but not stencil; the unused stencil
          // bits of the packed copy need not have defined contents.
          // Retain exact depth-region coverage and all original stencil
          // read checks for real depth/stencil attachments.
          if(!region_ready(initialized_depth,*id,0x10u,region->source))
            return reject("original depth Resolve reads uninitialized source region");
          if(!register_extent(dest,dst) || !register_samples(dest,1u))
            return reject("original depth Resolve destination extent or samples changed");
          const auto [it,inserted]=graph.depth_resolves.emplace(dest,*id);
          if(graph.float24_depth_owners.contains(it->second)!=graph.float24_depth_owners.contains(*id))
            return reject("depth Resolve destination mixes 20e4 and UNORM24 encoding");
          // #287 command 136: another initialized depth surface writes
          // the next region of the same sampled atlas. Preserve both
          // source identities; coverage remains destination-relative.
          if(!inserted && it->second!=*id)
            graph.additional_depth_resolve_sources.emplace(dest,*id);
          resolve_destinations.insert(dest);
          auto& tiles=shadow_atlas_tiles[dest];
          if(!graph.HasFloat24DepthResolve(dest) && cmd.lr==0x8263ba08u &&
             src==xdk::OriginalSurfaceExtent{1024u,1024u} &&
             dst==xdk::OriginalSurfaceExtent{2048u,2048u} &&
             far_cleared_shadow_sources.contains(*id) &&
             region->source==OriginalClearCoverage::Rect{0,0,1024,1024} &&
             (region->destination[0]==0 || region->destination[0]==1024) &&
             (region->destination[1]==0 || region->destination[1]==1024)) {
            const auto bit=1u<<(uint32_t(region->destination[0]/1024)+
                               2u*uint32_t(region->destination[1]/1024));
            if(tiles&bit)tiles|=128u;
            tiles|=bit;
          } else tiles|=128u;
          if(full || (!completed_resolves.contains(dest) &&
             RecordOriginalResolveCoverage(resolve_coverage[dest],*region,
                 src.width,src.height,dst.width,dst.height))) {
            completed_resolves.insert(dest);resolve_coverage.erase(dest);
          }
          break;
        }
        if(graph.HasDepthResolve(dest))return reject("color Resolve aliases depth snapshot");
        const auto selected=xdk::OriginalColorResolveSource(cmd,active_color);
        if(!selected || (cmd.gpr[1] && (!upper_owners[cmd.gpr[1]-1u] ||
             *upper_owners[cmd.gpr[1]-1u]!=*selected)))
          return reject("Resolve source slot chronology");
        const auto source_color=*selected;
        // A full original color clear initializes the entire image even
        // when the pass contains no visible geometry. Such a Resolve is
        // real source content, not an invented or uninitialized texture.
        if(final_resolved)return reject("color Resolve after terminal Resolve");
        if(!colors.contains(source_color))return reject("color Resolve source not registered");
        if(!dest)return reject("color Resolve destination missing");
        if(colors.contains(dest) || depth_owners.contains(dest))
          return reject("color Resolve destination aliases attachment");
        const auto extent=graph.extents.at(source_color);
        auto destination=extent;
        // The rotating front buffer keeps its established exact full-image
        // contract. A nonterminal color texture has its own allocation.
        if(dest!=front && cmd.captured_resolve_destination) {
          const auto& live=*cmd.captured_resolve_destination;
          if(live.object!=dest || !live.width || !live.height ||
             live.width>8192u || live.height>8192u)
            return reject("original color Resolve destination identity or extent");
          destination={live.width,live.height};
          if(destination!=extent) {
            const auto source_format=graph.color_formats.at(source_color);
            const auto expected=(source_format==NativeColorFormat::Rgba8 ||
                source_format==NativeColorFormat::GammaRgba16Unorm)?6u:29u;
            if(live.format!=expected)return reject("original regional color Resolve destination format");
          }
        }
        if(graph.extents.contains(dest) && graph.extents.at(dest)!=destination)
          return reject("original color Resolve destination extent changed");
        const auto region=xdk::DecodeOriginalColorResolveRegion(cmd,extent.width,extent.height,
            destination.width,destination.height);
        if(!region)return reject("unsupported Resolve flags or region");
        const bool full=extent==destination && region->IsFull(extent.width,extent.height);
        // Both single-sample Copy and native multisample regional Resolve
        // consume only the requested source rectangle. Never admit a copy
        // of an undefined region or credit untouched destination texels.
        if(!initialized_color.contains(graph.ColorBacking(source_color)) &&
           !region_ready(initialized_color,source_color,1u,region->source))
          return reject("Resolve requires initialized color target");
        // The original XDK rounds Resolve edges to its eight-texel grid.
        // Do not claim equivalence for unaligned/clipped copies. A partial
        // copy writes only its destination rectangle; untouched texels
        // cannot be sampled until the union of authentic copies is full.
        if(!full) {
          if(cmd.captured_resolve_color_owner!=source_color || !cmd.captured_resolve_raster)return {};
          const auto& raster=*cmd.captured_resolve_raster;
          // An enabled full-target scissor is the same coverage as an
          // unscissored full viewport. Keep rejecting partial clipping:
          // it could change original XDK Resolve semantics.
          if(!native::CoversFullRaster(raster,{extent.width,extent.height}))return {};
          if(dest==front ||
             (graph.extents.contains(dest) && graph.extents.at(dest)!=destination) ||
             (graph.color_formats.contains(dest) &&
              graph.color_formats.at(dest)!=graph.color_formats.at(source_color)))return {};
          for(int32_t v:region->source)if(v&7)return {};
          for(int32_t v:region->destination)if(v&7)return {};
          if(graph.sample_counts.at(source_color)>1u)graph.partial_msaa_sources.insert(source_color);
        }
        // Color-only Resolve reads the selected color image. The original
        // XDK may temporarily retain a different-sized depth binding
        // between SetRenderTarget and SetDepthStencilSurface. Unlike a
        // Draw or a combined Clear, no depth attachment is consumed here.
        if(!register_extent(dest,destination) || !register_samples(dest,1u) ||
           !register_color(dest,NativeResolvedColorFormat(graph.color_formats.at(source_color))))return {};
        if(dest==front) {
          if(open)return reject("terminal Resolve requires closing the open prefix");
          if(width && (extent.width!=width || extent.height!=height))
            return reject("terminal Resolve extent differs from requested screen");
          if(terminal_extent && extent!=*terminal_extent)return reject("terminal extent changed");
          graph.final_color=source_color;graph.front_buffer=dest;final_resolved=true;
        } else {
          resolve_destinations.insert(dest);
          graph.color_resolve_sources[dest].insert(source_color);
          if(full || (!completed_resolves.contains(dest) &&
             RecordOriginalResolveCoverage(resolve_coverage[dest],*region,
                 extent.width,extent.height,destination.width,destination.height))) {
            completed_resolves.insert(dest);resolve_coverage.erase(dest);
          }
        }
        break;
      }
      case xdk::CommandKind::Present:
        if(!final_resolved || cmd.gpr[1]!=front)return {};
        break;
      default:return {};
    }
  }
  if(witness){*witness={};witness->phase="finalize";}
  if((!open && !final_resolved) || (open && final_resolved) ||
     resolve_destinations.size()>kMaxOriginalResolveTargets)
    return reject("missing final Resolve or target limit");
  graph.colors.assign(colors.begin(),colors.end());
  graph.depths.assign(depths.begin(),depths.end());
  graph.resolves.assign(resolve_destinations.begin(),resolve_destinations.end());
  output.format.target_content.initialized_color=initialized_color;
  output.format.target_content.initialized_depth=initialized_depth;
  output.format.target_content.initialized_stencil=initialized_stencil;
  output.format.target_content.partial_clears=partial_clears;
  output.format.target_content.completed_resolves=completed_resolves;
  output.format.target_content.resolve_coverage=resolve_coverage;
  output.format.target_content.far_cleared_shadow_sources=far_cleared_shadow_sources;
  output.format.target_content.shadow_atlas_tiles=shadow_atlas_tiles;
  if(open) {
    // Keep the allocation plan and chronological proof, but deliberately
    // leave every terminal/presentation authority unset. Apply the same
    // real attachment memory limits before returning an allocation plan.
    if(!OriginalTargetGraphFitsBudget(graph,physical_layout,kMaxOriginalSceneImageBytes,true))
      return reject("open graph exceeds native attachment storage budget");
    if(witness){*witness={};witness->phase="accepted_open_prefix";}
    return output;
  }
  output.samples=graph.sample_counts.at(graph.final_color);
  output.format.color=graph.color_formats.at(graph.final_color);
  screen.guest_rt0=graph.final_color;
  screen.guest_depth=depths.empty()?0u:*depths.begin();
  screen.guest_front_buffer=graph.front_buffer;
  screen.exact_guest_to_native_targets_verified=true;
  screen.final_resolve_to_front_buffer_verified=true;
  output.format.original_color_format_verified=true;
  output.format.original_depth_format_verified=true;
  if(witness){*witness={};witness->phase="accepted";}
  return output;
}
} // namespace target_planning_detail
inline std::optional<OriginalSourceTargetFormat> PlanOriginalNativeTargets(
    const xdk::Frame& source,uint32_t width=0,uint32_t height=0,
    const char** rejection=nullptr,const OriginalFullColorOverwrites* overwrites=nullptr,
    OriginalTargetFailureWitness* witness=nullptr,native::Size physical={},
    const OriginalTargetContentHistory* previous_content=nullptr) {
  return target_planning_detail::Plan(source,width,height,rejection,overwrites,witness,
      physical,{},previous_content);
}
// A separate non-presentable result cannot be mistaken for an accepted
// complete frame. Source width/height and front must be independently
// authenticated by the caller, not taken from an earlier arbitrary frame.
struct OriginalOpenTargetPlan {
  OriginalNativeTargetGraph graph;
  uint64_t sequence=0;
  size_t commands=0,draws=0;
  uint32_t device=0,front=0;
  native::Size logical_screen{},physical{};
  bool independent_surface_epochs=false;
};
// Only the open graph describes storage. These defaults are used for
// backend validation, never as proof of a future color or front buffer.
// Every actual graph image carries its own format/sample count.
inline VerifiedSceneFormat OriginalOpenSceneFormat(const OriginalOpenTargetPlan& plan,
    const OriginalFullColorOverwrites* overwrites=nullptr) {
  VerifiedSceneFormat format{};
  format.original_graph=plan.graph;
  format.original_independent_surface_epochs=plan.independent_surface_epochs;
  format.color=plan.graph.colors.empty()?NativeColorFormat::Unknown:
      plan.graph.ColorFormat(plan.graph.colors.front(),NativeColorFormat::Unknown);
  format.depth=plan.graph.depths.empty()?NativeDepthFormat::None:NativeDepthFormat::D24S8;
  format.original_color_format_verified=plan.graph.colors.empty() || format.color!=NativeColorFormat::Unknown;
  format.original_depth_format_verified=true;
  format.original_screen.guest_device=plan.device;
  format.original_screen.exact_guest_to_native_targets_verified=true;
  if(overwrites && overwrites->frame==plan.sequence)format.full_color_overwrites=*overwrites;
  return format;
}
// A front-agnostic prefix owns only independently initialized depth
// surfaces and depth snapshots, never a guessed presentation resource.
inline bool IsFrontAgnosticOpenDepthPlan(const OriginalOpenTargetPlan& plan) noexcept {
  const auto& g=plan.graph;
  if(plan.front || g.first_color || g.final_color || g.front_buffer ||
     !g.colors.empty() || g.depths.empty() || !g.color_formats.empty() ||
     !g.unused_color_bindings.empty() || !g.unused_upper_color_bindings.empty() ||
     !g.color_resolve_sources.empty())return false;
  for(auto id:g.resolves)if(!g.HasDepthResolve(id))return false;
  return true;
}
// The source planner admitted only independent lifetimes and nonterminal
// copies. A front-agnostic graph still owns actual color/depth snapshots;
// the later front must not alias any of them.
inline bool IsFrontAgnosticOpenPlan(const OriginalOpenTargetPlan& plan) noexcept {
  const auto& g=plan.graph;
  if(plan.front || g.final_color || g.front_buffer || !g.active())return false;
  for(auto id:g.resolves) {
    const bool depth=g.HasDepthResolve(id);
    const auto color=g.color_resolve_sources.find(id);
    if(depth==(color!=g.color_resolve_sources.end()))return false;
    if(!depth && color->second.empty())return false;
  }
  for(const auto& [id,owners]:g.color_resolve_sources)
    if(!g.HasResolve(id) || owners.empty())return false;
  return true;
}
inline bool ConflictsWithOpenFrontOwner(const OriginalNativeTargetGraph& g,
    uint32_t front) noexcept {
  if(!front)return true;
  if(g.HasColor(front) || g.HasDepth(front) || g.HasResolve(front) ||
     g.unused_color_bindings.contains(front) || g.extents.contains(front) ||
     g.sample_counts.contains(front) || g.color_formats.contains(front))return true;
  for(const auto& [slot,id]:g.unused_upper_color_bindings)
    if(id==front)return true;
  return false;
}
inline std::optional<OriginalOpenTargetPlan> PlanOriginalNativeTargetPrefix(
    const xdk::Frame& source,uint32_t device,uint32_t front,
    native::Size logical_screen,native::Size physical,
    const char** rejection=nullptr,const OriginalFullColorOverwrites* overwrites=nullptr,
    OriginalTargetFailureWitness* witness=nullptr) {
  auto plan=target_planning_detail::Plan(source,logical_screen.width,logical_screen.height,
      rejection,overwrites,witness,physical,target_planning_detail::OpenScreen{device,front});
  if(!plan)return {};
  OriginalOpenTargetPlan result{std::move(plan->format.original_graph),source.sequence,
      source.commands.size(),source.calls.size(),device,front,logical_screen,physical,
      plan->format.original_independent_surface_epochs};
  if(!front && !IsFrontAgnosticOpenPlan(result))return {};
  return result;
}
// Live-source entry point: no terminal dimensions or previous frame
// required. Unknown front remains a strictly non-presentable prefix.
inline std::optional<OriginalOpenTargetPlan> PlanCapturedOriginalNativeTargetPrefix(
    const xdk::Frame& source,uint32_t front,native::Size physical,
    const char** rejection=nullptr,const OriginalFullColorOverwrites* overwrites=nullptr,
    OriginalTargetFailureWitness* witness=nullptr) {
  const auto screen=xdk::CapturedOriginalEngineScreen(source.commands);
  if(!screen) {
    if(rejection)*rejection="original engine screen identity not observed";
    if(witness){*witness={};witness->phase="engine screen identity";}
    return {};
  }
  return PlanOriginalNativeTargetPrefix(source,screen->device,front,
      {screen->width,screen->height},physical,rejection,overwrites,witness);
}
// Existing VkImage allocations must never change extent, sample count,
// encoding, backing identity or resource kind across admitted deltas.
// New logical selections are allowed, including a formerly unused depth
// binding becoming an actual depth image. This compares storage only:
// the producer must still establish lossless immutable command prefixes.
inline bool CanExtendOriginalOpenTargetStorage(const OriginalOpenTargetPlan& prior,
    const OriginalOpenTargetPlan& next) noexcept {
  if(!prior.independent_surface_epochs || !next.independent_surface_epochs ||
     !prior.sequence || prior.sequence!=next.sequence ||
     !prior.device || prior.device!=next.device ||
     (prior.front ? prior.front!=next.front : !IsFrontAgnosticOpenPlan(prior)) ||
     (!next.front && !IsFrontAgnosticOpenPlan(next)) ||
     prior.logical_screen.width!=next.logical_screen.width ||
     prior.logical_screen.height!=next.logical_screen.height ||
     prior.physical.width!=next.physical.width || prior.physical.height!=next.physical.height ||
     next.commands<prior.commands || next.draws<prior.draws)return false;
  const auto& a=prior.graph;const auto& b=next.graph;
  // Once learned, the terminal owner cannot alias any existing image,
  // logical attachment or snapshot in either graph.
  if(next.front && (ConflictsWithOpenFrontOwner(a,next.front) ||
                   ConflictsWithOpenFrontOwner(b,next.front)))return false;
  native::FrameGeometry frame{};frame.original_guest=prior.logical_screen;frame.world=prior.physical;
  if(!OriginalTargetGraphFitsBudget(a,frame,kMaxOriginalSceneImageBytes,true) ||
     !OriginalTargetGraphFitsBudget(b,frame,kMaxOriginalSceneImageBytes,true) ||
     a.first_color!=b.first_color || a.first_depth!=b.first_depth)return false;
  const auto compatible=[&](uint32_t id) {
    const auto old_extent=a.extents.find(id),new_extent=b.extents.find(id);
    if(old_extent==a.extents.end() || new_extent==b.extents.end() ||
       old_extent->second!=new_extent->second || a.Samples(id,0)!=b.Samples(id,0) ||
       a.ColorBacking(id)!=b.ColorBacking(id) ||
       a.ColorFormat(id,NativeColorFormat::Unknown)!=b.ColorFormat(id,NativeColorFormat::Unknown) ||
       a.float24_depth_owners.contains(id)!=b.float24_depth_owners.contains(id) ||
       a.HasFloat24DepthResolve(id)!=b.HasFloat24DepthResolve(id))return false;
    const auto x=a.HostExtent(id,frame),y=b.HostExtent(id,frame);
    return x.width && x.height && x.width==y.width && x.height==y.height;
  };
  for(auto id:a.colors)if(!b.HasColor(id) || !compatible(id))return false;
  for(auto id:a.depths)if(!b.HasDepthImage(id) || !compatible(id))return false;
  for(auto id:a.resolves)if(!b.HasResolve(id) ||
      a.HasDepthResolve(id)!=b.HasDepthResolve(id) || !compatible(id))return false;
  // Changing the classification of a previous intermediate Resolve into
  // a padded depth atlas would require initialization before its copies.
  // Never retroactively reclassify an already recorded native image.
  for(auto id:a.resolves)
    if(a.three_cascade_atlas_padding.contains(id)!=b.three_cascade_atlas_padding.contains(id))
      return false;
  return true;
}
// Terminal selection may add a final owner, but cannot retroactively
// change the native backing or any allocation in the admitted prefix.
// The caller still verifies exact source chronology and physical frame.
inline bool CanSealOriginalOpenTargetStorage(const OriginalOpenTargetPlan& open,
    const OriginalNativeTargetGraph& complete) {
  if(!open.sequence || !open.device || !complete.front_buffer ||
     (open.front ? complete.front_buffer!=open.front : !IsFrontAgnosticOpenPlan(open)) ||
     !complete.HasColor(complete.final_color))
    return false;
  const auto front=complete.front_buffer,final=complete.final_color;
  if(ConflictsWithOpenFrontOwner(open.graph,front))return false;
  // Plan() registers the terminal destination's metadata, but it is
  // not an intermediate native texture. Validate that description
  // against the chosen image before removing ONLY those three entries.
  // Without this normalization every ordinary terminal Resolve made
  // the previously admitted graph unequal even with unchanged VkImages.
  if(complete.HasColor(front) || complete.HasDepthImage(front) ||
     complete.HasResolve(front) || complete.HasDepthResolve(front))return false;
  const auto front_extent=complete.extents.find(front);
  const auto final_extent=complete.extents.find(final);
  const auto front_format=complete.color_formats.find(front);
  const auto final_format=complete.color_formats.find(final);
  const auto front_samples=complete.sample_counts.find(front);
  if(front_extent==complete.extents.end() || final_extent==complete.extents.end() ||
     front_extent->second!=final_extent->second ||
     front_format==complete.color_formats.end() || final_format==complete.color_formats.end() ||
     front_format->second!=final_format->second ||
     front_samples==complete.sample_counts.end() || front_samples->second!=1u)return false;
  auto storage=complete;
  storage.extents.erase(front);
  storage.color_formats.erase(front);
  storage.sample_counts.erase(front);
  storage.final_color=storage.front_buffer=0;
  return storage==open.graph;
}
// Conservative actual-GPU migration plan for an already authenticated
// complete source. Never use it as proof that an earlier guest front
// buffer or future source command was observable at capture time.
// Each of the two open graphs is derived by the SAME source planner.
struct OriginalSegmentedReplayPlan {
  OriginalOpenTargetPlan initial,extended;
};
inline std::optional<OriginalSegmentedReplayPlan> PlanOriginalSegmentedReplay(
    const xdk::Frame& source,const native::FrameGeometry& physical,
    const VerifiedSceneFormat& verified) {
  if(!xdk::ValidateOriginalCommandTimeline(source))return {};
  const auto& graph=verified.original_graph;
  const auto& screen=verified.original_screen;
  if(!screen.exact_guest_to_native_targets_verified ||
     !screen.final_resolve_to_front_buffer_verified ||
     !screen.guest_device || !screen.guest_front_buffer ||
     graph.front_buffer!=screen.guest_front_buffer ||
     !HasIndependentOriginalSurfaceEpochs(source,&verified.full_color_overwrites,
          OriginalFullColorOverwriteState))return {};
  // The full target/projection/material checks remain mandatory. Do not
  // admit a prefix containing any terminal Resolve or Present.
  size_t terminal=0,draws_before_terminal=0;
  for(;terminal<source.commands.size();++terminal) {
    const auto& c=source.commands[terminal];
    if(c.kind==xdk::CommandKind::Resolve && c.gpr[3]==screen.guest_front_buffer)break;
    if(c.draw_ordinal!=UINT32_MAX)++draws_before_terminal;
  }
  if(terminal<2u || terminal>=source.commands.size() ||
     draws_before_terminal!=source.calls.size())return {};
  xdk::Frame prefix{};
  prefix.sequence=source.sequence;
  prefix.calls.assign(source.calls.begin(),source.calls.end());
  prefix.commands.assign(source.commands.begin(),source.commands.begin()+terminal);
  auto extended=PlanOriginalNativeTargetPrefix(prefix,screen.guest_device,screen.guest_front_buffer,
      physical.original_guest,physical.world,nullptr,&verified.full_color_overwrites);
  if(!extended || !CanSealOriginalOpenTargetStorage(*extended,graph))return {};
  // Only one expansion on this first migration path. Try at most eight
  // real completed Clear/Resolve boundaries; never split a Draw or guess
  // a missing attachment's layout.
  size_t ordinal=0,attempts=0;
  for(size_t i=0;i+1<terminal;++i) {
    const auto& c=source.commands[i];
    if(c.draw_ordinal!=UINT32_MAX)++ordinal;
    if(c.kind!=xdk::CommandKind::ClearF && c.kind!=xdk::CommandKind::Resolve)continue;
    if(++attempts>8u)break;
    xdk::Frame first{};
    first.sequence=source.sequence;
    first.commands.assign(source.commands.begin(),source.commands.begin()+i+1);
    first.calls.assign(source.calls.begin(),source.calls.begin()+ordinal);
    // If the real producer already captured the engine's screen, consume
    // it rather than deriving the first stage's size from final Resolve.
    // Historical fixtures may omit this witness; they keep the explicit
    // complete-source diagnostic route, never a live-prefix authority.
    const auto early_screen=xdk::CapturedOriginalEngineScreen(first.commands);
    if(early_screen && (early_screen->device!=screen.guest_device ||
       early_screen->width!=physical.original_guest.width ||
       early_screen->height!=physical.original_guest.height))continue;
    auto initial=early_screen ?
        PlanCapturedOriginalNativeTargetPrefix(first,0u,physical.world,nullptr,&verified.full_color_overwrites) :
        PlanOriginalNativeTargetPrefix(first,screen.guest_device,0u,
            physical.original_guest,physical.world,nullptr,&verified.full_color_overwrites);
    if(!initial)initial=PlanOriginalNativeTargetPrefix(first,screen.guest_device,screen.guest_front_buffer,
        physical.original_guest,physical.world,nullptr,&verified.full_color_overwrites);
    if(initial && initial->graph!=extended->graph &&
       CanExtendOriginalOpenTargetStorage(*initial,*extended)) {
      // Do not select a boundary at which an inactive logical binding
      // becomes an actual image during expansion. The scene allocator
      // intentionally refuses to change the currently bound image
      // implicitly; the later source selection must own that transition.
      const auto* live=c.kind==xdk::CommandKind::ClearF ?
          c.captured_clear_targets.get():c.captured_resolve_targets.get();
      if(!live)continue;
      const auto rt=live->original_rt0_guest_object,ds=live->original_depth_guest_object;
      if((rt && !initial->graph.HasColor(rt) && extended->graph.HasColor(rt)) ||
         (ds && !initial->graph.HasDepthImage(ds) && extended->graph.HasDepthImage(ds)))
        continue;
      return OriginalSegmentedReplayPlan{std::move(*initial),std::move(*extended)};
    }
  }
  return {};
}
inline bool MatchesVerifiedOriginalXdkDrawTargets(
    const xdk::OriginalVsMatrices& observed,const VerifiedSceneFormat& format,
    bool depth_bound,bool vertex_only=false) noexcept {
  const auto& graph=format.original_graph;
  if(!graph.active())return MatchesVerifiedOriginalXdkMainDrawTargets(
      observed,format.original_screen,depth_bound,vertex_only);
  return format.original_screen.exact_guest_to_native_targets_verified &&
         observed.original_guest_device==format.original_screen.guest_device &&
         (graph.HasColor(observed.original_rt0_guest_object) ||
          (depth_bound && xdk::HasOriginalDepthOnlyFramebuffer(observed))) &&
         graph.HasDepth(observed.original_depth_guest_object) &&
         OriginalDrawDepthAttachment(graph,observed)==depth_bound &&
         observed.original_vertex_declaration_guest_object &&
         observed.original_vs_guest_object &&
         (vertex_only ? !observed.original_ps_guest_object :
                        observed.original_ps_guest_object!=0u);
}
class DiligentSceneTargets {
 public:
  DiligentSceneTargets(Diligent::IRenderDevice* device,
                       Diligent::IDeviceContext* context);
  DiligentSceneTargets(const DiligentSceneTargets&) = delete;
  DiligentSceneTargets& operator=(const DiligentSceneTargets&) = delete;
  ~DiligentSceneTargets() noexcept;
  // Allocate color, matching depth and exact-size resolved color from the
  // SAME host frame geometry. Never substitutes a guest 1280x720 surface.
  bool Prepare(const native::FrameGeometry& frame,
               VerifiedSceneFormat verified);
  // Allocate the first verified non-presentable prefix, then grow only
  // its immutable image store while the scene remains bound. No terminal
  // color or swapchain authority is manufactured by either operation.
  bool PrepareOpen(const native::FrameGeometry& frame,OriginalOpenTargetPlan plan);
  // Seal only a complete authenticated source frame whose allocations
  // are already owned by the open scene. The caller must have verified
  // that the closed source extends the exact immutable recorded prefix.
  // This does not replay the remaining commands or physically Present.
  bool SealOpen(const native::FrameGeometry& frame,const xdk::Frame& source,
      const OriginalFullColorOverwrites* overwrites=nullptr);
  bool SetDepthBound(bool bind);
  bool SetOriginalColorTarget(uint32_t guest);
  // Draw-only MRT scope: all images must already belong to the verified
  // target graph. End the logical scope; compatible MRT draws retain
  // physical bindings, and single-target consumers restore RT0 on demand.
  bool BindOriginalDrawColorTargets(const xdk::OriginalVsMatrices& live,
      const Diligent::GraphicsPipelineDesc& pipeline);
  // Validate the physical DSV against a zero-color vertex-only PSO.
  bool BindOriginalDepthOnlyDrawTarget(const xdk::OriginalVsMatrices& live,
      const Diligent::GraphicsPipelineDesc& pipeline);
  bool RestoreOriginalDrawColorTargets();
  bool EnsureOriginalSingleDrawTarget();
  // Close the implicit host render scope before a real queue submit,
  // without dropping logical owners or clearing any attachment contents.
  bool SuspendForRecordedSegment();
  bool ResumeAfterRecordedSegment();
  native::Size ActiveHostExtent() const noexcept;
  uint32_t ActiveOriginalColor() const noexcept;
  uint32_t ActiveOriginalDepth() const noexcept;
  native::Size ActiveSourceExtent(native::Size fallback) const noexcept;
  bool SetOriginalDepthTarget(uint32_t guest);
  bool ResolveOriginalIntermediate(uint32_t guest_destination,
      const std::optional<xdk::OriginalResolveRegion>& source_region=std::nullopt);
  bool ResolveOriginalDepthIntermediate(uint32_t destination,uint32_t source,
      const std::optional<xdk::OriginalResolveRegion>& source_region=std::nullopt);
  Diligent::ITextureView* IntermediateColorSRV(uint32_t guest_destination,
      OriginalResolvedView view=OriginalResolvedView::Identity) const noexcept;
  // Packed snapshot ownership is distinct from the decoded sampled view.
  // Used to inspect the original integer stencil aspect after a Resolve.
  Diligent::ITexture* IntermediatePackedDepthTexture(uint32_t guest) const noexcept;
  bool DepthBound() const noexcept;
  bool BeginScene(); // does not clear: the real EoR Clear/Depth ABI owns it
  // Execute original XDK ClearF on independently OWNED native RT0/depth.
  // The caller must already prove these host views own the original guest
  // surfaces, and partial guest RECTs must never become full host clears.
  bool ClearVerifiedOriginalXdk(
      const xdk::OriginalXdkClearF& source,native::Size original_guest);
  // Always call after scene draws (even 1x, to unbind the color target).
  // Only an MSAA scene performs a real same-extent Vulkan resolve.
  bool ResolveScene();
  Diligent::ITextureView* ResolvedColorSRV() const noexcept;
  void AbortScene() noexcept;
  void Reset() noexcept;
 private:
  bool PrepareImpl(const native::FrameGeometry& frame,VerifiedSceneFormat verified,
      std::optional<OriginalOpenTargetPlan> open);
  bool BindOriginalAttachments();
  struct State;
  std::unique_ptr<State> state_;
};
} // namespace hulk::eor::gpu
