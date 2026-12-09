#pragma once
// A retail surface wrapper is not an immutable native image. The USA
// renderer reconfigures its depth wrapper from 1024x1024 to 1280x720
// and its color wrapper from 1280x720 to 320x180 and back. Assign a
// separate replay-local image identity at an observed explicit rebind.
// Original PPC arguments, shader/mesh/texture identities and immutable
// captured source frame remain untouched. No synthetic identity is
// passed back to guest memory or used to authorize an uninitialized image.
#include "eor_xdk_draw_capture.h"
#include "eor_native_independent_surface_import.h"
#include <array>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <vector>
#include <algorithm>
#include <utility>

namespace hulk::eor::xdk {
namespace target_epochs {
struct Shape {
  OriginalSurfaceExtent extent{};
  uint32_t samples=0,pitch=0,base_tile=0,format=0;
  bool depth=false;
  bool operator==(const Shape&) const=default;
};
struct Binding {
  uint32_t raw=0,native_id=0;
  std::optional<Shape> shape;
};
struct Observation {
  const OriginalVsMatrices* targets=nullptr;
  const OriginalXdkFixedGraphicsState* fixed=nullptr;
  bool depth_consumed=false;
};
inline Observation Observe(const Frame& source,const RawCommand& command) {
  if(command.draw_ordinal!=UINT32_MAX && command.draw_ordinal<source.calls.size()) {
    const auto& draw=source.calls[command.draw_ordinal];
    const auto* fixed=draw.observed_shader_constants && draw.observed_shader_constants->fixed_graphics_state?
        &*draw.observed_shader_constants->fixed_graphics_state:nullptr;
    const auto control=fixed?fixed->ReadOriginalXenosRegister(0x2200u):std::nullopt;
    return {draw.observed_vs_matrices?&*draw.observed_vs_matrices:nullptr,fixed,
            control && (*control&3u)!=0u};
  }
  if(command.kind==CommandKind::ClearF && command.captured_clear)
    return {command.captured_clear_targets.get(),command.captured_clear_fixed.get(),
            (command.captured_clear->flags&0x30u)!=0u};
  if(command.kind==CommandKind::Resolve)
    return {command.captured_resolve_targets.get(),command.captured_resolve_fixed.get(),
            command.gpr[1]==4u};
  return {};
}
// Resolve observes the selected source only. Retained attachments still
// participate in binding chronology, but RB_SURFACE_INFO belongs to the
// selected Resolve source and cannot establish their physical layout.
inline bool ObservesColorLayout(const RawCommand& command,size_t slot) noexcept {
  return command.kind!=CommandKind::Resolve || command.gpr[1]==slot;
}
inline std::optional<Shape> ReadShape(const Observation& observed,
    uint32_t owner,const std::optional<OriginalSurfaceExtent>& extent,size_t slot,
    bool independent,bool& invalid_shape) {
  if(slot>=5u)return {};
  constexpr std::array<uint32_t,5> registers{0x2001u,0x2003u,0x2004u,0x2005u,0x2002u};
  const auto surface=observed.fixed?observed.fixed->ReadOriginalXenosRegister(0x2000u):std::nullopt;
  const auto info=observed.fixed?observed.fixed->ReadOriginalXenosRegister(registers[slot]):std::nullopt;
  const bool depth=slot==4u;
  if(independent && observed.targets) {
    const auto& live=*observed.targets;
    const std::optional<OriginalSurfaceObject>* description=nullptr;
    if(depth)description=&live.original_depth_description;
    else if(live.original_color_attachments)
      description=&(*live.original_color_attachments)[slot].description;
    if(description && *description) {
      // The original surface object owns the independent image identity.
      // An absent shadow is not an EDRAM dependency; a contradictory
      // shadow is rejected rather than silently using a different layout.
      const auto logical=extent?ReadIndependentLogicalSurfaceShape(**description,owner,
          *extent,depth,surface,info):std::nullopt;
      if(!logical){invalid_shape=true;return {};}
      return Shape{logical->extent,logical->samples,0,0,logical->encoding,depth};
    }
  }
  if(!extent || !extent->width || !extent->height || !surface || !info ||
     ((*surface>>16u)&3u)>2u)return {};
  // The wrapper address plus dimensions and sample count are insufficient:
  // a rebind may change the source pitch, base tile or encoding at the
  // same size. Record just physical layout fields, not blend/HiZ state.
  // A fully cleared independent logical lifetime has no inherited
  // contents. Pitch and base placement cannot define its native identity.
  return Shape{*extent,1u<<((*surface>>16u)&3u),independent?0u:(*surface&0x3fffu),
      independent?0u:(*info&0x7ffu),(*info>>16u)&(depth?1u:15u),depth};
}
inline void Reserve(const OriginalVsMatrices& live,std::set<uint32_t>& used) {
  used.insert(live.original_rt0_guest_object);
  used.insert(live.original_depth_guest_object);
  if(live.original_color_attachments)
    for(const auto& a:*live.original_color_attachments)used.insert(a.guest_object);
  used.insert(live.original_texture_guest_objects.begin(),live.original_texture_guest_objects.end());
  used.insert(live.original_vertex_texture_guest_objects.begin(),live.original_vertex_texture_guest_objects.end());
}
} // namespace target_epochs

inline std::shared_ptr<const Frame> NormalizeOriginalSurfaceEpochs(
    std::shared_ptr<const Frame> source,
    const gpu::OriginalFullColorOverwrites* overwrites=nullptr,
    gpu::OriginalFullColorOverwriteValidator validate=nullptr) {
  using namespace target_epochs;
  if(!source)return {};
  const bool independent=gpu::HasIndependentOriginalSurfaceEpochs(*source,overwrites,validate);
  // Ordinary single-layout frames stay on the original zero-copy path.
  std::map<uint32_t,Shape> initial;
  bool changed=false,invalid_shape=false;
  for(const auto& command:source->commands) {
    const auto o=Observe(*source,command);
    if(!o.targets)continue;
    const auto& live=*o.targets;
    const auto check=[&](size_t slot,uint32_t raw,const std::optional<OriginalSurfaceExtent>& extent) {
      if(!raw || (slot<4u && !ObservesColorLayout(command,slot)))return;
      if(const auto shape=ReadShape(o,raw,extent,slot,independent,invalid_shape)) {
        const auto [it,inserted]=initial.emplace(raw,*shape);
        if(!inserted && it->second!=*shape)changed=true;
      }
    };
    check(0u,live.original_rt0_guest_object,live.original_color_extent);
    if(live.original_color_attachments)
      for(size_t slot=1;slot<4u;++slot) {
        const auto& a=(*live.original_color_attachments)[slot];
        check(slot,a.guest_object,a.extent);
      }
    if(o.depth_consumed)check(4u,live.original_depth_guest_object,live.original_depth_extent);
  }
  if(invalid_shape)return {};
  if(!changed)return source;
  if(!ValidateOriginalCommandTimeline(*source))return {};

  // Slots 0..3 are color, slot 4 is depth. A segment begins at a real
  // SetRenderTarget/SetDepthStencilSurface (or an inherited live binding).
  // An extent change without a recorded rebind is never normalized.
  constexpr size_t none=SIZE_MAX;
  using Slots=std::array<size_t,5>;
  Slots active{};active.fill(none);
  std::vector<Binding> bindings;
  std::vector<Slots> at(source->commands.size());
  std::vector<size_t> selected(source->commands.size(),none);
  std::set<uint32_t> used;
  const auto select=[&](size_t slot,uint32_t raw) {
    active[slot]=bindings.size();
    bindings.push_back({raw,raw,{}});
    return active[slot];
  };
  for(size_t i=0;i<source->commands.size();++i) {
    const auto& command=source->commands[i];
    used.insert(command.gpr.begin(),command.gpr.end());
    if(command.kind==CommandKind::SetRenderTarget) {
      if(command.gpr[1]>=4u)return {};
      selected[i]=select(command.gpr[1],command.gpr[2]);
    } else if(command.kind==CommandKind::SetDepthStencilSurface) {
      selected[i]=select(4u,command.gpr[1]);
    }
    const auto o=Observe(*source,command);
    if(o.targets) {
      const auto& live=*o.targets;
      Reserve(live,used);
      const auto observe=[&](size_t slot,uint32_t raw,
          const std::optional<OriginalSurfaceExtent>& extent,bool consume) {
        if(active[slot]==none)select(slot,raw);
        auto& b=bindings[active[slot]];
        if(b.raw!=raw)return false;
        if(raw && consume) {
          if(const auto shape=ReadShape(o,raw,extent,slot,independent,invalid_shape)) {
            if(b.shape && *b.shape!=*shape)return false;
            b.shape=shape;
          }
          if(invalid_shape)return false;
        }
        return true;
      };
      if(!observe(0,live.original_rt0_guest_object,live.original_color_extent,
                  ObservesColorLayout(command,0u)))return {};
      if(live.original_color_attachments)
        for(size_t slot=1;slot<4;++slot) {
          const auto& a=(*live.original_color_attachments)[slot];
          if(!observe(slot,a.guest_object,a.extent,ObservesColorLayout(command,slot)))return {};
        }
      // A color-only Resolve may have an irrelevant retained depth.
      // Preserve the actual snapshot; do not let it establish a layout.
      if(!observe(4,live.original_depth_guest_object,live.original_depth_extent,o.depth_consumed))return {};
    }
    at[i]=active;
  }

  // Preserve the real numeric owner for its first layout. Allocate a
  // collision-free replay-local key on each subsequent layout change,
  // including A -> B -> A. Returning to the same extent does not revive
  // the old contents. The existing graph initialization gates still run.
  std::map<uint32_t,std::pair<Shape,uint32_t>> latest;
  uint32_t next=0xfffffffcu;
  for(auto& b:bindings) {
    if(!b.raw)continue;
    auto found=latest.find(b.raw);
    if(!b.shape) {
      if(found!=latest.end())b.native_id=found->second.second;
      continue;
    }
    if(found==latest.end()) {
      latest.emplace(b.raw,std::pair{*b.shape,b.raw});
    } else if(found->second.first==*b.shape) {
      b.native_id=found->second.second;
    } else {
      while(next && used.contains(next))next-=4u;
      if(!next)return {};
      b.native_id=next;used.insert(next);next-=4u;
      found->second={*b.shape,b.native_id};
    }
  }

  auto result=std::make_shared<Frame>(*source);
  for(size_t i=0;i<result->commands.size();++i) {
    auto& command=result->commands[i];
    if(selected[i]!=none) {
      const auto id=bindings[selected[i]].native_id;
      if(command.kind==CommandKind::SetRenderTarget)command.gpr[2]=id;
      else command.gpr[1]=id;
    }
    const auto remap=[&](OriginalVsMatrices& live) {
      const auto translate=[&](size_t slot,uint32_t raw) {
        return at[i][slot]!=none && bindings[at[i][slot]].raw==raw?
            bindings[at[i][slot]].native_id:raw;
      };
      // Object-level logical descriptions arrived after the epoch adapter
      // was introduced. Keep their owner synchronized with the replay-local
      // key, without changing the immutable source snapshot or accepting
      // a description that was captured for an unrelated source object.
      const auto remap_description=[&](std::optional<OriginalSurfaceObject>& desc,
                                      size_t slot,uint32_t raw) {
        return RemapLogicalSurfaceOwner(desc,raw,translate(slot,raw));
      };
      if(!remap_description(live.original_depth_description,4,
                            live.original_depth_guest_object))return false;
      live.original_rt0_guest_object=translate(0,live.original_rt0_guest_object);
      live.original_depth_guest_object=translate(4,live.original_depth_guest_object);
      if(live.original_color_attachments)
        for(size_t slot=0;slot<4;++slot) {
          auto& a=(*live.original_color_attachments)[slot];
          if(!remap_description(a.description,slot,a.guest_object))return false;
          a.guest_object=translate(slot,a.guest_object);
        }
      return true;
    };
    if(command.draw_ordinal!=UINT32_MAX) {
      auto& draw=result->calls[command.draw_ordinal];
      if(draw.observed_vs_matrices && !remap(*draw.observed_vs_matrices))return {};
    }
    if(command.captured_clear_targets) {
      auto copy=std::make_shared<OriginalVsMatrices>(*command.captured_clear_targets);
      if(!remap(*copy))return {};
      command.captured_clear_targets=std::move(copy);
    }
    if(command.captured_resolve_targets) {
      auto copy=std::make_shared<OriginalVsMatrices>(*command.captured_resolve_targets);
      if(!remap(*copy))return {};
      command.captured_resolve_targets=std::move(copy);
    }
    if(command.kind==CommandKind::Resolve && command.gpr[1]<4u &&
       command.captured_resolve_color_owner && at[i][command.gpr[1]]!=none) {
      const auto& b=bindings[at[i][command.gpr[1]]];
      if(b.raw!=command.captured_resolve_color_owner)return {};
      command.captured_resolve_color_owner=b.native_id;
    }
  }
  return ValidateOriginalCommandTimeline(*result)?result:nullptr;
}

// Avoid expensive shader/geometry analysis on ordinary unchanged frames.
// If legacy placement would split or reject a source frame, the exact
// same authenticated overwrite evidence used by the graph may establish
// independent lifetimes before assigning replay-local image identities.
template<class Prove>
inline std::shared_ptr<const Frame> NormalizeOriginalSurfaceEpochsWithProof(
    std::shared_ptr<const Frame> source,Prove&& prove,
    gpu::OriginalFullColorOverwriteValidator validate) {
  auto baseline=NormalizeOriginalSurfaceEpochs(source);
  if(!source || baseline==source || !validate || !ValidateOriginalCommandTimeline(*source))
    return baseline;
  const auto proof=prove(*source);
  if(proof.frame!=source->sequence || proof.ordinals.empty() ||
     !gpu::HasIndependentOriginalSurfaceEpochs(*source,&proof,validate))return baseline;
  // Contradictory logical descriptions must still fail. Do not rescue
  // a rejected independent normalization with an obsolete backing path.
  return NormalizeOriginalSurfaceEpochs(std::move(source),&proof,validate);
}
} // namespace hulk::eor::xdk
