#pragma once
#include "eor_original_surface_backing.h"
#include "eor_xdk_draw_capture.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <map>
#include <optional>
#include <set>

namespace hulk::eor::gpu {
// A full RGBA8 uniform initialization can be reproduced directly on a
// new native image. Restrict this optimization to finite normalized
// colors; the existing sampled transfer remains valid for other values.
using NativeUniformClearColor=std::array<float,4>;
inline bool IsNativeUniformClearColor(const NativeUniformClearColor& rgba) noexcept {
  return std::all_of(rgba.begin(),rgba.end(),[](float value) {
    return std::isfinite(value) && value>=0.f && value<=1.f;
  });
}
// Source import only. An authenticated full RGBA8 Clear may precede a
// different wrapper of the same complete 1x/4x sample rectangle. Keep
// its proof across disjoint depth-only work, not across an overlapping
// or unknown write. The output is a logical native owner transfer.
// No console surface memory is allocated or read by this importer.
template<class IsRgba8>
void ImportOriginalClearColorHandoffs(const xdk::Frame& source,uint32_t device,
    const std::set<uint32_t>& colors,IsRgba8&& rgba8,
    std::map<uint32_t,uint32_t>& transfers,
    std::map<uint32_t,NativeUniformClearColor>* uniform_colors=nullptr) {
  if(!device || source.commands.empty())return;
  using Live=xdk::OriginalVsMatrices;
  using Fixed=xdk::OriginalXdkFixedGraphicsState;
  using Kind=xdk::CommandKind;
  struct Cleared {
    OriginalSampleLayout layout;uint32_t info;size_t command;
    NativeUniformClearColor color;
    // After a Draw modifies the equivalent destination, this Clear is
    // evidence only of the initial contents at that exact destination bind.
    uint32_t retained_for=0;
  };
  std::map<uint32_t,Cleared> cleared;
  std::set<uint32_t> seen;
  // The old wrapper must be retired within this frame. Otherwise a later
  // rebind could change overlapping original contents after the transfer.
  std::map<uint32_t,size_t> last_use;
  // The final authenticated color Resolve ends this frame's raster work.
  // Explicit target selections after it belong to the next frame, as in
  // PlanCapturedOriginalNativeTargets. Do not count them as a reuse of
  // the old wrapper. A malformed suffix or open prefix grants no waiver.
  size_t raster_end=source.commands.size();
  const auto& present=source.commands.back();
  if(present.kind==Kind::Present && present.gpr[0]==device && present.gpr[1]) {
    size_t i=source.commands.size()-1u;
    while(i && source.commands[i-1u].gpr[0]==device &&
          xdk::IsOriginalTerminalTargetSelection(source.commands[i-1u].kind,
                                                 source.commands[i-1u].gpr[1]))--i;
    if(i) {
      const auto& terminal=source.commands[i-1u];
      if(terminal.kind==Kind::Resolve && terminal.gpr[0]==device &&
         !terminal.gpr[1] && terminal.gpr[3]==present.gpr[1] &&
         terminal.captured_resolve_color_owner && terminal.captured_resolve_targets &&
         terminal.captured_resolve_fixed &&
         terminal.captured_resolve_targets->original_guest_device==device &&
         terminal.captured_resolve_fixed->original_guest_device==device &&
         terminal.captured_resolve_targets->original_rt0_guest_object==
             terminal.captured_resolve_color_owner)raster_end=i;
    }
  }
  const auto remember=[&](const Live* live,size_t i) {
    if(!live)return;
    if(live->original_rt0_guest_object)last_use[live->original_rt0_guest_object]=i;
    if(live->original_color_attachments)
      for(const auto& a:*live->original_color_attachments)
        if(a.guest_object)last_use[a.guest_object]=i;
  };
  for(size_t i=0;i<raster_end;++i) {
    const auto& cmd=source.commands[i];
    if(cmd.kind==Kind::SetRenderTarget && cmd.gpr[2])last_use[cmd.gpr[2]]=i;
    if(cmd.draw_ordinal<source.calls.size()) {
      const auto& draw=source.calls[cmd.draw_ordinal];
      if(draw.observed_vs_matrices)remember(&*draw.observed_vs_matrices,i);
    }
    remember(cmd.captured_clear_targets.get(),i);
    remember(cmd.captured_resolve_targets.get(),i);
  }
  uint32_t pending=0;
  size_t bound_at=0;
  const auto range=[](const OriginalSampleLayout& s) {
    return Original32BitSampleRange(s.pitch,s.height,s.samples,s.base_tile);
  };
  const auto layout=[&](const Live& live,const Fixed& fixed,bool depth)
      ->std::optional<OriginalSampleLayout> {
    if(live.original_guest_device!=device || fixed.original_guest_device!=device)return {};
    const auto& extent=depth?live.original_depth_extent:live.original_color_extent;
    const uint32_t owner=depth?live.original_depth_guest_object:live.original_rt0_guest_object;
    const auto surface=fixed.ReadOriginalXenosRegister(0x2000u);
    const auto info=fixed.ReadOriginalXenosRegister(depth?0x2002u:0x2001u);
    if(!owner || !extent || !surface || !info || !extent->width || !extent->height ||
       extent->width>8192u || extent->height>8192u || (*surface&0x3fffu)<extent->width ||
       ((*surface>>16u)&3u)>2u || (!depth && ((*info>>16u)&15u)))return {};
    if(!depth) {
      if(!live.original_color_attachments || !colors.contains(owner) || !rgba8(owner))return {};
      const auto& a=*live.original_color_attachments;
      if(a[0].guest_object!=owner || a[0].extent!=extent)return {};
      for(size_t slot=1;slot<4;++slot)if(a[slot].guest_object)return {};
    }
    OriginalSampleLayout s{extent->width,extent->height,*surface&0x3fffu,
        1u<<((*surface>>16u)&3u),*info&0x7ffu};
    if(!range(s))return {};
    return s;
  };
  const auto invalidate=[&](const std::optional<OriginalSampleLayout>& written,
                            uint32_t preserve=0u) {
    const auto bytes=written?range(*written):std::nullopt;
    if(!bytes){cleared.clear();return;}
    for(auto it=cleared.begin();it!=cleared.end();) {
      const auto old=range(it->second.layout);
      if(it->first==preserve){++it;continue;}
      if(!old || !bytes->Disjoint(*old))it=cleared.erase(it);else ++it;
    }
  };
  const auto used_by_transfer=[&](uint32_t owner) {
    if(transfers.contains(owner))return true;
    return std::any_of(transfers.begin(),transfers.end(),[&](const auto& p){return p.second==owner;});
  };
  const auto forget_retained=[&]() {
    for(auto it=cleared.begin();it!=cleared.end();)
      if(it->second.retained_for)it=cleared.erase(it);else ++it;
  };
  const auto find_source=[&](const OriginalSampleLayout& dst,uint32_t info) {
    uint32_t from=0;
    for(const auto& [owner,clear]:cleared) {
      if(owner==pending || clear.command>=bound_at || clear.info!=info ||
         (clear.retained_for && clear.retained_for!=pending) ||
         used_by_transfer(owner) || last_use.at(owner)>=bound_at ||
         !SameOriginalFourSampleRectangle(clear.layout,dst))continue;
      if(from)return uint32_t{0}; // ambiguous source: never guess
      from=owner;
    }
    return from;
  };
  const auto observe=[&](const Live& live) {
    if(live.original_rt0_guest_object)seen.insert(live.original_rt0_guest_object);
    if(live.original_color_attachments)
      for(const auto& a:*live.original_color_attachments)if(a.guest_object)seen.insert(a.guest_object);
  };
  for(size_t i=0;i<raster_end;++i) {
    const auto& cmd=source.commands[i];
    if(cmd.gpr[0]!=device)return;
    if(cmd.kind==Kind::SetRenderTarget) {
      const uint32_t slot=cmd.gpr[1],owner=cmd.gpr[2];
      if(slot>=4u)return;
      if(slot==0u) {
        // Only the first explicit bind of a never-observed owner can
        // acquire contents. Existing native handoffs take precedence.
        forget_retained();
        pending=owner && !seen.contains(owner) && !used_by_transfer(owner)?owner:0u;
        bound_at=i;
      }
      if(owner)seen.insert(owner);
      continue;
    }
    if(cmd.kind==Kind::SetDepthStencilSurface)continue;
    if(cmd.kind==Kind::Present)break;
    if(cmd.kind==Kind::Resolve) {
      // The admitted XDK Resolve selectors read their source. Require
      // the exact full, nonterminal RT0 Resolve and captured owner.
      if(cmd.gpr[1]>4u){cleared.clear();pending=0;continue;}
      const auto* live=cmd.captured_resolve_targets.get();
      const auto* fixed=cmd.captured_resolve_fixed.get();
      if(live)observe(*live);
      if(!pending || !live || !fixed || cmd.gpr[1] || cmd.gpr[2] || cmd.gpr[4] ||
         !cmd.gpr[3] || (source.commands.back().kind==Kind::Present &&
                         cmd.gpr[3]==source.commands.back().gpr[1]) ||
         pending!=live->original_rt0_guest_object || pending!=cmd.captured_resolve_color_owner) {
        if(!cmd.gpr[1])forget_retained();
        continue;
      }
      const auto dst=layout(*live,*fixed,false);
      const auto info=fixed->ReadOriginalXenosRegister(0x2001u);
      if(!dst || !info){forget_retained();continue;}
      const auto from=find_source(*dst,*info);
      if(from) {
        const auto& uniform=cleared.at(from).color;
        if(transfers.emplace(pending,from).second && uniform_colors &&
           IsNativeUniformClearColor(uniform))
          uniform_colors->emplace(pending,uniform);
        cleared.erase(from);
      }
      forget_retained();
      pending=0;
      continue;
    }
    const Live* live=nullptr;const Fixed* fixed=nullptr;
    uint32_t color_writes=0;bool depth_used=false;
    const xdk::OriginalXdkClearF* clear=nullptr;
    if(cmd.kind==Kind::ClearF && cmd.captured_clear && cmd.captured_clear_targets && cmd.captured_clear_fixed) {
      clear=&*cmd.captured_clear;live=cmd.captured_clear_targets.get();fixed=cmd.captured_clear_fixed.get();
      if(!clear->flags || (clear->flags&~0x3fu)){cleared.clear();continue;}
      color_writes=clear->flags&15u;depth_used=(clear->flags&0x30u)!=0u;
    } else if(cmd.draw_ordinal<source.calls.size()) {
      const auto& draw=source.calls[cmd.draw_ordinal];
      if(draw.observed_vs_matrices && draw.observed_shader_constants && draw.observed_shader_constants->fixed_graphics_state) {
        live=&*draw.observed_vs_matrices;fixed=&*draw.observed_shader_constants->fixed_graphics_state;
        const auto mask=fixed->ReadOriginalXenosRegister(0x2104u);
        const auto control=fixed->ReadOriginalXenosRegister(0x2200u);
        if(!mask || !control || (*mask&~0xffffu)){cleared.clear();continue;}
        color_writes=xdk::MatchesOriginalVertexOnlyFixedState(draw)?0u:*mask;
        depth_used=(*control&3u)!=0u;
      }
    }
    if(!live || !fixed || live->original_guest_device!=device || fixed->original_guest_device!=device) {
      cleared.clear();continue;
    }
    observe(*live);
    if(depth_used)invalidate(layout(*live,*fixed,true));
    // For any upper-slot writes or unknown layout invalidate every
    // candidate. Only a real full RT0 Clear can create a new proof.
    if(color_writes) {
      const auto color=layout(*live,*fixed,false);
      const bool upper=clear?(color_writes&~1u)!=0u:(color_writes&~15u)!=0u;
      const auto owner=live->original_rt0_guest_object;
      const auto info=fixed->ReadOriginalXenosRegister(0x2001u);
      // Native relayout executes at SetRenderTarget, before any Draw.
      // #406 shows a full 1x Clear, a 4x depth Clear, then Draws and
      // Resolve. A write to the exact destination must not destroy the
      // proof of its initial contents. It is not proof of a new Clear.
      // Keep only a unique exact match, after depth overlap checks.
      // The final Resolve still authenticates the same owner/layout.
      uint32_t preserve=0;
      if(!clear && !upper && pending && owner==pending && color && info &&
         cmd.draw_ordinal<source.calls.size() &&
         source.calls[cmd.draw_ordinal].gpr[0]==device) {
        preserve=find_source(*color,*info);
        if(preserve)cleared.at(preserve).retained_for=pending;
      }
      if(!preserve)forget_retained();
      invalidate(upper?std::nullopt:color,preserve);
      if(clear && color_writes==1u && clear->has_color && color && info &&
         !depth_used && !used_by_transfer(owner) &&
         xdk::IsOriginalFullTargetClear(*clear,color->width,color->height))
        cleared.emplace(owner,Cleared{*color,*info,i,clear->color});
    }
  }
}
} // namespace hulk::eor::gpu
