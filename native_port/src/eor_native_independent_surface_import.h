#pragma once
#include "eor_native_independent_surface_epochs.h"
#include "eor_xdk_draw_capture.h"
#include <algorithm>
#include <cmath>
#include <set>

namespace hulk::eor::gpu {
struct OriginalFullColorOverwrites {
  uint64_t frame=0;
  std::set<uint32_t> ordinals;
  bool operator==(const OriginalFullColorOverwrites&) const=default;
  bool Contains(uint64_t sequence,uint32_t ordinal) const noexcept {
    return frame && frame==sequence && ordinals.contains(ordinal);
  }
};
// The planner supplies its exact existing fixed-state validator. The
// ordinal certificate is generated separately from actual shader/geometry.
using OriginalFullColorOverwriteValidator=bool (*)(const xdk::OriginalVsMatrices&,
    const xdk::OriginalXdkFixedGraphicsState&,bool) noexcept;
// Shared destination-read predicate, derived from the existing final
// planner's validated per-slot blend state. No placement/backing queries.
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
// An enabled stencil test need not reject color fragments. Preserve the
// actual native pipeline's shared reference/mask limitation in two-sided
// mode. Full color coverage never implies initialized depth or stencil.
inline bool OriginalStencilCannotReject(const xdk::OriginalXdkFixedGraphicsState& fixed,
                                        uint32_t control) noexcept {
  if(!(control&1u))return true;
  const auto front=fixed.ReadOriginalXenosRegister(0x210du);
  const auto back=fixed.ReadOriginalXenosRegister(0x210cu);
  if(!front || !back)return false;
  const bool two_sided=(control&0x80u)!=0u;
  if(two_sided && ((*front^*back)&0x00ffffffu))return false;
  const auto read_mask=static_cast<uint8_t>(*front>>8u);
  return NativeStencilComparisonAlwaysPass((control>>8u)&7u,read_mask) &&
      (!two_sided || NativeStencilComparisonAlwaysPass((control>>20u)&7u,read_mask));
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

// Only same-Draw sampler witnesses may narrow the conservative surface
// alias check. The capture path authenticates the physical source SHA,
// and actual AOT admission independently validates source/reflection.
// Missing, stale or unrelated witnesses keep all bound slots live.
inline bool OriginalSamplingWitnessAtDraw(
    const aot::OriginalLiveXdkShaderHeaderWitness& witness,uint32_t object,
    uint64_t frame,uint32_t ordinal) noexcept {
  return object && frame && witness.original_object_to_header_abi_verified &&
      witness.original_xdk_shader_guest_object==object &&
      witness.original_virtual_header_guest_address &&
      !witness.exact_original_guest_virtual_header.empty() &&
      witness.original_frame_sequence==frame && witness.original_call_ordinal==ordinal;
}
inline std::optional<uint32_t> OriginalIndependentPixelReadMask(
    const xdk::RawDraw& draw,uint64_t frame,uint32_t ordinal) noexcept {
  if(!draw.observed_vs_matrices)return {};
  if(xdk::MatchesOriginalVertexOnlyFixedState(draw))return 0u;
  const auto& witness=draw.observed_live_pixel_shader_header;
  if(!witness || !witness->pixel_sampling ||
     witness->pixel_sampling->source==aot::Digest{} ||
     !OriginalSamplingWitnessAtDraw(*witness,draw.observed_vs_matrices->original_ps_guest_object,
        frame,ordinal))return {};
  return witness->pixel_sampling->sampled_slots;
}
inline std::optional<uint32_t> OriginalIndependentVertexReadMask(
    const xdk::RawDraw& draw,uint64_t frame,uint32_t ordinal) noexcept {
  if(!draw.observed_vs_matrices)return {};
  const auto& witness=draw.observed_live_vertex_shader_header;
  if(!witness || !witness->vertex_sampling ||
     witness->vertex_sampling->source==aot::Digest{} ||
     !OriginalSamplingWitnessAtDraw(*witness,draw.observed_vs_matrices->original_vs_guest_object,
        frame,ordinal))return {};
  return witness->vertex_sampling->sampled_slots;
}

// Bound the continuous original raster intersection OUTWARDS. Rounding
// to the original pixel centres could lose a sliver that becomes visible
// at higher physical resolution. Never turn a fractional interval into
// an empty read. No raster proof leaves the original full-content rule.
inline std::optional<OriginalClearCoverage::Rect> OriginalIndependentRasterReadRegion(
    const xdk::OriginalRasterWindow& v,xdk::OriginalSurfaceExtent size) noexcept {
  if(!size.width || !size.height || size.width>8192u || size.height>8192u ||
     !std::isfinite(v.x) || !std::isfinite(v.y) || !std::isfinite(v.width) ||
     !std::isfinite(v.height) || v.width<0.f || v.height<0.f ||
     !(v.min_depth>=0.f && v.min_depth<=1.f && v.max_depth>=0.f && v.max_depth<=1.f))return {};
  double x0=std::clamp(double(v.x),0.0,double(size.width));
  double y0=std::clamp(double(v.y),0.0,double(size.height));
  double x1=std::clamp(double(v.x)+double(v.width),x0,double(size.width));
  double y1=std::clamp(double(v.y)+double(v.height),y0,double(size.height));
  if(v.scissor_enabled) {
    x0=std::clamp(double(v.scissor[0]),x0,x1);y0=std::clamp(double(v.scissor[1]),y0,y1);
    x1=std::clamp(double(v.scissor[2]),x0,x1);y1=std::clamp(double(v.scissor[3]),y0,y1);
  }
  if(x1<=x0 || y1<=y0)return OriginalClearCoverage::Rect{};
  return OriginalClearCoverage::Rect{int32_t(std::floor(x0)),int32_t(std::floor(y0)),
      int32_t(std::ceil(x1)),int32_t(std::ceil(y1))};
}

// Fast path based solely on logical attachment identities and proven writes.
// The normal native graph still independently verifies formats, raster,
// texture ownership, Draws and Resolve rectangles. If this proof fails,
// the transitional original-content handoff importer remains necessary.
namespace detail {
inline bool HasIndependentOriginalSurfaceEpochsImpl(const xdk::Frame& source,
    uint32_t device,uint32_t front,bool open,const OriginalFullColorOverwrites* overwrites,
    OriginalFullColorOverwriteValidator validate_overwrite) {
  if(source.commands.empty())return false;
  if(!device || (!front && !open))return false;
  const bool front_unknown=open && !front;
  // The authenticated closed timeline permits only target selections
  // and Present after its terminal Resolve. Therefore an earlier color
  // Resolve followed by real raster work cannot be terminal. Keep the
  // last ambiguous Resolve buffered until later work or front identity
  // arrives. No previous frame or inferred pointer is consulted.
  size_t last_raster_work=0;
  if(front_unknown)for(size_t i=0;i<source.commands.size();++i) {
    const auto& event=source.commands[i];
    if(event.draw_ordinal!=UINT32_MAX || event.kind==xdk::CommandKind::ClearF ||
       event.kind==xdk::CommandKind::Resolve)last_raster_work=i+1u;
  }
  std::set<uint32_t> owners;
  // Reject direct sampling of any live attachment identity. Only the
  // independently resolved texture may carry content between these passes.
  const auto collect=[&](const xdk::OriginalVsMatrices& live) {
    if(live.original_rt0_guest_object)owners.insert(live.original_rt0_guest_object);
    if(live.original_depth_guest_object)owners.insert(live.original_depth_guest_object);
    if(live.original_color_attachments)
      for(const auto& attachment:*live.original_color_attachments)
        if(attachment.guest_object)owners.insert(attachment.guest_object);
  };
  for(const auto& d:source.calls)if(d.observed_vs_matrices)collect(*d.observed_vs_matrices);
  for(const auto& c:source.commands) {
    if(c.captured_clear_targets)collect(*c.captured_clear_targets);
    if(c.captured_resolve_targets)collect(*c.captured_resolve_targets);
  }
  // A temporary selection is still an original image owner, including
  // RT0 and depth/stencil that are rebound before any captured Draw.
  // Never reinterpret those identities as archive textures or Resolve
  // destinations. Post-terminal selections belong to the next epoch.
  for(const auto& c:source.commands) {
    if(c.kind==xdk::CommandKind::Resolve && front && c.gpr[3]==front)break;
    if(c.kind==xdk::CommandKind::SetRenderTarget && c.gpr[2])
      owners.insert(c.gpr[2]);
    if(c.kind==xdk::CommandKind::SetDepthStencilSurface && c.gpr[1])
      owners.insert(c.gpr[1]);
  }
  if(owners.contains(front))return false;
  NativeIndependentSurfaceEpochs epochs;
  NativeIndependentUpperSelections upper;
  const auto extent=[](const std::optional<xdk::OriginalSurfaceExtent>& size) {
    return size?NativeIndependentSurfaceEpochs::Extent{size->width,size->height}:
        NativeIndependentSurfaceEpochs::Extent{};
  };
  const auto observe=[&](const xdk::OriginalVsMatrices& live) {
    if(live.original_guest_device!=device || !live.original_color_attachments)return false;
    const auto& a=*live.original_color_attachments;
    if(a[0].guest_object!=live.original_rt0_guest_object)return false;
    for(size_t slot=1;slot<a.size();++slot) {
      const auto id=a[slot].guest_object;
      if(!id)continue;
      if(id==live.original_depth_guest_object)return false;
      for(size_t prior=0;prior<slot;++prior)if(id==a[prior].guest_object)return false;
    }
    return upper.Observe({a[1].guest_object,a[2].guest_object,a[3].guest_object}) &&
        epochs.Observe(live.original_rt0_guest_object,live.original_depth_guest_object);
  };
  bool terminal=false;
  // A clear-only prefix can be submitted with undefined texels outside
  // its recorded rectangles. Vulkan owns this storage from the first
  // real Clear; it need not import EDRAM just to finish an earlier fence.
  // Once the prefix contains a read or Draw, keep the existing strict
  // open-epoch admission. The cumulative next prefix and final graph
  // must still prove initialization before any dependent use.
  bool clear_only_prefix=open && source.calls.empty();
  bool observed_clear=false;
  for(size_t i=0;i<source.commands.size();++i) {
    const auto& c=source.commands[i];
    if(c.gpr[0]!=device)return false;
    if(c.kind==xdk::CommandKind::ClearF)observed_clear=true;
    else if(c.kind!=xdk::CommandKind::SetRenderTarget &&
            c.kind!=xdk::CommandKind::SetDepthStencilSurface)clear_only_prefix=false;
    if(terminal) {
      if(xdk::IsOriginalTerminalTargetSelection(c.kind,c.gpr[1]))continue;
      return c.kind==xdk::CommandKind::Present && c.gpr[1]==front &&
          i+1u==source.commands.size();
    }
    if(c.draw_ordinal!=UINT32_MAX) {
      if(c.draw_ordinal>=source.calls.size())return false;
      const auto& d=source.calls[c.draw_ordinal];
      if(!d.observed_vs_matrices || !observe(*d.observed_vs_matrices))return false;
      const auto* fixed=d.observed_shader_constants && d.observed_shader_constants->fixed_graphics_state?
          &*d.observed_shader_constants->fixed_graphics_state:nullptr;
      // A fixed-function shadow from another device cannot authenticate
      // the color mask, a constant comparison, or an overwrite.
      if(fixed && fixed->original_guest_device!=device)return false;
      uint32_t control=0;
      bool has_control=false;
      if(fixed)if(const auto observed=fixed->ReadOriginalXenosRegister(0x2200u)) {
        control=*observed;has_control=true;
      }
      const auto color_mask=fixed?fixed->ReadOriginalXenosRegister(0x2104u):std::nullopt;
      const auto& live=*d.observed_vs_matrices;
      const auto& colors=*live.original_color_attachments;
      uint32_t reads=0xfu; // Missing fixed state never grants independence.
      bool reads_depth=true,reads_stencil=true;
      const bool verified_fixed=fixed && fixed->original_guest_device==device;
      if(verified_fixed) {
        for(uint32_t slot=0;slot<4u;++slot)
          if(!OriginalColorReadsPrior(*fixed,slot))reads&=~(1u<<slot);
        if(has_control) {
          const auto faces=OriginalStencilRasterFaces(d,*fixed);
          const bool stencil_may_pass=OriginalStencilMayPass(*fixed,control,faces);
          if(!stencil_may_pass || !OriginalDepthMayPass(control))reads=0u;
          reads_depth=stencil_may_pass && OriginalDepthReadsPrior(control);
          reads_stencil=OriginalStencilReadsPrior(*fixed,control,faces);
        }
      }
      const std::array<NativeIndependentUpperSelections::Extent,3> upper_extents{
          extent(colors[1].extent),extent(colors[2].extent),extent(colors[3].extent)};
      const bool upper_full=upper.Draw(color_mask,upper_extents,reads&0xeu);
      const bool main_full=verified_fixed && has_control ?
          epochs.DrawWithDependencies(control,(reads&1u)!=0u,reads_depth,reads_stencil) :
          epochs.Draw();
      if(!upper_full || !main_full) {
        // Only the uncommon partial-content case needs raster math. The
        // complete graph independently validates the physical coverage.
        // Open-prefix ReadyForOpenPrefix remains unchanged.
        if(!verified_fixed || !has_control)return false;
        const auto raster_extent=live.original_rt0_guest_object?live.original_color_extent:live.original_depth_extent;
        const auto region=live.raster && raster_extent?
            OriginalIndependentRasterReadRegion(*live.raster,*raster_extent):std::nullopt;
        if(!region)return false;
        // A region from RT0 cannot authorize a read from a differently
        // sized depth or upper attachment.
        const auto same_extent=[&](const std::optional<xdk::OriginalSurfaceExtent>& size) {
          return size && raster_extent && *size==*raster_extent;
        };
        if(!upper_full) {
          for(uint32_t slot=1;slot<4u;++slot)
            if(colors[slot].guest_object && (reads&(1u<<slot)) && !same_extent(colors[slot].extent))
              return false;
          if(!upper.Draw(color_mask,upper_extents,reads&0xeu,region))return false;
        }
        if(!main_full) {
          if((reads_depth || reads_stencil) && (control&3u) &&
             !same_extent(live.original_depth_extent))return false;
          if(!epochs.DrawWithDependencies(control,(reads&1u)!=0u,reads_depth,reads_stencil,
               region,extent(live.original_color_extent),extent(live.original_depth_extent)))return false;
        }
      }
      if(!epochs.MatchesClearExtents(extent(live.original_color_extent),
          extent(live.original_depth_extent),epochs.Color()!=0u,
          epochs.Depth()!=0u && (!has_control || (control&3u))))return false;
      const auto is_attachment=[&](uint32_t id){return owners.contains(id);};
      if(NativeSampledAttachmentAlias(live.original_texture_guest_objects,
            OriginalIndependentPixelReadMask(d,source.sequence,c.draw_ordinal),is_attachment) ||
         NativeSampledAttachmentAlias(live.original_vertex_texture_guest_objects,
            OriginalIndependentVertexReadMask(d,source.sequence,c.draw_ordinal),is_attachment))return false;
      // Credit only the same authenticated full-overwrite ordinal used by
      // the final graph. An ordinary source-only Draw never initializes.
      if(overwrites && overwrites->Contains(source.sequence,c.draw_ordinal)) {
        if(!fixed || !validate_overwrite ||
           !validate_overwrite(live,*fixed,xdk::IsOriginalRuntimeRectDraw(d)) ||
           !epochs.CreditFullColorOverwrite(extent(live.original_color_extent)))return false;
      }
      continue;
    }
    switch(c.kind) {
      case xdk::CommandKind::SetRenderTarget:
        if(!c.gpr[1])epochs.BindColor(c.gpr[2]);
        else if(!upper.Bind(c.gpr[1],c.gpr[2]))return false;
        break;
      case xdk::CommandKind::SetDepthStencilSurface:
        epochs.BindDepth(c.gpr[1]);break;
      case xdk::CommandKind::ClearF: {
        if(!c.captured_clear || !c.captured_clear_targets ||
           !observe(*c.captured_clear_targets))return false;
        const auto& live=*c.captured_clear_targets;
        const auto& original=*c.captured_clear;
        if(!original.flags || (original.flags&~0x3fu))return false;
        if((original.flags&0xeu) && original.flags!=c.gpr[1])return false;
        auto clear=original;
        clear.flags&=0x31u;
        if(clear.flags&1u) {
          if(!live.original_color_extent ||
             !xdk::IsValidOriginalTargetClear(clear,live.original_color_extent->width,
                                                 live.original_color_extent->height))return false;
        }
        if(clear.flags&0x30u) {
          if(!live.original_depth_extent ||
             !xdk::IsValidOriginalTargetClear(clear,live.original_depth_extent->width,
                                                 live.original_depth_extent->height))return false;
        }
        // The same exact logical texel union used by the target graph
        // can prove independent initialization across adjacent ClearF
        // operations. Never infer coverage of a different binding/aspect.
        const auto region=clear.has_rect?
            std::optional<NativeIndependentSurfaceEpochs::Rect>(clear.rect):std::nullopt;
        if(clear.flags && !epochs.ClearRegion(clear.flags,region,extent(live.original_color_extent),
            extent(live.original_depth_extent)))return false;
        for(uint32_t slot=1;slot<=3;++slot)if(original.flags&(1u<<slot)) {
          const auto& attachment=(*live.original_color_attachments)[slot];
          if(!attachment.guest_object || (attachment.guest_object&3u) || !attachment.extent ||
             !live.original_color_extent || attachment.extent!=live.original_color_extent)return false;
          auto single=original;single.flags=1u;
          if(!xdk::IsValidOriginalTargetClear(single,attachment.extent->width,attachment.extent->height) ||
             !upper.Clear(slot,region,extent(attachment.extent)))return false;
        }
        break;
      }
      case xdk::CommandKind::Resolve:
        // A later actual Draw/Clear/Resolve disproves terminal status.
        // Target selections alone never suffice, and the eventual front
        // must remain disjoint from these intermediate image identities.
        if((front_unknown && c.gpr[1]!=4u && i+1u>=last_raster_work) ||
           !c.captured_resolve_targets || !observe(*c.captured_resolve_targets) ||
           !c.gpr[3] || owners.contains(c.gpr[3]))return false;
        if(c.gpr[1]>=1u && c.gpr[1]<=3u) {
          const auto& attachment=(*c.captured_resolve_targets->original_color_attachments)[c.gpr[1]];
          const auto size=extent(attachment.extent);
          if(!upper.Resolve(c.gpr[1],c.captured_resolve_color_owner,size)) {
            auto destination=size;
            if(c.captured_resolve_destination) {
              const auto& live=*c.captured_resolve_destination;
              if(live.object!=c.gpr[3] || !live.width || !live.height ||
                 live.width>8192u || live.height>8192u)return false;
              destination={live.width,live.height};
            }
            const auto region=xdk::DecodeOriginalColorResolveRegion(c,size[0],size[1],
                destination[0],destination[1]);
            if(!region || !upper.ResolveRegion(c.gpr[1],c.captured_resolve_color_owner,size,region->source))
              return false;
          }
        } else if(!epochs.Resolve(c.gpr[1])) {
          const auto size=extent(c.gpr[1]==4u?c.captured_resolve_targets->original_depth_extent:
                                             c.captured_resolve_targets->original_color_extent);
          // The USA depth Resolve captures the destination texture's
          // own fetch extent at issue time. A source-sized destination
          // assumption rejects a valid offset copy into a larger atlas.
          // Keep the source coverage proof independent of destination
          // placement; the final graph still checks format and all reads.
          auto destination=size;
          if(c.captured_resolve_destination) {
            const auto& live=*c.captured_resolve_destination;
            if(live.object!=c.gpr[3] ||
               (c.gpr[1]==4u && live.format!=22u && live.format!=23u) ||
               !live.width || !live.height || live.width>8192u || live.height>8192u)return false;
            destination={live.width,live.height};
          }
          const auto region=c.gpr[1]==4u?
              xdk::DecodeOriginalDepthResolveRegion(c,size[0],size[1],destination[0],destination[1]):
              xdk::DecodeOriginalColorResolveRegion(c,size[0],size[1],destination[0],destination[1]);
          if(!region || !epochs.ResolveRegion(c.gpr[1],size,region->source))return false;
        }
        if(c.gpr[1]==0u && c.captured_resolve_color_owner!=epochs.Color())return false;
        if(!epochs.MatchesClearExtents(extent(c.captured_resolve_targets->original_color_extent),
            extent(c.captured_resolve_targets->original_depth_extent),
            c.gpr[1]==0u,c.gpr[1]==4u))return false;
        if(c.gpr[3]==front) {
          if(open || c.gpr[1]!=0u)return false;
          terminal=true;
        }
        break;
      default:return false; // tiled and unobserved operations need the importer
    }
  }
  return open && !terminal &&
      ((epochs.ReadyForOpenPrefix() && upper.ReadyForOpenPrefix()) ||
       (clear_only_prefix && observed_clear));
}
} // namespace detail
inline bool HasIndependentOriginalSurfaceEpochs(const xdk::Frame& source,
    const OriginalFullColorOverwrites* overwrites=nullptr,
    OriginalFullColorOverwriteValidator validate_overwrite=nullptr) {
  if(source.commands.empty())return false;
  return detail::HasIndependentOriginalSurfaceEpochsImpl(source,
      source.commands.back().gpr[0],source.commands.back().gpr[1],false,overwrites,validate_overwrite);
}
// A nonzero front must come from an independent source contract. Zero
// permits independently initialized color/depth surfaces and depth Resolve.
// Color Resolve needs either an actual front owner or a subsequent
// authenticated raster operation which proves that this copy is not final.
// Open proof never grants terminal Resolve/Present authority.
inline bool HasIndependentOriginalOpenSurfaceEpochs(const xdk::Frame& source,
    uint32_t device,uint32_t front,const OriginalFullColorOverwrites* overwrites=nullptr,
    OriginalFullColorOverwriteValidator validate_overwrite=nullptr) {
  return detail::HasIndependentOriginalSurfaceEpochsImpl(source,device,front,true,overwrites,validate_overwrite);
}
} // namespace hulk::eor::gpu
