#pragma once
#include "eor_original_surface_backing.h"
#include "eor_original_color_clear_handoff.h"
#include "eor_xdk_draw_capture.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <map>
#include <set>
#include <vector>
#include <utility>

namespace hulk::eor::gpu {
// Import-only: emits logical owner relationships, never an allocation
// address. Native storage consumes the resulting owner pair.
// Terminal retail wrappers may identify the last screen color with a
// different XDK object. Prove this handoff chronologically, independently
// of earlier shadow and quarter-resolution passes. Original register
// layout is a source witness only; host storage is one ordinary texture.
inline std::optional<std::pair<uint32_t,uint32_t>> OriginalTerminalColorHandoff(
    const xdk::Frame& source) {
  if(source.commands.empty() || !xdk::ValidateOriginalCommandTimeline(source))return {};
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
  uint32_t writer=0,intermediate_read_owner=0;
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
      // #410 frames 317/337: original 8263BC84 performs a full RT0
      // copy before the depth-only clear and final 8263B344 Resolve.
      // Admit only that source-authenticated read, not a clear, a
      // partial transfer, another attachment, or an inferred writer.
      if(!terminal_bind || terminal->function!=0x828897F8u ||
         terminal->lr!=0x8263B344u || terminal->gpr[2] || terminal->gpr[4] ||
         terminal->gpr[5] || terminal->gpr[6] || terminal->gpr[7] ||
         cmd.function!=0x828897F8u || cmd.lr!=0x8263BC84u ||
         cmd.gpr[0]!=live.original_guest_device ||
         cmd.gpr[1] || cmd.gpr[2] || !cmd.gpr[3] || cmd.gpr[3]==front ||
         cmd.gpr[3]==dest || cmd.gpr[4] || cmd.gpr[5] || cmd.gpr[6] || cmd.gpr[7] ||
         !cmd.captured_resolve_targets || !cmd.captured_resolve_fixed)return {};
      const auto& read_state=*cmd.captured_resolve_targets;
      const auto read_owner=read_state.original_rt0_guest_object;
      if(!read_owner || read_owner==dest || read_owner==cmd.gpr[3] ||
         read_owner!=cmd.captured_resolve_color_owner ||
         read_state.original_guest_device!=live.original_guest_device ||
         read_state.original_depth_guest_object ||
         layout(read_state,*cmd.captured_resolve_fixed)!=expected ||
         (intermediate_read_owner && intermediate_read_owner!=read_owner))return {};
      intermediate_read_owner=read_owner;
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
      if(intermediate_read_owner && writer!=intermediate_read_owner)return {};
      // Earlier passes are checked only for reuse of the terminal ID.
      // They may include shadow storage and other attachment extents.
      for(size_t j=0;j<i;++j) {
        const auto& earlier=source.commands[j];
        if(earlier.kind==xdk::CommandKind::SetRenderTarget && earlier.gpr[2]==dest)return {};
        if(earlier.kind==xdk::CommandKind::Resolve &&
           (earlier.captured_resolve_color_owner==dest || earlier.gpr[3]==dest))return {};
        const xdk::OriginalVsMatrices* e=nullptr;
        if(earlier.draw_ordinal!=UINT32_MAX) {
          if(earlier.draw_ordinal>=source.calls.size())return {};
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

// Legacy source-content evidence. All tile-dependent information is
// private to this import object. Its output is a logical ownership map;
// Vulkan allocation never receives a physical console address.
class OriginalSharedColorEvidence {
 public:
  void Invalidate() noexcept {backing_complete=false;}
  void MarkResolve() noexcept {resolve_backing_observed=true;}
  void Observe(const xdk::OriginalVsMatrices& state,
      const xdk::OriginalXdkFixedGraphicsState& fixed,uint32_t samples,
      bool rgba8,bool depth_consumed,uint32_t clear_flags) {
    // A failed witness cannot recover later in this source frame.
    if(!backing_complete)return;
    if(!state.original_color_extent) {Invalidate();return;}
    const auto extent=*state.original_color_extent;
    const auto surface=fixed.ReadOriginalXenosRegister(0x2000u);
    if(!surface) {Invalidate();return;}
    const auto color_info=fixed.ReadOriginalXenosRegister(0x2001u);
    const auto pitch=*surface&0x3fffu;
    const auto color_range=color_info?
        Original32BitSampleRange(pitch,extent.height,1u,*color_info&0x7ffu):std::nullopt;
    if(samples!=1u || !rgba8 || !color_range ||
       !state.original_color_attachments || (clear_flags&0xeu)) {Invalidate();return;}
    const auto& attachments=*state.original_color_attachments;
    if(attachments[0].guest_object!=state.original_rt0_guest_object ||
       attachments[0].extent!=state.original_color_extent) {Invalidate();return;}
    for(uint32_t slot=1;slot<4u;++slot)
      if(attachments[slot].guest_object) {Invalidate();return;}
    const std::array<uint32_t,4> layout{*surface,*color_info,extent.width,extent.height};
    // SharedOwners requires EVERY observed layout to match. Detect a
    // contradiction now, not after retaining per-Draw ranges for the frame.
    if(common_layout && *common_layout!=layout) {Invalidate();return;}
    if(depth_consumed) {
      const auto depth_info=fixed.ReadOriginalXenosRegister(0x2002u);
      const auto depth_range=depth_info?
          Original32BitSampleRange(pitch,extent.height,1u,*depth_info&0x7ffu):std::nullopt;
      if(!depth_range || !state.original_depth_extent || *state.original_depth_extent!=extent ||
         !depth_range->Disjoint(*color_range)) {Invalidate();return;}
    }
    common_layout=layout;
    backing_owners.insert(state.original_rt0_guest_object);
  }
  std::map<uint32_t,uint32_t> SharedOwners(const std::set<uint32_t>& colors) const {
    std::map<uint32_t,uint32_t> result;
    if(resolve_backing_observed && backing_complete && colors.size()>1u &&
       backing_owners==colors) {
      for(const auto id:colors)
        if(id!=*colors.begin())result.emplace(id,*colors.begin());
    }
    return result;
  }
 private:
  std::optional<std::array<uint32_t,4>> common_layout;
  std::set<uint32_t> backing_owners;
  bool backing_complete=true,resolve_backing_observed=false;
};
  // #312: the source switches both single RT0 and DSV together, with
  // explicit detach/bind pairs and no intermediate consuming command.
  // Authorize native sample relayout ONLY for a never-before-bound owner,
  // an exact source layout and two disjoint complete 32-bit sample ranges.
  // The chronology below still proves the prior contents are initialized.
struct OriginalSampleHandoffs {
  std::map<uint32_t,uint32_t> color,depth;
  std::map<uint32_t,NativeUniformClearColor> uniform_color;
};
template<class IsRgba8>
OriginalSampleHandoffs ImportOriginalSampleHandoffs(const xdk::Frame& source,
    uint32_t device,const std::set<uint32_t>& colors,const std::set<uint32_t>& depths,
    IsRgba8&& rgba8) {
  OriginalSampleHandoffs result;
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
           event.gpr[0]==device && cb.gpr[0]==device && du.gpr[0]==device && db.gpr[0]==device &&
           !seen_color.contains(cb.gpr[2]) && !seen_depth.contains(db.gpr[1])) {
          const auto [old_v,old_f]=capture(source.commands[i-1u]);
          const auto [new_v,new_f]=capture(source.commands[i+4u]);
          const auto a=layouts(old_v,old_f),b=layouts(new_v,new_f);
          if(a && b && old_v->original_guest_device==device &&
             new_v->original_guest_device==device &&
             new_v->original_rt0_guest_object==cb.gpr[2] &&
             new_v->original_depth_guest_object==db.gpr[1] &&
             old_v->original_rt0_guest_object!=cb.gpr[2] && old_v->original_depth_guest_object!=db.gpr[1] &&
             colors.contains(old_v->original_rt0_guest_object) && colors.contains(cb.gpr[2]) &&
             depths.contains(old_v->original_depth_guest_object) && depths.contains(db.gpr[1]) &&
             rgba8(old_v->original_rt0_guest_object) &&
             rgba8(cb.gpr[2]) &&
             old_f->ReadOriginalXenosRegister(0x2001u)==new_f->ReadOriginalXenosRegister(0x2001u) &&
             old_f->ReadOriginalXenosRegister(0x2002u)==new_f->ReadOriginalXenosRegister(0x2002u) &&
             SameOriginalFourSampleRectangle(a->first,b->first) &&
             SameOriginalFourSampleRectangle(a->second,b->second)) {
            result.color.emplace(cb.gpr[2],old_v->original_rt0_guest_object);
            result.depth.emplace(db.gpr[1],old_v->original_depth_guest_object);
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
  // Earlier full clears can establish color contents independently of
  // the paired depth layout. Keep every existing paired handoff intact.
  ImportOriginalClearColorHandoffs(source,device,colors,rgba8,result.color,&result.uniform_color);
  return result;
}
} // namespace hulk::eor::gpu
