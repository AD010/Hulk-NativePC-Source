#pragma once
#include <cstdint>

namespace hulk::eor::gpu {
// Retained uploads from already composited source epochs do not own the
// rotating guest front-buffer identifier. Unsubmitted epochs still block
// metadata changes, and GPU retirement remains exclusively fence-driven.
template<class UploadMap>
inline bool OnlyCompositedOriginalUploads(const UploadMap& uploads,
    uint64_t last_composited_frame) noexcept {
  return uploads.empty() || (last_composited_frame &&
      uploads.rbegin()->first.first<=last_composited_frame);
}
// Compare source-owned offscreen allocations independently of the rotating
// Present destination and logical depth selections that never use storage.
// The front buffer is NOT allocated by SceneTargets.
template<class Graph>
bool SameOriginalTargetStorage(const Graph& a,const Graph& b) noexcept {
  if(!a.active() || !b.active())return a==b;
  const auto valid=[](const Graph& g) {
    const auto id=g.front_buffer;
    if(!id || g.HasColor(id) || g.HasUnusedColor(id) || g.HasDepth(id) || g.HasResolve(id) ||
       (!g.HasColor(g.first_color) && !g.HasUnusedColor(g.first_color)) || !g.HasDepth(g.first_depth) ||
       !g.HasColor(g.final_color) || !g.extents.contains(id) ||
       !g.color_formats.contains(id) || !g.sample_counts.contains(id) ||
       g.sample_counts.at(id)!=1u ||
       !g.extents.contains(g.final_color) ||
       !g.color_formats.contains(g.final_color) ||
       !g.sample_counts.contains(g.final_color) ||
       g.extents.at(id)!=g.extents.at(g.final_color) ||
       g.color_formats.at(id)!=g.color_formats.at(g.final_color))return false;
    for(const auto depth:g.unused_depth_bindings)
      if(!depth || g.HasColor(depth) || g.HasDepthImage(depth) ||
         g.HasResolve(depth) || g.sample_counts.contains(depth) ||
         g.color_formats.contains(depth))return false;
    for(const auto color:g.unused_color_bindings)
      if(!color || g.HasColor(color) || g.HasDepth(color) ||
         g.HasResolve(color) || g.extents.contains(color) ||
         g.sample_counts.contains(color) || g.color_formats.contains(color))return false;
    return true;
  };
  if(!valid(a) || !valid(b))return false;
  if(a.colors!=b.colors || a.depths!=b.depths || a.resolves!=b.resolves ||
     a.partial_msaa_sources!=b.partial_msaa_sources || a.depth_resolves!=b.depth_resolves ||
     a.color_resolve_sources!=b.color_resolve_sources ||
     a.float24_depth_owners!=b.float24_depth_owners ||
     // A new atlas source needs the allocation path's physical-format
     // compatibility validation before it is admitted to cached storage.
     a.additional_depth_resolve_sources!=b.additional_depth_resolve_sources ||
     a.identical_color_backing!=b.identical_color_backing ||
     a.native_sample_grid_owners!=b.native_sample_grid_owners ||
     a.color_sample_relayouts!=b.color_sample_relayouts ||
     a.depth_sample_relayouts!=b.depth_sample_relayouts)return false;
  // Keep physical image ownership independent of which compatible image
  // the guest selects for final presentation (surface-store principle).
  // Prepare explicitly rebinds resolved for single-sample rotation;
  // MSAA uses a distinct full-size destination overwritten on ResolveScene.
  // Equal samples, extent and format are mandatory. Distinct logical RTs
  // remain distinct native allocations, never alias based on dimensions.
  if(a.extents.at(a.final_color)!=b.extents.at(b.final_color) ||
     a.color_formats.at(a.final_color)!=b.color_formats.at(b.final_color) ||
     a.sample_counts.at(a.final_color)!=b.sample_counts.at(b.final_color))return false;
  // Initial bindings and unused depth IDs have no physical allocation.
  // Prepare adopts the new complete graph before replay.
  const auto same=[&](const auto& x,const auto& y,bool ignore_unused) {
    if(x.at(a.front_buffer)!=y.at(b.front_buffer))return false;
    const auto matches=[&](const auto& from,const auto& to,
                          const Graph& source,const Graph& dest) {
      for(const auto& [id,value]:from) {
        if(id==source.front_buffer ||
           (ignore_unused && source.unused_depth_bindings.contains(id)))continue;
        if(id==dest.front_buffer ||
           (ignore_unused && dest.unused_depth_bindings.contains(id)))return false;
        const auto it=to.find(id);
        if(it==to.end() || it->second!=value)return false;
      }
      return true;
    };
    return matches(x,y,a,b) && matches(y,x,b,a);
  };
  return same(a.extents,b.extents,true) &&
         same(a.color_formats,b.color_formats,false) &&
         same(a.sample_counts,b.sample_counts,false);
}
} // namespace hulk::eor::gpu
