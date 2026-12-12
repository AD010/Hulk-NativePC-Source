#include "eor_diligent_backend_state.h"
namespace hulk::eor::gpu {
namespace {
OriginalResolveReuse::Region ExactResolveRegion(const xdk::OriginalResolveRegion& r) noexcept {
  return {r.source[0],r.source[1],r.source[2],r.source[3],r.destination[0],r.destination[1]};
}
}
bool DiligentEorDirectBackend::CanReplayOriginalXdkCommand(
    const xdk::RawCommand& cmd) const {
  if(!state_)return false;
  const auto& s=*state_;
  const auto& original=s.format.original_screen;
  const bool open=bool(s.live_open_plan);
  if(!original.exact_guest_to_native_targets_verified || !original.guest_device ||
     cmd.gpr[0]!=original.guest_device ||
     (open ? (!s.format.original_graph.active() || original.final_resolve_to_front_buffer_verified) :
       (!original.guest_rt0 || (!original.guest_depth && s.format.depth!=NativeDepthFormat::None) ||
        !original.guest_front_buffer)))
    return false;
  switch(cmd.kind) {
    case xdk::CommandKind::SetRenderTarget:
      if(xdk::IsUnusedOriginalColorSlotUnbind(cmd.kind,cmd.gpr[1],cmd.gpr[2]))return true;
      if(s.format.original_graph.HasUnusedUpperColor(cmd.gpr[1],cmd.gpr[2]))return true;
      return cmd.gpr[1]==0 && (s.format.original_graph.active() ?
          (s.format.original_graph.HasColor(cmd.gpr[2]) ||
           s.format.original_graph.HasUnusedColor(cmd.gpr[2])) : cmd.gpr[2]==original.guest_rt0);
    case xdk::CommandKind::SetDepthStencilSurface:
      return s.format.original_graph.active() ?
          s.format.original_graph.HasDepth(cmd.gpr[1]) :
          (!cmd.gpr[1] || cmd.gpr[1]==original.guest_depth);
    case xdk::CommandKind::ClearF:
      if(!cmd.captured_clear ||
         ((cmd.captured_clear->flags&0x30u) && s.format.depth==NativeDepthFormat::None) ||
         ((cmd.captured_clear->flags&0x20u) && s.format.depth!=NativeDepthFormat::D24S8))return false;
      if(s.format.original_graph.active()) {
        if(cmd.captured_clear_targets)
          return bool(PlanOriginalNativeClearOperations(s.format.original_graph,cmd,
              cmd.captured_clear_targets->original_rt0_guest_object));
        if(cmd.captured_clear->flags&0xeu)return false;
        return std::any_of(s.format.original_graph.colors.begin(),s.format.original_graph.colors.end(),
            [&](uint32_t id){return bool(PlanOriginalNativeClearOperations(s.format.original_graph,cmd,id));});
      }
      return !(cmd.captured_clear->flags&0xeu) &&
          xdk::IsOriginalFullTargetClear(*cmd.captured_clear,s.frame.original_guest.width,
                                        s.frame.original_guest.height);
    case xdk::CommandKind::Resolve:
      if(s.format.original_graph.active() && cmd.gpr[1]==4u) {
        const auto id=OriginalGraphDepthResolveSource(s.format.original_graph,cmd,
            s.format.original_independent_surface_epochs);
        if(!id || !s.format.original_graph.HasDepthResolveSource(cmd.gpr[3],*id))return false;
        const auto src=s.format.original_graph.SourceExtent(*id,s.frame.original_guest);
        const auto dst=s.format.original_graph.SourceExtent(cmd.gpr[3],s.frame.original_guest);
        return bool(xdk::DecodeOriginalDepthResolveRegion(cmd,src.width,src.height,dst.width,dst.height));
      }
      if(s.format.original_graph.active())
        return cmd.gpr[1]<=3u && !cmd.gpr[5] && !cmd.gpr[6] &&
           (!cmd.gpr[1] || s.format.original_graph.HasColor(cmd.captured_resolve_color_owner)) &&
           ((!cmd.gpr[2] && !cmd.gpr[4]) || cmd.captured_resolve) &&
           (open ? (cmd.gpr[3] && cmd.gpr[3]!=s.live_open_plan->front &&
                    s.format.original_graph.HasResolve(cmd.gpr[3])) :
                   (cmd.gpr[3]==original.guest_front_buffer || s.format.original_graph.HasResolve(cmd.gpr[3])));
      return original.final_resolve_to_front_buffer_verified &&
             (cmd.gpr[1]&7u)==0 &&
             (cmd.gpr[1]&0x300u)==0 &&
             cmd.gpr[3]==original.guest_front_buffer;
    case xdk::CommandKind::BeginTiling:
    case xdk::CommandKind::EndTiling:
      return original.original_tiling_has_no_host_aliases_verified;
    case xdk::CommandKind::Present:
      return original.final_resolve_to_front_buffer_verified &&
             cmd.gpr[1]==original.guest_front_buffer;
    default:
      return false;
  }
}
bool DiligentEorDirectBackend::CanReplayVerifiedOpenColorResolve(const xdk::RawCommand& cmd) const {
  return state_ && state_->live_open_plan && cmd.kind==xdk::CommandKind::Resolve &&
      cmd.gpr[1]<4u && state_->format.original_graph.color_resolve_sources.contains(cmd.gpr[3]) &&
      CanReplayOriginalXdkCommand(cmd);
}
bool DiligentEorDirectBackend::CanReplayOriginalXdkTerminalSelection(
    const xdk::RawCommand& cmd) const {
  if(!state_ || !state_->format.original_graph.active())
    return CanReplayOriginalXdkCommand(cmd);
  const auto& screen=state_->format.original_screen;
  return screen.exact_guest_to_native_targets_verified &&
      screen.final_resolve_to_front_buffer_verified && screen.guest_device &&
      screen.guest_front_buffer && cmd.gpr[0]==screen.guest_device &&
      cmd.draw_ordinal==UINT32_MAX &&
      xdk::IsOriginalTerminalTargetSelection(cmd.kind,cmd.gpr[1]) &&
      ((cmd.kind==xdk::CommandKind::SetRenderTarget && cmd.function==0x8287F2C0u) ||
       (cmd.kind==xdk::CommandKind::SetDepthStencilSurface && cmd.function==0x8287F628u));
}
bool DiligentEorDirectBackend::RebindOriginalFrontBuffer(const VerifiedSceneFormat& verified) {
  if(!state_ || state_->scene_open || state_->frame_preflight_ready)return false;
  auto& s=*state_;
  const auto& a=s.format.original_screen;
  const auto& b=verified.original_screen;
  if(!s.format.original_graph.active() || !verified.original_graph.active() ||
     s.format.color!=verified.color || s.format.depth!=verified.depth ||
     !verified.original_color_format_verified || !verified.original_depth_format_verified ||
     !b.exact_guest_to_native_targets_verified || !b.final_resolve_to_front_buffer_verified ||
     b.guest_front_buffer!=verified.original_graph.front_buffer ||
     a.guest_device!=b.guest_device ||
     a.guest_rt0!=s.format.original_graph.final_color ||
     b.guest_rt0!=verified.original_graph.final_color ||
     a.guest_depth!=b.guest_depth ||
     !SameOriginalTargetStorage(s.format.original_graph,verified.original_graph))return false;
  if(s.format.original_graph==verified.original_graph &&
     a.guest_front_buffer==b.guest_front_buffer &&
     a.original_tiling_has_no_host_aliases_verified==
         b.original_tiling_has_no_host_aliases_verified &&
     s.format.full_color_overwrites==verified.full_color_overwrites &&
     s.format.original_independent_surface_epochs==verified.original_independent_surface_epochs)return true;
  // Full-image overwrite witnesses belong to the current source sequence,
  // even if every native image and the front buffer are unchanged.
  // The Present identity or initial attachment selection can change
  // without changing resident native allocations. Refresh the complete
  // per-frame graph before validating its exact command chronology.
  // Successfully composited epochs can keep their uploads until the GPU fence.
  // Reject unfinished staging, not ordinary asynchronous GPU ownership.
  if(!OnlyCompositedOriginalUploads(s.runtime_uploads,s.last_composited_frame) ||
     !OnlyCompositedOriginalUploads(s.font_uploads,s.last_composited_frame))return false;
  auto next=verified;
  s.format=std::move(next);
  return true;
}
const char* DiligentEorDirectBackend::LastOriginalTimelineFailure() const noexcept {
  return state_ ? state_->timeline_failure.data() : "backend state unavailable";
}
const OriginalTargetFailureWitness* DiligentEorDirectBackend::LastOriginalTimelineWitness() const noexcept {
  return state_ ? &state_->timeline_witness : nullptr;
}
bool DiligentEorDirectBackend::CanReplayOriginalXdkTimeline(
    const xdk::Frame& source) const {
  if(!state_)return false;
  auto& s=*state_;
  s.timeline_failure[0]='\0';
  s.timeline_witness={};
  const auto fail=[&](const char* phase,const char* reason,size_t index,
      const xdk::RawCommand* command,const OriginalTargetFailureWitness* witness)->bool {
    const size_t command_index=witness && witness->command!=SIZE_MAX?
        witness->command:index;
    const auto* diagnostic_command=command;
    if(!diagnostic_command && command_index<source.commands.size())
      diagnostic_command=&source.commands[command_index];
    const uint32_t draw=diagnostic_command?diagnostic_command->draw_ordinal:
        witness?witness->draw:UINT32_MAX;
    const uint32_t kind=diagnostic_command?
        static_cast<uint32_t>(diagnostic_command->kind):UINT32_MAX;
    const uint32_t function=diagnostic_command?diagnostic_command->function:0u;
    const char* target_phase=witness && witness->phase?witness->phase:"n/a";
    s.timeline_witness=witness?*witness:OriginalTargetFailureWitness{};
    if(diagnostic_command) {
      // The planner's phase identifies the exact failed graph pass and
      // must survive copying the witness into the backend for QA output.
      if(!witness)s.timeline_witness.phase=phase;
      s.timeline_witness.command=command_index;
      s.timeline_witness.draw=draw;
    }
      std::snprintf(s.timeline_failure.data(),s.timeline_failure.size(),
          "%s: %s; target-phase=%s; command=%zu; draw=%u; kind=%u; function=%08x",
          phase,reason?reason:"unspecified rejection",target_phase,command_index,
          draw,kind,function);
    } else {
      std::snprintf(s.timeline_failure.data(),s.timeline_failure.size(),
          "%s: %s; target-phase=%s",
          phase,reason?reason:"unspecified rejection",target_phase);
    }
    return false;
  };
  if(s.live_open_plan)
    return fail("frame mode","closed timeline validation called for a live open prefix",
        SIZE_MAX,nullptr,nullptr);
  if(!xdk::ValidateOriginalCommandTimeline(source))
    return fail("command chronology","original command timeline failed source validation",
        SIZE_MAX,nullptr,nullptr);
  if(s.format.original_graph.active()) {
    const char* rejection=nullptr;
    OriginalTargetFailureWitness target_witness{};
    const auto plan=PlanOriginalNativeTargets(source,s.frame.original_guest.width,
        s.frame.original_guest.height,&rejection,&s.format.full_color_overwrites,
        &target_witness,s.frame.world);
    if(!plan)
      return fail("target graph planning",rejection?rejection:
          "source target graph could not be planned",SIZE_MAX,nullptr,&target_witness);
    if(plan->samples!=s.frame.samples)
      return fail("target graph comparison","native sample count differs from the active scene",
          SIZE_MAX,nullptr,nullptr);
    if(plan->format.color!=s.format.color)
      return fail("target graph comparison","native color format differs from the active scene",
          SIZE_MAX,nullptr,nullptr);
    if(plan->format.depth!=s.format.depth)
      return fail("target graph comparison","native depth format differs from the active scene",
          SIZE_MAX,nullptr,nullptr);
    if(plan->format.original_graph!=s.format.original_graph)
      return fail("target graph comparison","source attachment/resolve ownership differs from allocated graph",
          SIZE_MAX,nullptr,nullptr);
    if(plan->format.original_independent_surface_epochs!=s.format.original_independent_surface_epochs)
      return fail("target graph comparison","independent surface-lifetime proof changed",
          SIZE_MAX,nullptr,nullptr);
    if(plan->format.original_screen.guest_device!=s.format.original_screen.guest_device)
      return fail("target graph comparison","original XDK device identity changed",
          SIZE_MAX,nullptr,nullptr);
    const auto& graph=plan->format.original_graph;
    uint32_t active=graph.first_color;
    bool final_resolved=false;
    for(size_t index=0;index<source.commands.size();++index) {
      const auto& cmd=source.commands[index];
      if(cmd.draw_ordinal!=UINT32_MAX)continue;
      if(final_resolved && xdk::IsOriginalTerminalTargetSelection(cmd.kind,cmd.gpr[1])) {
        if(!CanReplayOriginalXdkTerminalSelection(cmd))
          return fail("terminal target selection","terminal front/depth selection rejected",
              index,&cmd,nullptr);
        continue;
      }
      if(!CanReplayOriginalXdkCommand(cmd))
        return fail("source command admission","command is not supported by the verified native target contract",
            index,&cmd,nullptr);
      if(cmd.kind==xdk::CommandKind::SetRenderTarget && cmd.gpr[1]==0)
        active=cmd.gpr[2];
      if(cmd.kind==xdk::CommandKind::ClearF &&
         !PlanOriginalNativeClearOperations(graph,cmd,active))
        return fail("ClearF target mapping","clear flags or selected native attachment set is not representable",
            index,&cmd,nullptr);
      if(cmd.kind!=xdk::CommandKind::Resolve)continue;
      if(cmd.gpr[1]==4u) {
        const auto depth=OriginalGraphDepthResolveSource(graph,cmd,
            s.format.original_independent_surface_epochs);
        if(!depth)
          return fail("depth Resolve source","no uniquely authenticated original depth source",
              index,&cmd,nullptr);
        if(!graph.HasDepthResolveSource(cmd.gpr[3],*depth))
          return fail("depth Resolve ownership","destination is not owned by this exact source depth epoch",
              index,&cmd,nullptr);
        const auto a=graph.SourceExtent(*depth,s.frame.original_guest);
        const auto d=graph.SourceExtent(cmd.gpr[3],s.frame.original_guest);
        const auto ha=graph.HostExtent(*depth,s.frame);
        const auto hd=graph.HostExtent(cmd.gpr[3],s.frame);
        const auto region=xdk::DecodeOriginalDepthResolveRegion(cmd,a.width,a.height,d.width,d.height);
        if(!region)
          return fail("depth Resolve region","logical depth copy region or flags are unsupported",
              index,&cmd,nullptr);
        if(!xdk::MapOriginalResolveRegion(*region,a.width,a.height,d.width,d.height,
                                    ha.width,ha.height,hd.width,hd.height))
          return fail("depth Resolve physical mapping","logical depth region has no valid native image mapping",
              index,&cmd,nullptr);
        continue;
      }
      const auto selected=xdk::OriginalColorResolveSource(cmd,active);
      if(!selected)
        return fail("color Resolve source","no unique source color owner for this Resolve",
            index,&cmd,nullptr);
      if(cmd.gpr[3]==graph.front_buffer) {
        if(!graph.HasFinalColorResolveSource(cmd.gpr[3],*selected))
          return fail("final color Resolve ownership","front buffer is not the verified final color destination",
              index,&cmd,nullptr);
      } else if(!graph.HasColorResolveSource(cmd.gpr[3],*selected))
        return fail("intermediate color Resolve ownership","destination is not mapped to this exact source color owner",
            index,&cmd,nullptr);
      const auto a=graph.SourceExtent(*selected,s.frame.original_guest);
      const auto d=graph.SourceExtent(cmd.gpr[3],s.frame.original_guest);
      const auto ha=graph.HostExtent(*selected,s.frame);
      const auto hd=graph.HostExtent(cmd.gpr[3],s.frame);
      const auto region=xdk::DecodeOriginalColorResolveRegion(cmd,a.width,a.height,d.width,d.height);
      if(!region)
        return fail("color Resolve region","logical color copy region or flags are unsupported",
            index,&cmd,nullptr);
      if(!xdk::MapOriginalResolveRegion(*region,a.width,a.height,d.width,d.height,
                                  ha.width,ha.height,hd.width,hd.height))
        return fail("color Resolve physical mapping","logical color region has no valid native image mapping",
            index,&cmd,nullptr);
      final_resolved=cmd.gpr[3]==graph.front_buffer;
    }
    return true;
  }
  if(source.calls.empty())
    return fail("single-target timeline","no original Draw exists; this path cannot prove a presentable frame",
        SIZE_MAX,nullptr,nullptr);
  const auto& first=source.calls.front();
  const bool inherited=first.observed_vs_matrices &&
      MatchesVerifiedOriginalXdkMainDrawTargets(
          *first.observed_vs_matrices,s.format.original_screen,
          first.observed_vs_matrices->original_depth_guest_object!=0,
          xdk::IsVerifiedVertexOnlyDraw(first));
  bool pre_draw_rt_change=false,pre_draw_depth_change=false;
  for(const auto& event:source.commands) {
    if(event.draw_ordinal!=UINT32_MAX)break;
    if(event.kind==xdk::CommandKind::SetRenderTarget && event.gpr[1]==0)
      pre_draw_rt_change=true;
    else if(event.kind==xdk::CommandKind::SetDepthStencilSurface)
      pre_draw_depth_change=true;
  }
  bool rt=inherited && !pre_draw_rt_change;
  std::optional<uint32_t> depth;
  if(inherited && !pre_draw_depth_change)depth=first.observed_vs_matrices->original_depth_guest_object;
  bool cleared=false,drew=false,resolved=false,tiling=false;
  for(size_t index=0;index<source.commands.size();++index) {
    const auto& cmd=source.commands[index];
    if(cmd.draw_ordinal!=UINT32_MAX) {
      if(cmd.draw_ordinal>=source.calls.size())
        return fail("Draw chronology","Draw ordinal is outside the captured source-call table",
            index,&cmd,nullptr);
      const auto& call=source.calls[cmd.draw_ordinal];
      if(!rt || !depth || !cleared || resolved || !call.observed_vs_matrices ||
         call.observed_vs_matrices->original_depth_guest_object!=*depth ||
         !MatchesVerifiedOriginalXdkMainDrawTargets(*call.observed_vs_matrices,
             s.format.original_screen,*depth!=0,
             xdk::IsVerifiedVertexOnlyDraw(call)))
        return fail("single-target Draw ownership","Draw does not match the initialized RT0/depth epoch",
            index,&cmd,nullptr);
      drew=true;
      continue;
    }
    if(!CanReplayOriginalXdkCommand(cmd))
      return fail("source command admission","command is not supported by the verified single-target contract",
          index,&cmd,nullptr);
    switch(cmd.kind) {
      case xdk::CommandKind::SetRenderTarget:
        if(resolved)
          return fail("render-target chronology","RT0 changed after final Resolve",
              index,&cmd,nullptr);
        if(xdk::IsUnusedOriginalColorSlotUnbind(cmd.kind,cmd.gpr[1],cmd.gpr[2]))break;
        rt=true;break;
      case xdk::CommandKind::SetDepthStencilSurface:
        if(resolved)
          return fail("depth-target chronology","depth selection changed after final Resolve",
              index,&cmd,nullptr);
        depth=cmd.gpr[1];break;
      case xdk::CommandKind::ClearF:
        if(resolved || ((cmd.captured_clear->flags&1u) && !rt) ||
           ((cmd.captured_clear->flags&0x30u) && (!depth || !*depth)))
          return fail("ClearF chronology","clear targets are not initialized/selected before Resolve",
              index,&cmd,nullptr);
        if(cmd.captured_clear->flags&1u)cleared=true;
        break;
      case xdk::CommandKind::BeginTiling:
        if(tiling || resolved || !rt)
          return fail("tiling chronology","BeginTiling conflicts with active target/Resolve state",
              index,&cmd,nullptr);
        tiling=true;break;
      case xdk::CommandKind::EndTiling:
        if(!tiling || resolved)
          return fail("tiling chronology","EndTiling has no matching active tiling scope",
              index,&cmd,nullptr);
        tiling=false;break;
      case xdk::CommandKind::Resolve:
        if(!drew || tiling || resolved)
          return fail("Resolve chronology","final Resolve requires Draws and a closed tiling scope",
              index,&cmd,nullptr);
        resolved=true;break;
      case xdk::CommandKind::Present:
        if(!resolved || !drew || tiling)
          return fail("Present chronology","Present precedes a complete resolved source frame",
              index,&cmd,nullptr);
        break;
      default:
        return fail("source command kind","command kind has no implementation in the single-target path",
            index,&cmd,nullptr);
    }
  }
  if(!rt)return fail("frame completion","no verified RT0 is selected",SIZE_MAX,nullptr,nullptr);
  if(!depth)return fail("frame completion","no verified depth selection is available",SIZE_MAX,nullptr,nullptr);
  if(!cleared)return fail("frame completion","no color Clear initializes the host frame",SIZE_MAX,nullptr,nullptr);
  if(!drew)return fail("frame completion","no original Draw was recorded",SIZE_MAX,nullptr,nullptr);
  if(!resolved)return fail("frame completion","no final Resolve was recorded",SIZE_MAX,nullptr,nullptr);
  if(tiling)return fail("frame completion","tiling scope remains open at Present",SIZE_MAX,nullptr,nullptr);
  return true;
}
bool DiligentEorDirectBackend::SuspendForRecordedSegment() {
  return state_ && state_->scene_open && !state_->finished &&
      !state_->source_resolve_recorded && state_->scene.SuspendForRecordedSegment();
}
bool DiligentEorDirectBackend::ResumeAfterRecordedSegment() {
  return state_ && state_->scene_open && !state_->finished &&
      !state_->source_resolve_recorded && state_->scene.ResumeAfterRecordedSegment();
}
bool DiligentEorDirectBackend::ReplayOriginalXdkCommand(
    const xdk::RawCommand& cmd) {
  if(!state_)return false;
  auto& s=*state_;
  // The final native Resolve is physically deferred to ResolveScene.
  // Keep its actual color attachment selected even if guest state has
  // moved on. These commands were checked by the full source timeline.
  if(s.format.original_graph.active() && s.scene_open && !s.finished &&
     s.source_timeline_active && s.source_resolve_recorded &&
     xdk::IsOriginalTerminalTargetSelection(cmd.kind,cmd.gpr[1]))
    return CanReplayOriginalXdkTerminalSelection(cmd);
  if(!CanReplayOriginalXdkCommand(cmd))return false;
  if(cmd.kind==xdk::CommandKind::Present) {
    // Validate the source Present BEFORE CompositeOutput touches the
    // physical swapchain. This records authorization, not a GPU Present.
    if(!s.finished || !s.scene_open || !s.source_timeline_active ||
       !s.source_resolve_recorded || s.source_present_recorded)
      return false;
    s.source_present_recorded=true;
    return true;
  }
  if(!s.scene_open || s.finished)return false;
  s.source_timeline_active=true;
  switch(cmd.kind) {
    case xdk::CommandKind::SetDepthStencilSurface:
      if(s.format.original_graph.active()) {
        const auto id=cmd.gpr[1];
        if(!s.scene.SetOriginalDepthTarget(id))return false;
        // The relayout can populate the native DSV outside a Draw.
        // Conservatively invalidate even on a subsequent identical bind.
        if(s.format.original_graph.depth_sample_relayouts.contains(id))
          s.depth_resolve_reuse.ColorWritten(id);
        return true;
      }
      return s.scene.SetDepthBound(cmd.gpr[1]!=0);
    case xdk::CommandKind::SetRenderTarget:
      if(xdk::IsUnusedOriginalColorSlotUnbind(cmd.kind,cmd.gpr[1],cmd.gpr[2]))return true;
      // The full source timeline proves these additional selections
      // receive no color writes, clears or resolves. Never route them
      // into physical RT0.
      if(s.format.original_graph.HasUnusedUpperColor(cmd.gpr[1],cmd.gpr[2]))return true;
      if(s.format.original_graph.active()) {
        const auto id=cmd.gpr[2];
        if(!s.scene.SetOriginalColorTarget(id))return false;
        // Relayout changes the destination image outside original Draws.
        // Conservatively invalidate its Resolve/scratch generation on bind.
        if(s.format.original_graph.color_sample_relayouts.contains(id))
          s.resolve_reuse.ColorWritten(s.format.original_graph.ColorBacking(id));
        return true;
      }
      return true;
    case xdk::CommandKind::BeginTiling:
    case xdk::CommandKind::EndTiling:
      // Host scene is already bound. The exact source target identity and
      // (when tiled) alias-free mapping were proved in frame preflight.
      return true;
    case xdk::CommandKind::ClearF:
      if(s.format.original_graph.active()) {
        const auto rt0=s.scene.ActiveOriginalColor();
        const auto plan=PlanOriginalNativeClearOperations(s.format.original_graph,cmd,rt0);
        if(!plan)return false;
        for(uint32_t i=0;i<plan->count;++i) {
          const auto& operation=plan->operations[i];
          if((rt0 && !s.scene.SetOriginalColorTarget(operation.owner)) ||
             !s.scene.ClearVerifiedOriginalXdk(operation.clear,s.frame.original_guest)) {
            s.scene.AbortScene();return false;
          }
          if(operation.clear.flags&1u)s.resolve_reuse.ColorWritten(s.format.original_graph.ColorBacking(operation.owner));
          if(operation.clear.flags&0x30u)s.depth_resolve_reuse.ColorWritten(s.scene.ActiveOriginalDepth());
        }
        if(!s.scene.SetOriginalColorTarget(rt0)) {s.scene.AbortScene();return false;}
        return true;
      }
      if(!cmd.captured_clear ||
         !s.scene.ClearVerifiedOriginalXdk(*cmd.captured_clear,s.frame.original_guest))return false;
      if(cmd.captured_clear->flags&1u)s.resolve_reuse.ColorWritten(s.scene.ActiveOriginalColor());
      if(cmd.captured_clear->flags&0x30u)s.depth_resolve_reuse.ColorWritten(s.scene.ActiveOriginalDepth());
      return true;
    case xdk::CommandKind::Resolve:
      // The real native color+depth target remains resident through
      // DrawIndexed; physical MSAA resolve is performed by ResolveScene()
      // immediately after the final source Draw, not against guest EDRAM.
      if(s.source_resolve_recorded)return false;
      if(s.format.original_graph.active() && cmd.gpr[1]==4u) {
        const auto id=OriginalGraphDepthResolveSource(s.format.original_graph,cmd,
            s.format.original_independent_surface_epochs);
        if(!id)return false;
        const auto src=s.format.original_graph.SourceExtent(*id,s.frame.original_guest);
        const auto dst=s.format.original_graph.SourceExtent(cmd.gpr[3],s.frame.original_guest);
        const auto region=xdk::DecodeOriginalDepthResolveRegion(cmd,src.width,src.height,dst.width,dst.height);
        const auto dest=cmd.gpr[3];
        if(!region || s.scene.ActiveOriginalDepth()!=*id ||
           !s.format.original_graph.HasDepthResolveSource(dest,*id))return false;
        const auto exact=ExactResolveRegion(*region);
        // Packed D24S8 and the decoded float24 view belong to the same
        // destination generation. Never skip a first/incomplete atlas copy.
        const auto view=s.format.original_graph.HasFloat24DepthResolve(dest)?
            OriginalResolvedView::DepthFloatRR11:OriginalResolvedView::DepthRR11;
        if(s.depth_resolve_reuse.CanReuseExact(*id,dest,exact) &&
           s.scene.IntermediatePackedDepthTexture(dest) &&
           s.scene.IntermediateColorSRV(dest,view))return true;
        if(!s.scene.ResolveOriginalDepthIntermediate(dest,*id,region))return false;
        s.depth_resolve_reuse.ResolvedExact(*id,dest,exact);
        return true;
      }
      if(s.format.original_graph.active()) {
        const auto rt0=s.scene.ActiveOriginalColor();
        const auto selected=xdk::OriginalColorResolveSource(cmd,rt0);
        if(!selected || !s.format.original_graph.HasColor(*selected))return false;
        const auto color=*selected,dest=cmd.gpr[3];
        const auto& graph=s.format.original_graph;
        if(dest==s.format.original_screen.guest_front_buffer ?
            !graph.HasFinalColorResolveSource(dest,color) :
            !graph.HasColorResolveSource(dest,color))return false;
        // Check before consulting reuse: a cached physical alias does not
        // authorize an unobserved logical color owner.
        const auto backing=graph.ColorBacking(color);
        const auto size=s.format.original_graph.SourceExtent(color,s.frame.original_guest);
        const auto destination=s.format.original_graph.SourceExtent(dest,s.frame.original_guest);
        const auto region=xdk::DecodeOriginalColorResolveRegion(cmd,size.width,size.height,
            destination.width,destination.height);
        if(!region)return false;
        const bool full=size.width==destination.width && size.height==destination.height &&
            region->IsFull(size.width,size.height);
        if(dest!=s.format.original_screen.guest_front_buffer) {
          const auto exact=ExactResolveRegion(*region);
          if((s.resolve_reuse.CanReuse(backing,dest,full) ||
              (!full && s.resolve_reuse.CanReuseExact(backing,dest,exact))) &&
             s.scene.IntermediateColorSRV(dest))return true;
          if(!s.scene.SetOriginalColorTarget(color) ||
             !s.scene.ResolveOriginalIntermediate(dest,region) ||
             !s.scene.SetOriginalColorTarget(rt0)) {
            s.scene.AbortScene();return false;
          }
          if(full)s.resolve_reuse.Resolved(backing,dest,full);
          else s.resolve_reuse.ResolvedExact(backing,dest,exact);
          return true;
        }
        // Terminal Resolve leaves the independently selected source
        // bound for the existing sole physical ResolveScene/Present.
        if(!full || !s.scene.SetOriginalColorTarget(color))return false;
      }
      s.source_resolve_recorded=true;
      return true;
    default:return false;
  }
}

} // namespace hulk::eor::gpu
