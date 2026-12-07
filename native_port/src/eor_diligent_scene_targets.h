#pragma once
// Owned host-native color/depth scene images and MSAA resolve for EoR frames.
// No Xenos EDRAM aliasing; no guessed game render-state, sampler or PSO.
// Must run on the render thread of an existing DiligentCore/Vulkan device.
#include "eor_native_frame.h"
#include "native_resolution.h"
#include "eor_original_target_storage.h"
#include "eor_original_clear_coverage.h"
#include "eor_native_sample_relayout.h"
#include "eor_original_surface_backing.h"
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
enum class NativeColorFormat : uint8_t { Unknown, Rgba8, Rgba16Float };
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
  bool active() const noexcept {return !colors.empty();}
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
    if(source.width==frame.original_guest.width && source.height==frame.original_guest.height)
      return frame.world;
    const auto map_owner=[&](uint32_t owner) {
      return MapOriginalOffscreenSampleGrid({source.width,source.height},
          {frame.original_guest.width,frame.original_guest.height},
          {frame.world.width,frame.world.height},SharesNativeSampleGrid(owner),Samples(owner,0));
    };
    const auto resolved=color_resolve_sources.find(id);
    if(resolved!=color_resolve_sources.end()) {
      if(resolved->second.empty())return {};
      std::optional<NativeSampleGrid> inherited;
      for(uint32_t owner:resolved->second) {
        const auto extent=extents.find(owner);
        if(extent==extents.end() || extent->second.width!=source.width ||
           extent->second.height!=source.height || !HasColor(owner))return {};
        const auto mapped=map_owner(owner);
        if(!mapped || (inherited && *inherited!=*mapped))return {};
        inherited=mapped;
      }
      return {inherited->width,inherited->height};
    }
    const auto mapped=map_owner(id);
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
};
// Original USA selector 4: single-sample packed depth snapshot. The exact
// rectangle and destination POINT may name a shadow atlas subregion.
inline std::optional<uint32_t> OriginalDepthResolveSource(const xdk::RawCommand& cmd) noexcept {
  if(cmd.kind!=xdk::CommandKind::Resolve || cmd.gpr[1]!=4u || !cmd.gpr[3] ||
     cmd.gpr[5] || cmd.gpr[6] ||
     ((cmd.gpr[2] || cmd.gpr[4]) && !cmd.captured_resolve) ||
     !cmd.captured_resolve_targets || !cmd.captured_resolve_fixed)return {};
  const auto& live=*cmd.captured_resolve_targets;
  if(live.original_guest_device!=cmd.gpr[0] ||
     cmd.captured_resolve_fixed->original_guest_device!=cmd.gpr[0] || !live.original_depth_guest_object ||
     !live.original_depth_extent)return {};
  const auto size=*live.original_depth_extent;
  const auto surface=cmd.captured_resolve_fixed->ReadOriginalXenosRegister(0x2000u);
  const auto depth=cmd.captured_resolve_fixed->ReadOriginalXenosRegister(0x2002u);
  if(!size.width || !size.height || size.width>8192u || size.height>8192u ||
     !surface || !depth || ((*surface>>16u)&3u) ||
     (*surface&0x3fffu)<size.width)return {};
  if(live.original_depth_description &&
     !xdk::MatchesLogicalSurface(*live.original_depth_description,live.original_depth_guest_object,
         size,1u,(*depth>>16u)&1u,true))return {};
  return live.original_depth_guest_object;
}
// RB_COLOR_MASK may retain write bits for an explicitly unbound slot.
// Only the independently captured full XDK attachment shadow can prove
// that those bits cannot write an image. Preserve the original mask when
// that snapshot is absent; legacy callers must retain their shader proof.
inline std::optional<uint32_t> EffectiveOriginalColorWriteMask(
    const xdk::OriginalVsMatrices& live,uint32_t mask) noexcept {
  if(mask&~0xffffu)return {};
  if(xdk::HasOriginalDepthOnlyFramebuffer(live))return mask?std::nullopt:std::optional<uint32_t>{0u};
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
  if(!mask && xdk::HasOriginalDepthOnlyFramebuffer(live))return 0u;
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
       (format->second!=NativeColorFormat::Rgba8 && format->second!=NativeColorFormat::Rgba16Float) ||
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
inline constexpr bool OriginalUpperColorWritesDisabled(
    uint32_t bound_upper_slots,uint32_t color_mask) noexcept {
  if((bound_upper_slots&~0xeu) || (color_mask&~0xffffu))return false;
  for(uint32_t slot=1;slot<=3;++slot)
    if((bound_upper_slots&(1u<<slot)) && (color_mask&(15u<<(4u*slot))))
      return false;
  return true;
}
inline constexpr size_t kMaxOriginalDepthTargets=16;
inline constexpr size_t kMaxOriginalResolveTargets=32;
inline constexpr uint64_t kMaxOriginalSceneImageBytes=uint64_t{2}<<30;
inline bool OriginalTargetGraphFitsBudget(const OriginalNativeTargetGraph& graph,
    const native::FrameGeometry& frame,
    uint64_t budget=kMaxOriginalSceneImageBytes) noexcept {
  if(!graph.active() || !graph.HasColor(graph.final_color) ||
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
       format!=NativeColorFormat::Rgba16Float)return false;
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
          (!depth && (graph.ColorFormat(dest,NativeColorFormat::Unknown)!=NativeColorFormat::Rgba8 ||
                      graph.ColorFormat(src,NativeColorFormat::Unknown)!=NativeColorFormat::Rgba8)))return false;
      const auto a=graph.HostExtent(src,frame),b=graph.HostExtent(dest,frame);
      const auto sa=graph.Samples(src,0),sb=graph.Samples(dest,0);
      if(!a.width || !a.height || !b.width || !b.height ||
         !((sa==1u && sb==4u && uint64_t(b.width)*2u==a.width && uint64_t(b.height)*2u==a.height) ||
           (sa==4u && sb==1u && uint64_t(a.width)*2u==b.width && uint64_t(a.height)*2u==b.height)))return false;
    }
    return true;
  };
  for(const auto id:graph.float24_depth_owners)
    if(!graph.HasDepthImage(id) || (graph.Samples(id,0)!=1u && graph.Samples(id,0)!=2u && graph.Samples(id,0)!=4u))return false;
  if(!check_relayouts(graph.color_sample_relayouts,false) ||
     !check_relayouts(graph.depth_sample_relayouts,true))return false;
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
         graph.ColorFormat(id,NativeColorFormat::Unknown)!=NativeColorFormat::Rgba8 ||
         graph.ColorFormat(backing,NativeColorFormat::Unknown)!=NativeColorFormat::Rgba8)return false;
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
      if(bytes>remaining)return false;remaining-=bytes;
    }
  }
  for(auto id:graph.partial_msaa_sources)
    if(!graph.HasColor(id) || graph.Samples(id,0)<=1 || !charge(id,false,true))return false;
  // The final scene has an additional single-sample image only for MSAA.
  if(graph.Samples(graph.final_color,0)>1 && !charge(graph.final_color,false,true))return false;
  return true;
}
struct OriginalFullColorOverwrites {
  uint64_t frame=0;
  std::set<uint32_t> ordinals;
  bool operator==(const OriginalFullColorOverwrites&) const=default;
  bool Contains(uint64_t sequence,uint32_t ordinal) const noexcept {
    return frame && frame==sequence && ordinals.contains(ordinal);
  }
};
struct VerifiedSceneFormat {
  NativeColorFormat color = NativeColorFormat::Unknown;
  NativeDepthFormat depth = NativeDepthFormat::Unknown;
  bool original_color_format_verified = false;
  bool original_depth_format_verified = false;
  VerifiedOriginalXdkScreen original_screen;
  OriginalNativeTargetGraph original_graph;
  OriginalFullColorOverwrites full_color_overwrites;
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
struct OriginalSourceTargetFormat {
  VerifiedSceneFormat format;
  uint32_t samples=0;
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
  if(color_code==0u)result.format.color=NativeColorFormat::Rgba8;
  else if(color_code==7u)result.format.color=NativeColorFormat::Rgba16Float;
  else return std::nullopt;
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
template<size_t N>
inline bool OriginalSampledTargetsReady(uint32_t mask,uint32_t valid,
    const std::array<uint32_t,N>& objects,
    const std::array<std::array<uint32_t,6>,N>& fetches,
    const std::set<uint32_t>& colors,const std::set<uint32_t>& depths,
    const std::set<uint32_t>& declared_resolves,const std::set<uint32_t>& completed_resolves,
    const std::map<uint32_t,xdk::OriginalSurfaceExtent>& extents) {
  static_assert(N>0 && N<32);
  if(mask&~((uint32_t{1}<<N)-1u))return false;
  for(size_t slot=0;slot<N;++slot) {
    if(!(mask&(1u<<slot)))continue;
    const auto texture=objects[slot];
    if(!texture || colors.contains(texture) || depths.contains(texture))return false;
    if(!declared_resolves.contains(texture))continue;
    if(!completed_resolves.contains(texture) || !(valid&(1u<<slot)))return false;
    const auto extent=extents.find(texture);
    if(extent==extents.end())return false;
    const auto& fetch=fetches[slot];
    if((fetch[5]>>9&3u)!=1u || (fetch[2]>>26) ||
       (fetch[2]&8191u)+1u!=extent->second.width ||
       ((fetch[2]>>13)&8191u)+1u!=extent->second.height)return false;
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
inline constexpr bool OriginalDepthReadsPrior(uint32_t control) noexcept {
  const uint32_t compare=(control>>4u)&7u;
  return (control&2u) && compare!=0u && compare!=7u;
}
// Match the native PSO's source-proven triangle-list culling. Do not
// infer winding or culling for points, unverified topology or invalid state.
inline uint32_t OriginalStencilRasterFaces(const xdk::RawDraw& draw,
    const xdk::OriginalXdkFixedGraphicsState& fixed) noexcept {
  if(xdk::IsOriginalRuntimeRectDraw(draw))return 1u;
  bool triangles=false;
  if(const auto indexed=xdk::DecodeOriginalIndexedXdkCall(draw))
    triangles=indexed->primitive==4u && indexed->index_count>=3u &&
              indexed->index_count%3u==0u;
  else if(const auto plain=xdk::DecodeOriginalVerticesXdkCall(draw))
    triangles=plain->primitive==4u && plain->vertex_count>=3u &&
              plain->vertex_count%3u==0u;
  const auto raster=fixed.ReadOriginalXenosRegister(0x2205u);
  if(!triangles || !raster)return 3u;
  const auto cull=*raster&3u;
  return cull==1u?2u:cull==2u?1u:3u;
}
// A missing mask never proves that a nonconstant test rejects.
inline bool OriginalStencilMayPass(const xdk::OriginalXdkFixedGraphicsState& fixed,
                                   uint32_t control,uint32_t faces=3u) noexcept {
  if(!(control&1u))return true;
  const auto may_pass=[](uint32_t compare,const std::optional<uint32_t>& masks) noexcept {
    if(compare==0u)return false;
    if(compare==7u || !masks || ((*masks>>8u)&255u))return true;
    return compare==2u || compare==3u || compare==6u;
  };
  if(!(control&0x80u))
    return may_pass((control>>8u)&7u,fixed.ReadOriginalXenosRegister(0x210du));
  return ((faces&1u) && may_pass((control>>8u)&7u,fixed.ReadOriginalXenosRegister(0x210du))) ||
      ((faces&2u) && may_pass((control>>20u)&7u,fixed.ReadOriginalXenosRegister(0x210cu)));
}
inline constexpr bool OriginalDepthMayPass(uint32_t control) noexcept {
  return !(control&2u) || ((control>>4u)&7u)!=0u;
}
inline bool OriginalStencilReadsPrior(const xdk::OriginalXdkFixedGraphicsState& fixed,
                                      uint32_t control,uint32_t faces=3u) noexcept {
  if(!(control&1u))return false;
  const auto front=fixed.ReadOriginalXenosRegister(0x210du);
  const auto back=fixed.ReadOriginalXenosRegister(0x210cu);
  if(!front || !back)return true;
  const auto reads=[control](uint32_t face,uint32_t masks) noexcept {
    const auto compare=face&7u;
    const bool compare_constant=compare==0u || compare==7u || !((masks>>8u)&255u);
    if(!compare_constant)return true;
    const auto writes=(masks>>16u)&255u;
    if(!writes)return false;
    // Only a reachable stencil operation can consume old stencil.
    // Preserve the conservative rule for partial replacement and
    // never count an independent Draw as a full attachment clear.
    const auto reads_op=[writes](uint32_t op) noexcept {
      return op && (op>2u || writes!=255u);
    };
    // With a zero comparison mask both operands are zero.
    const bool stencil_pass=compare==2u || compare==3u || compare==6u || compare==7u;
    if(!stencil_pass)return reads_op((face>>3u)&7u);
    const auto depth_compare=(control>>4u)&7u;
    const bool depth_enabled=(control&2u)!=0u;
    const bool can_zpass=!depth_enabled || depth_compare!=0u;
    const bool can_zfail=depth_enabled && depth_compare!=7u;
    return (can_zpass && reads_op((face>>6u)&7u)) ||
           (can_zfail && reads_op((face>>9u)&7u));
  };
  if(!(control&0x80u))return reads(control>>8u,*front);
  return ((faces&1u) && reads(control>>8u,*front)) ||
         ((faces&2u) && reads(control>>20u,*back));
}
inline bool OriginalColorReadsPrior(const xdk::OriginalXdkFixedGraphicsState& fixed,
                                    uint32_t slot) noexcept {
  const auto state=xdk::ReadOriginalColorSlotState(fixed,slot);
  if(!state)return true;
  if(!state->component_mask)return false;
  // ADD/SUBTRACT/REV_SUBTRACT with zero destination coefficient and
  // a supported source-only factor do not observe the previous color.
  // MIN/MAX read both operands; destination-dependent source factors,
  // including source-alpha-saturate, still require prior contents.
  // This test alone never credits a partial Draw with full coverage.
  const auto reads=[](uint32_t equation,bool alpha) noexcept {
    const auto source=equation&31u,dest=(equation>>8u)&31u,op=(equation>>5u)&7u;
    if(dest || (op!=0u && op!=1u && op!=4u))return true;
    return !(source==0u || source==1u || source==6u || source==7u ||
             (source>=12u && source<=15u) ||
             (!alpha && (source==4u || source==5u)));
  };
  return ((state->component_mask&7u) && reads(state->blend,false)) ||
         ((state->component_mask&8u) && reads(state->blend>>16u,true));
}
// Fixed-function half of a full-image overwrite proof. Shader writes and
// exact clip-space geometry are independently verified by the live producer.
inline bool OriginalFullColorOverwriteState(const xdk::OriginalVsMatrices& live,
    const xdk::OriginalXdkFixedGraphicsState& fixed,bool rect_list=false) noexcept {
  if(!live.original_color_extent || !live.raster ||
     live.original_guest_device!=fixed.original_guest_device ||
     !native::CoversOriginalFullRaster(*live.raster,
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
  return effective && *effective==15u && !OriginalColorReadsPrior(fixed,0u) &&
      !(*depth&1u) && (!(*depth&2u) || ((*depth>>4u)&7u)==7u) &&
      !(*color&16u) && (!(*color&8u) || (*color&7u)==7u) &&
      !(*raster&3u) && !(*raster&(3u<<3u)) && !(*raster&(7u<<11u)) &&
      (rect_list || !xdk::RectPerspectiveDisabled(*raster)) && !(*clip&0x3fu) && !((*surface>>16u)&3u);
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
};
// Terminal retail wrappers may identify the last screen color with a
// different XDK object. Prove this handoff chronologically, independently
// of earlier shadow and quarter-resolution passes. Original register
// layout is a source witness only; host storage is one ordinary texture.
inline std::optional<std::pair<uint32_t,uint32_t>> OriginalTerminalColorHandoff(
    const xdk::Frame& source) {
  if(source.commands.empty())return {};
  const uint32_t front=source.commands.back().gpr[1];
  const auto terminal=std::find_if(source.commands.begin(),source.commands.end(),
      [&](const auto& cmd){return cmd.kind==xdk::CommandKind::Resolve && cmd.gpr[3]==front;});
  if(terminal==source.commands.end() || terminal->gpr[1] ||
     !terminal->captured_resolve_targets || !terminal->captured_resolve_fixed)return {};
  const auto& live=*terminal->captured_resolve_targets;
  const auto& fixed=*terminal->captured_resolve_fixed;
  using Layout=std::array<uint32_t,4>;
  const auto layout=[](const xdk::OriginalVsMatrices& s,const xdk::OriginalXdkFixedGraphicsState& f)
      ->std::optional<Layout> {
    if(!s.original_rt0_guest_object || !s.original_color_extent || !s.original_color_attachments ||
       s.original_guest_device!=f.original_guest_device)return {};
    const auto& attachments=*s.original_color_attachments;
    if(attachments[0].guest_object!=s.original_rt0_guest_object ||
       attachments[0].extent!=s.original_color_extent)return {};
    for(size_t i=1;i<4;++i)if(attachments[i].guest_object)return {};
    const auto pitch=f.ReadOriginalXenosRegister(0x2000u);
    const auto color=f.ReadOriginalXenosRegister(0x2001u);
    const auto size=*s.original_color_extent;
    if(!pitch || !color || !size.width || !size.height || size.width>8192u || size.height>8192u ||
       (*pitch&0x3fffu)<size.width || ((*pitch>>16u)&3u) || ((*color>>16u)&15u))return {};
    if(!Original32BitSampleRange(*pitch&0x3fffu,size.height,1u,*color&0x7ffu))return {};
    return Layout{*pitch,*color,size.width,size.height};
  };
  const auto expected=layout(live,fixed);
  const uint32_t dest=live.original_rt0_guest_object;
  if(!expected || terminal->captured_resolve_color_owner!=dest)return {};
  const auto color_range=Original32BitSampleRange((*expected)[0]&0x3fffu,
      (*expected)[3],1u,(*expected)[1]&0x7ffu);
  if(!color_range)return {};
  const auto depth_disjoint=[&](const xdk::OriginalVsMatrices& s,
                                const xdk::OriginalXdkFixedGraphicsState& f) {
    if(!s.original_depth_guest_object || !s.original_depth_extent)return false;
    const auto pitch=f.ReadOriginalXenosRegister(0x2000u);
    const auto depth=f.ReadOriginalXenosRegister(0x2002u);
    const auto size=*s.original_depth_extent;
    if(!pitch || !depth || !size.width || !size.height || size.width>8192u || size.height>8192u ||
       (*pitch&0x3fffu)<size.width || ((*pitch>>16u)&3u) || ((*depth>>16u)&1u))return false;
    const auto range=Original32BitSampleRange(*pitch&0x3fffu,size.height,1u,*depth&0x7ffu);
    return range && range->Disjoint(*color_range);
  };
  // Do not globally alias an owner that was used earlier in this frame.
  // The only newly shared owner is the terminal, read-only wrapper.
  size_t terminal_index=static_cast<size_t>(terminal-source.commands.begin());
  bool terminal_bind=false;
  uint32_t writer=0;
  for(size_t i=terminal_index;i>0;) {
    const auto& cmd=source.commands[--i];
    if(cmd.kind==xdk::CommandKind::SetRenderTarget) {
      if(cmd.gpr[1]>3u || (cmd.gpr[1] && cmd.gpr[2]))return {};
      if(!cmd.gpr[1] && cmd.gpr[2]==dest) {
        if(terminal_bind || writer)return {};
        terminal_bind=true;
      }
      continue;
    }
    if(cmd.kind==xdk::CommandKind::SetDepthStencilSurface)continue;
    if(cmd.kind==xdk::CommandKind::Resolve) {
      if(!writer)return {}; // no intervening copy/clear semantics inferred
      continue;
    }
    const xdk::OriginalVsMatrices* s=nullptr;
    const xdk::OriginalXdkFixedGraphicsState* f=nullptr;
    bool writes_color=false,consumes_depth=false;
    if(cmd.draw_ordinal!=UINT32_MAX) {
      if(cmd.draw_ordinal>=source.calls.size())return {};
      const auto& d=source.calls[cmd.draw_ordinal];
      if(!d.observed_vs_matrices || !d.observed_shader_constants ||
         !d.observed_shader_constants->fixed_graphics_state)return {};
      s=&*d.observed_vs_matrices;f=&*d.observed_shader_constants->fixed_graphics_state;
      const auto mask=f->ReadOriginalXenosRegister(0x2104u);
      const auto control=f->ReadOriginalXenosRegister(0x2200u);
      if(!mask || !control || (*mask&~15u))return {};
      writes_color=(*mask&15u)!=0u;
      consumes_depth=(*control&3u)!=0u;
    } else if(cmd.kind==xdk::CommandKind::ClearF) {
      if(!cmd.captured_clear || !cmd.captured_clear_targets || !cmd.captured_clear_fixed)return {};
      s=cmd.captured_clear_targets.get();f=cmd.captured_clear_fixed.get();
      const auto flags=cmd.captured_clear->flags;
      if(flags&~0x31u)return {};
      writes_color=(flags&1u)!=0u;
      consumes_depth=(flags&0x30u)!=0u;
    } else return {};
    if(s->original_rt0_guest_object==dest)return {};
    // Once the last writer is found, older unrelated passes cannot
    // invalidate this final-only handoff. The normal graph still
    // independently proves initialization of the writer's image.
    if(writer)continue;
    if(s->original_guest_device!=live.original_guest_device ||
       (consumes_depth && !depth_disjoint(*s,*f)))return {};
    if(writes_color) {
      if(!terminal_bind || layout(*s,*f)!=expected)return {};
      writer=s->original_rt0_guest_object;
      // Earlier passes are checked only for reuse of the terminal ID.
      // They may include shadow storage and other attachment extents.
      for(size_t j=0;j<i;++j) {
        const auto& earlier=source.commands[j];
        if(earlier.kind==xdk::CommandKind::SetRenderTarget && earlier.gpr[2]==dest)return {};
        if(earlier.kind==xdk::CommandKind::Resolve &&
           (earlier.captured_resolve_color_owner==dest || earlier.gpr[3]==dest))return {};
        const xdk::OriginalVsMatrices* e=nullptr;
        if(earlier.draw_ordinal!=UINT32_MAX) {
          const auto& d=source.calls[earlier.draw_ordinal];
          if(d.observed_vs_matrices)e=&*d.observed_vs_matrices;
        } else if(earlier.captured_clear_targets)e=earlier.captured_clear_targets.get();
        if(e && (e->original_rt0_guest_object==dest ||
          std::find(e->original_texture_guest_objects.begin(),e->original_texture_guest_objects.end(),dest)!=
              e->original_texture_guest_objects.end() ||
          std::find(e->original_vertex_texture_guest_objects.begin(),e->original_vertex_texture_guest_objects.end(),dest)!=
              e->original_vertex_texture_guest_objects.end()))return {};
      }
      return std::pair{dest,writer};
    }
  }
  return {};
}
// A fixed rejection label never contains private resource addresses or data.
inline std::optional<OriginalSourceTargetFormat> PlanOriginalNativeTargets(
    const xdk::Frame& source,uint32_t width=0,uint32_t height=0,
    const char** rejection=nullptr,const OriginalFullColorOverwrites* overwrites=nullptr,
    OriginalTargetFailureWitness* witness=nullptr,native::Size physical={}) {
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
  if(!xdk::ValidateOriginalCommandTimeline(source))return reject("invalid command timeline");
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
  std::map<uint32_t,std::array<uint32_t,4>> backing_witnesses;
  std::vector<OriginalSampleRange> depth_source_ranges;
  bool backing_complete=true,resolve_backing_observed=false;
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
  const auto observed_depth_destination=[&](const xdk::RawCommand& resolve,bool& conflict)
      ->std::optional<xdk::OriginalSurfaceExtent> {
    std::optional<xdk::OriginalSurfaceExtent> found;
    const auto encoding=resolve.captured_resolve_fixed?resolve.captured_resolve_fixed->ReadOriginalXenosRegister(0x2002u):std::nullopt;
    if(!encoding){conflict=true;return {};}
    const auto expected_format=((*encoding>>16u)&1u)?23u:22u;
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
      if(!surface || !depth || ((*surface>>16u)&3u)>2u ||
         (((*depth>>16u)&1u) && draw) || (*surface&0x3fffu)<extent.width)
        return fail("detached depth surface format, pitch or samples unsupported");
      if(draw && (!state.raster || !native::MapOriginalRasterWindow(*state.raster,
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
      backing_complete=false;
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
    if((*surface&0x3fffu)<extent.width)return fail("original surface pitch smaller than attachment");
    if(draw && (!state.raster ||
        !native::MapOriginalRasterWindow(*state.raster,{extent.width,extent.height},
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
    // Exact single-sample RGBA8 source layout; reject partial overlap,
    // incompatible formats, tiling wrap and simultaneous MRT aliases.
    const auto color_info=fixed.ReadOriginalXenosRegister(0x2001u);
    const auto depth_info=fixed.ReadOriginalXenosRegister(0x2002u);
    const auto pitch=*surface&0x3fffu;
    const auto color_range=color_info?
        Original32BitSampleRange(pitch,extent.height,1u,*color_info&0x7ffu):std::nullopt;
    if(format->samples!=1u || format->format.color!=NativeColorFormat::Rgba8 ||
       !color_range ||
       !state.original_color_attachments || (clear_flags&0xeu))backing_complete=false;
    else {
      const auto& attachments=*state.original_color_attachments;
      if(attachments[0].guest_object!=state.original_rt0_guest_object ||
         attachments[0].extent!=state.original_color_extent)backing_complete=false;
      for(uint32_t slot=1;slot<4u;++slot)
        if(attachments[slot].guest_object)backing_complete=false;
      const std::array<uint32_t,4> layout{*surface,*color_info,extent.width,extent.height};
      const auto [it,inserted]=backing_witnesses.emplace(state.original_rt0_guest_object,layout);
      if(!inserted && it->second!=layout)backing_complete=false;
      if(depth_consumed) {
        const auto depth_range=depth_info?
            Original32BitSampleRange(pitch,extent.height,1u,*depth_info&0x7ffu):std::nullopt;
        if(!depth_range || !state.original_depth_extent || *state.original_depth_extent!=extent)
          backing_complete=false;
        else depth_source_ranges.push_back(*depth_range);
      }
    }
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
        const auto native_format=color->format==0u ? NativeColorFormat::Rgba8 :
            color->format==7u ? NativeColorFormat::Rgba16Float : NativeColorFormat::Unknown;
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
      if(!cmd.captured_clear_targets || !cmd.captured_clear_fixed ||
         cmd.captured_clear_targets->original_guest_device!=cmd.gpr[0] ||
         !cmd.captured_clear ||
         !register_targets(*cmd.captured_clear_targets,*cmd.captured_clear_fixed,nullptr,
                           (cmd.captured_clear->flags&0x30u)!=0,cmd.captured_clear->flags))
        return reject(surface_failure?surface_failure:"Clear surface format, extent or samples");
    } else if(cmd.kind==xdk::CommandKind::Resolve) {
      if(cmd.gpr[1]==4u) {
        backing_complete=false;
        const auto id=OriginalDepthResolveSource(cmd);
        const auto encoding=cmd.captured_resolve_fixed?cmd.captured_resolve_fixed->ReadOriginalXenosRegister(0x2002u):std::nullopt;
        if(!id || !encoding || !register_extent(*id,*cmd.captured_resolve_targets->original_depth_extent) ||
           !register_samples(*id,1u) || !register_depth(*id,((*encoding>>16u)&1u)?NativeDepthFormat::D24FS8:NativeDepthFormat::D24S8))return reject("unverified original depth Resolve surface or encoding");
        depths.insert(*id);output.format.depth=NativeDepthFormat::D24S8;
        continue;
      }
      // The selected upper slot owns its own format and extent. RT0
      // may be detached or have an unrelated layout. Capture and check
      // the actual RB_COLOR_INFO for that slot, not the RT0 register.
      if(cmd.gpr[1]>=1u && cmd.gpr[1]<=3u) {
        backing_complete=false;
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
           !a.extent || !surface || !color || ((*surface>>16u)&3u)>2u ||
           (*surface&0x3fffu)<a.extent->width)
          return reject("upper color Resolve source layout");
        if(a.description && !xdk::MatchesLogicalSurface(*a.description,a.guest_object,*a.extent,
             1u<<((*surface>>16u)&3u),color->format,false))
          return reject("upper color Resolve logical image description");
        const auto format=color->format==0u?NativeColorFormat::Rgba8:
            color->format==7u?NativeColorFormat::Rgba16Float:NativeColorFormat::Unknown;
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
        backing_complete=false;
        continue;
      }
      if(cmd.captured_resolve_targets->original_guest_device!=cmd.gpr[0] ||
         cmd.captured_resolve_targets->original_rt0_guest_object!=cmd.captured_resolve_color_owner ||
         !register_targets(*cmd.captured_resolve_targets,*cmd.captured_resolve_fixed,nullptr,false))
        return reject(surface_failure?surface_failure:"Resolve surface format, extent or samples");
      resolve_backing_observed=true;
    } else if(cmd.kind==xdk::CommandKind::ClearF)backing_complete=false;
  }
  // Only a complete single-layout sequence with independently captured
  // Resolve storage can share its host image. Other layouts stay strict.
  if(resolve_backing_observed && backing_complete && colors.size()>1u &&
     backing_witnesses.size()==colors.size()) {
    const auto& common=backing_witnesses.begin()->second;
    const auto color_range=Original32BitSampleRange(common[0]&0x3fffu,common[3],1u,common[1]&0x7ffu);
    bool exact=color_range && std::all_of(backing_witnesses.begin(),backing_witnesses.end(),
        [&](const auto& entry){return entry.second==common;});
    if(color_range)for(const auto& depth_range:depth_source_ranges)
      if(!depth_range.Disjoint(*color_range))exact=false;
    if(exact)for(const auto id:colors)
      if(id!=*colors.begin())graph.identical_color_backing.emplace(id,*colors.begin());
  }
  // A mixed-size frame can still have a proven final-only color handoff.
  if(graph.identical_color_backing.empty()) {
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
  const auto front=source.commands.back().gpr[1];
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
     !output.samples || colors.empty() ||
     colors.size()>kMaxOriginalColorTargets || depth_owners.size()>kMaxOriginalDepthTargets)return {};
  if(!front || colors.contains(front) || depth_owners.contains(front))return {};
  // All physical Draw/Clear owners are now known; later chronology uses
  // this immutable set to split original multi-color clears safely.
  graph.colors.assign(colors.begin(),colors.end());
  graph.depths.assign(depths.begin(),depths.end());
  // #312: the source switches both single RT0 and DSV together, with
  // explicit detach/bind pairs and no intermediate consuming command.
  // Authorize native sample relayout ONLY for a never-before-bound owner,
  // an exact source layout and two disjoint complete 32-bit sample ranges.
  // The chronology below still proves the prior contents are initialized.
  const auto observe_relayouts=[&]() {
    std::set<uint32_t> seen_color,seen_depth;
    const auto capture=[&](const xdk::RawCommand& event) {
      using Snapshot=std::pair<const xdk::OriginalVsMatrices*,const xdk::OriginalXdkFixedGraphicsState*>;
      if(event.draw_ordinal<source.calls.size()) {
        const auto& d=source.calls[event.draw_ordinal];
        return Snapshot{d.observed_vs_matrices?&*d.observed_vs_matrices:nullptr,
            d.observed_shader_constants && d.observed_shader_constants->fixed_graphics_state?
            &*d.observed_shader_constants->fixed_graphics_state:nullptr};
      }
      if(event.kind==xdk::CommandKind::ClearF)
        return Snapshot{event.captured_clear_targets.get(),event.captured_clear_fixed.get()};
      if(event.kind==xdk::CommandKind::Resolve && event.gpr[1]==0u)
        return Snapshot{event.captured_resolve_targets.get(),event.captured_resolve_fixed.get()};
      return Snapshot{};
    };
    using Layouts=std::pair<OriginalSampleLayout,OriginalSampleLayout>;
    const auto layouts=[](const xdk::OriginalVsMatrices* v,const xdk::OriginalXdkFixedGraphicsState* f)
        ->std::optional<Layouts> {
      if(!v || !f || !v->original_guest_device || v->original_guest_device!=f->original_guest_device ||
         !v->original_rt0_guest_object || !v->original_depth_guest_object ||
         !v->original_color_extent || !v->original_depth_extent ||
         v->original_color_extent!=v->original_depth_extent || !v->original_color_attachments)return {};
      const auto& a=*v->original_color_attachments;
      if(a[0].guest_object!=v->original_rt0_guest_object || a[0].extent!=v->original_color_extent)return {};
      for(uint32_t j=1;j<4u;++j)if(a[j].guest_object)return {};
      const auto surface=f->ReadOriginalXenosRegister(0x2000u);
      const auto color=f->ReadOriginalXenosRegister(0x2001u);
      const auto depth=f->ReadOriginalXenosRegister(0x2002u);
      if(!surface || !color || !depth || ((*surface>>16u)&3u)>2u ||
         ((*color>>16u)&15u))return {};
      const auto size=*v->original_color_extent;
      const auto samples=1u<<((*surface>>16u)&3u);
      if(samples!=1u && samples!=4u)return {};
      const auto pitch=*surface&0x3fffu;
      const auto c=*color&0x7ffu,d=*depth&0x7ffu;
      const auto color_range=Original32BitSampleRange(pitch,size.height,samples,c);
      const auto depth_range=Original32BitSampleRange(pitch,size.height,samples,d);
      if(!color_range || !depth_range || !color_range->Disjoint(*depth_range))return {};
      return Layouts{{size.width,size.height,pitch,samples,c},{size.width,size.height,pitch,samples,d}};
    };
    for(size_t i=0;i<source.commands.size();++i) {
      const auto& event=source.commands[i];
      if(i && i+4u<source.commands.size() && event.kind==xdk::CommandKind::SetRenderTarget &&
         event.gpr[1]==0u && event.gpr[2]==0u) {
        const auto& cb=source.commands[i+1u];
        const auto& du=source.commands[i+2u];
        const auto& db=source.commands[i+3u];
        if(cb.kind==xdk::CommandKind::SetRenderTarget && cb.gpr[1]==0u && cb.gpr[2] &&
           du.kind==xdk::CommandKind::SetDepthStencilSurface && !du.gpr[1] &&
           db.kind==xdk::CommandKind::SetDepthStencilSurface && db.gpr[1] &&
           cb.gpr[0]==screen.guest_device && du.gpr[0]==screen.guest_device && db.gpr[0]==screen.guest_device &&
           !seen_color.contains(cb.gpr[2]) && !seen_depth.contains(db.gpr[1])) {
          const auto [old_v,old_f]=capture(source.commands[i-1u]);
          const auto [new_v,new_f]=capture(source.commands[i+4u]);
          const auto a=layouts(old_v,old_f),b=layouts(new_v,new_f);
          if(a && b && old_v->original_guest_device==screen.guest_device &&
             new_v->original_guest_device==screen.guest_device &&
             new_v->original_rt0_guest_object==cb.gpr[2] &&
             new_v->original_depth_guest_object==db.gpr[1] &&
             old_v->original_rt0_guest_object!=cb.gpr[2] && old_v->original_depth_guest_object!=db.gpr[1] &&
             colors.contains(old_v->original_rt0_guest_object) && colors.contains(cb.gpr[2]) &&
             depths.contains(old_v->original_depth_guest_object) && depths.contains(db.gpr[1]) &&
             graph.ColorFormat(old_v->original_rt0_guest_object,NativeColorFormat::Unknown)==NativeColorFormat::Rgba8 &&
             graph.ColorFormat(cb.gpr[2],NativeColorFormat::Unknown)==NativeColorFormat::Rgba8 &&
             old_f->ReadOriginalXenosRegister(0x2001u)==new_f->ReadOriginalXenosRegister(0x2001u) &&
             old_f->ReadOriginalXenosRegister(0x2002u)==new_f->ReadOriginalXenosRegister(0x2002u) &&
             SameOriginalFourSampleRectangle(a->first,b->first) &&
             SameOriginalFourSampleRectangle(a->second,b->second)) {
            graph.color_sample_relayouts.emplace(cb.gpr[2],old_v->original_rt0_guest_object);
            graph.depth_sample_relayouts.emplace(db.gpr[1],old_v->original_depth_guest_object);
          }
        }
      }
      if(event.kind==xdk::CommandKind::SetRenderTarget && event.gpr[1]==0u && event.gpr[2])
        seen_color.insert(event.gpr[2]);
      if(event.kind==xdk::CommandKind::SetDepthStencilSurface && event.gpr[1])
        seen_depth.insert(event.gpr[1]);
      if(const auto [v,f]=capture(event);v && f) {
        if(v->original_rt0_guest_object)seen_color.insert(v->original_rt0_guest_object);
        if(v->original_depth_guest_object)seen_depth.insert(v->original_depth_guest_object);
      }
    }
  };
  observe_relayouts();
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
  std::set<uint32_t> declared_resolves,completed_resolves;
  std::map<uint32_t,OriginalClearCoverage> resolve_coverage;
  std::set<uint32_t> far_cleared_shadow_sources;
  // Bits 0..3: exact nonoverlapping 1024-square copies; bit 7 rejects
  // any other producer or repeated tile for this compatibility path.
  std::map<uint32_t,uint32_t> shadow_atlas_tiles;
  for(const auto& cmd:source.commands)
    if(cmd.kind==xdk::CommandKind::Resolve && cmd.gpr[3]!=front)
      declared_resolves.insert(cmd.gpr[3]);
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
        const auto raster=native::MapOriginalRasterWindow(*gpu.raster,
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
          const auto mapped=native::MapOriginalRasterWindow(*gpu.raster,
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
             registers.pixel_fetch,color_owners,depth_owners,declared_resolves,completed_resolves,graph.extents))
        return reject("Draw pixel texture target not ready");
      if(draw.observed_live_vertex_shader_header &&
         draw.observed_live_vertex_shader_header->vertex_sampling &&
         !OriginalSampledTargetsReady(
             draw.observed_live_vertex_shader_header->vertex_sampling->sampled_slots,
             registers.valid_vertex_fetch,gpu.original_vertex_texture_guest_objects,
             registers.vertex_fetch,color_owners,depth_owners,declared_resolves,completed_resolves,graph.extents))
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
          const auto id=OriginalDepthResolveSource(cmd);
          if(final_resolved || !id || !active_depth || *active_depth!=*id ||
             !depths.contains(*id) || dest==front || !dest ||
             colors.contains(dest) || depth_owners.contains(dest) || graph.color_formats.contains(dest))
            return reject("original depth Resolve needs matching D24S8 source");
          const auto src=graph.extents.at(*id);
          bool conflict=false;
          // The first copy to this destination validates all later VS/PS reads.
          // Subsequent tiles reuse that extent and still check their source and region.
          const auto sampled_extent=graph.HasDepthResolve(dest) ?
              std::nullopt : observed_depth_destination(cmd,conflict);
          if(conflict)return reject("original depth Resolve destination fetch format or extent changed");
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
            const auto raster=native::MapOriginalRasterWindow(*cmd.captured_resolve_raster,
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
        if(final_resolved || !colors.contains(source_color) || !dest ||
           colors.contains(dest) || depth_owners.contains(dest))return reject("Resolve requires initialized color target");
        const auto extent=graph.extents.at(source_color);
        const auto region=xdk::DecodeOriginalColorResolveRegion(cmd,extent.width,extent.height);
        if(!region)return reject("unsupported Resolve flags or region");
        const bool full=region->IsFull(extent.width,extent.height);
        // A single-sample partial copy only consumes its exact source
        // rectangle. The MSAA path resolves the entire image to scratch,
        // so it must still prove full source initialization.
        if(!initialized_color.contains(graph.ColorBacking(source_color)) &&
           (full || graph.sample_counts.at(source_color)>1u ||
            !region_ready(initialized_color,source_color,1u,region->source)))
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
          if(!native::CoversOriginalFullRaster(raster,{extent.width,extent.height}))return {};
          if(dest==front ||
             (graph.extents.contains(dest) && graph.extents.at(dest)!=extent) ||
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
        if(!register_extent(dest,extent) || !register_samples(dest,1u) ||
           !register_color(dest,graph.color_formats.at(source_color)))return {};
        if(dest==front) {
          if(width && (extent.width!=width || extent.height!=height))return {};
          if(terminal_extent && extent!=*terminal_extent)return reject("terminal extent changed");
          graph.final_color=source_color;graph.front_buffer=dest;final_resolved=true;
        } else {
          resolve_destinations.insert(dest);
          graph.color_resolve_sources[dest].insert(source_color);
          if(full || (!completed_resolves.contains(dest) &&
             RecordOriginalResolveCoverage(resolve_coverage[dest],*region,extent.width,extent.height))) {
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
  if(!final_resolved || resolve_destinations.size()>kMaxOriginalResolveTargets)return reject("missing final Resolve or target limit");
  graph.colors.assign(colors.begin(),colors.end());
  graph.depths.assign(depths.begin(),depths.end());
  graph.resolves.assign(resolve_destinations.begin(),resolve_destinations.end());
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
  native::Size ActiveHostExtent() const noexcept;
  uint32_t ActiveOriginalColor() const noexcept;
  uint32_t ActiveOriginalDepth() const noexcept;
  native::Size ActiveSourceExtent(native::Size fallback) const noexcept;
  bool SetOriginalDepthTarget(uint32_t guest);
  bool ResolveOriginalIntermediate(uint32_t guest_destination,
      const std::optional<xdk::OriginalResolveRegion>& source_region=std::nullopt,
      bool reuse_msaa_scratch=false,bool* msaa_scratch_ready=nullptr);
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
  bool BindOriginalAttachments();
  struct State;
  std::unique_ptr<State> state_;
};
} // namespace hulk::eor::gpu
