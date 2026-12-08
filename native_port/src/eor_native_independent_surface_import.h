#pragma once
#include "eor_native_independent_surface_epochs.h"
#include "eor_xdk_draw_capture.h"
#include <algorithm>
#include <set>

namespace hulk::eor::gpu {
// Fast path based solely on logical attachment identities and full writes.
// The normal native graph still independently verifies formats, raster,
// texture ownership, Draws and Resolve rectangles. If this proof fails,
// the transitional original-content handoff importer remains necessary.
namespace detail {
inline bool HasIndependentOriginalSurfaceEpochsImpl(const xdk::Frame& source,
    uint32_t device,uint32_t front,bool open) {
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
  // A temporary masked attachment is still an original image owner.
  // Never reinterpret it as an archive texture or Resolve destination.
  for(const auto& c:source.commands) {
    if(c.kind==xdk::CommandKind::Resolve && front && c.gpr[3]==front)break;
    if(c.kind==xdk::CommandKind::SetRenderTarget && c.gpr[1] && c.gpr[2])
      owners.insert(c.gpr[2]);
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
  for(size_t i=0;i<source.commands.size();++i) {
    const auto& c=source.commands[i];
    if(c.gpr[0]!=device)return false;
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
      const auto control=fixed?fixed->ReadOriginalXenosRegister(0x2200u):std::nullopt;
      const auto color_mask=fixed?fixed->ReadOriginalXenosRegister(0x2104u):std::nullopt;
      const auto& live=*d.observed_vs_matrices;
      const auto& colors=*live.original_color_attachments;
      if(!upper.Draw(color_mask,{extent(colors[1].extent),extent(colors[2].extent),extent(colors[3].extent)}))return false;
      if(control ? !epochs.DrawWithTests(*control) : !epochs.Draw())return false;
      if(!epochs.MatchesClearExtents(extent(live.original_color_extent),
          extent(live.original_depth_extent),epochs.Color()!=0u,
          epochs.Depth()!=0u && (!control || (*control&3u))))return false;
      for(auto id:live.original_texture_guest_objects)if(id && owners.contains(id))return false;
      for(auto id:live.original_vertex_texture_guest_objects)if(id && owners.contains(id))return false;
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
          if(!upper.Resolve(c.gpr[1],c.captured_resolve_color_owner,extent(attachment.extent)))return false;
        } else if(!epochs.Resolve(c.gpr[1]))return false;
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
  return open && !terminal && epochs.ReadyForOpenPrefix() && upper.ReadyForOpenPrefix();
}
} // namespace detail
inline bool HasIndependentOriginalSurfaceEpochs(const xdk::Frame& source) {
  if(source.commands.empty())return false;
  return detail::HasIndependentOriginalSurfaceEpochsImpl(source,
      source.commands.back().gpr[0],source.commands.back().gpr[1],false);
}
// A nonzero front must come from an independent source contract. Zero
// permits independently initialized color/depth surfaces and depth Resolve.
// Color Resolve needs either an actual front owner or a subsequent
// authenticated raster operation which proves that this copy is not final.
// Open proof never grants terminal Resolve/Present authority.
inline bool HasIndependentOriginalOpenSurfaceEpochs(const xdk::Frame& source,
    uint32_t device,uint32_t front) {
  return detail::HasIndependentOriginalSurfaceEpochsImpl(source,device,front,true);
}
} // namespace hulk::eor::gpu
