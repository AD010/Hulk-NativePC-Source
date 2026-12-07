#pragma once
#include "eor_original_surface_backing.h"
#include "eor_xdk_draw_capture.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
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
} // namespace hulk::eor::gpu
