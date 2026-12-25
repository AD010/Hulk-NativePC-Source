#include "eor_aot_draw_bridge.h"
#include "eor_spirv_texture_bindings.h"
#include <algorithm>
#include <bit>
#include <stdexcept>
#include <string>
#include <map>
#include <vector>

namespace hulk::eor::aot {
namespace {
// Genuine guest triangle lists and frontend triangle fans can be lowered
// into host DrawIndexed only after verifying the complete original host
// vertex/index correspondence and material ownership. Never accept UP.
bool MatchesOriginalXdkDraw(
    const xdk::RawDraw& source,const BoundIndexedDraw& host) noexcept {
  const auto& draw=host.draw;
  if(!draw.guest_vs_matrices)return false;
  if(source.observed_vs_matrices) {
    const auto& recorded=*source.observed_vs_matrices;
    const auto& bound=*draw.guest_vs_matrices;
    if(recorded.original_guest_device!=bound.original_guest_device ||
       recorded.original_rt0_guest_object!=bound.original_rt0_guest_object ||
       recorded.original_depth_guest_object!=bound.original_depth_guest_object ||
       recorded.original_vertex_declaration_guest_object!=bound.original_vertex_declaration_guest_object ||
       recorded.original_vs_guest_object!=bound.original_vs_guest_object ||
       recorded.original_ps_guest_object!=bound.original_ps_guest_object)
      return false;
  }
  if(!ProvesOriginalVertexTextureBindings(source,host.original_samplers,&host.vertex_source_sha256))
    return false;
  if(host.original_vertex_sampling && host.original_vertex_sampling->sampled_slots) {
    if(!source.observed_live_vertex_shader_header ||
       !source.observed_live_vertex_shader_header->vertex_sampling ||
       host.original_vertex_sampling->source!=source.observed_live_vertex_shader_header->vertex_sampling->source ||
       host.original_vertex_sampling->sampled_slots!=source.observed_live_vertex_shader_header->vertex_sampling->sampled_slots ||
       !source.observed_vs_matrices ||
       source.observed_vs_matrices->original_vertex_texture_guest_objects!=draw.guest_vs_matrices->original_vertex_texture_guest_objects ||
       source.observed_shader_constants!=draw.guest_shader_constants)return false;
  }
  if(draw.original_vertex_only) {
    if(!source.observed_shader_constants || !draw.guest_shader_constants ||
       source.observed_shader_constants!=draw.guest_shader_constants ||
       !xdk::MatchesOriginalVertexOnlyFixedState(source) || !host.original_runtime_draw ||
       host.effect_hash || host.pass_index!=0 || host.pixel_source_sha256!=Digest{} ||
       !ProvesOriginalVertexOnlyTextureBindings(source,host.original_samplers,
           host.original_model_hash,draw.source_ordinal,host.vertex_source_sha256) ||
       !source.observed_vs_matrices ||
       host.original_model_hash!=source.gpr[0] ||
       host.original_model_hash!=source.observed_vs_matrices->original_guest_device)
      return false;
  }
  if(host.original_runtime_draw) {
    const auto& method=source.original_engine_shader_method;
    if(host.original_point_list!=xdk::IsOriginalRuntimePointDraw(source) ||
       host.original_line_list!=xdk::IsOriginalRuntimeLineDraw(source) ||
       host.original_rect_list!=xdk::IsOriginalRuntimeRectDraw(source))return false;
    if(host.original_surface_ordinal!=draw.source_ordinal ||
       host.original_mesh_header_offset!=SIZE_MAX || host.original_dynamic_font_draw)return false;
    if(draw.original_vertex_only) {
      if(!host.original_direct_xdk_runtime)return false;
    } else if(host.original_direct_xdk_runtime) {
      if(!ProvesDirectXdkRuntimeBindings(source,host.original_samplers,host.original_model_hash) ||
         source.observed_live_pixel_shader_header->pixel_sampling->source!=host.pixel_source_sha256)return false;
    } else if(!method || !method->original_pass_vs_ps_xdk_binding_verified ||
       method->original_pass_material_context_guest!=host.original_model_hash)return false;
  }
  if((host.original_point_list || host.original_line_list || host.original_rect_list) && !host.original_runtime_draw)return false;
  if(const auto indexed=xdk::DecodeOriginalIndexedXdkCall(source)) {
    const auto expected=host.original_runtime_draw ?
        xdk::VerifiedRuntimeIndexCount(source,indexed->primitive,indexed->index_count) :
        std::optional<uint32_t>(indexed->index_count);
    return expected && !host.source_nonindexed_linearization_verified &&
           indexed->guest_device==draw.guest_vs_matrices->original_guest_device &&
           *expected==draw.index_count;
  }
  if(source.kind==xdk::Kind::EndVertices && !host.original_runtime_draw) {
    const auto glyphs=xdk::DecodeOriginalFontVertices(source);
    return glyphs && host.original_dynamic_font_draw &&
           host.source_nonindexed_linearization_verified &&
           glyphs->guest_device==draw.guest_vs_matrices->original_guest_device &&
           glyphs->vertex_count/4u*6u==draw.index_count;
  }
  const auto vertices=host.original_runtime_draw ? xdk::DecodeOriginalRuntimeVertices(source) :
                                                   xdk::DecodeOriginalVerticesXdkCall(source);
  const auto indices=vertices ?
      (host.original_runtime_draw ? xdk::VerifiedRuntimeIndexCount(source,vertices->primitive,vertices->vertex_count) : xdk::VerifiedTriangleListCount(vertices->primitive,vertices->vertex_count)) :
      std::nullopt;
  return indices && host.source_nonindexed_linearization_verified &&
         vertices->guest_device==draw.guest_vs_matrices->original_guest_device &&
         *indices==draw.index_count;
}
class ForwardingBackend final : public native::Backend {
 public:
  ForwardingBackend(std::span<const BoundIndexedDraw> draws,
                    const ShaderBank& bank,const ReflectionBank& reflection,
                    ShaderBindingBackend& target,const xdk::Frame* source,
                    bool* scene_begin_attempted,NativeReplayProgress progress,
                    bool already_prepared=false)
      :draws_(draws),bank_(bank),reflection_(reflection),
       target_(target),source_(source),scene_begin_attempted_(scene_begin_attempted),progress_(progress),
       preflight_end_(already_prepared?draws.size():0u){}
  bool HasVerifiedClearOnlyScene() const override {
    return draws_.empty() && source_ && source_->calls.empty() &&
           xdk::ValidateOriginalCommandTimeline(*source_) &&
           target_.CanReplayOriginalXdkTimeline(*source_);
  }
  bool BeginScene(native::Size size,uint32_t samples) override {
    // ReplayNativeScene has now validated the complete physical frame and
    // every native Draw. Do not leave a prepared PSO/constant epoch latched
    // if that validation rejects a frame before this entry point.
    // The default path remains all-or-nothing preflight. The explicit
    // segmented route admits only its first actual source Draw batch.
    // The complete source/material provenance gate still precedes Begin.
    const size_t first=source_ && progress_.first_preflight_draws ?
        (std::min)(progress_.first_preflight_draws,draws_.size()) : draws_.size();
    bool prepared=false;
    size_t admitted=first;
    if(progress_.initial_clear_prefix) {
      if(!source_ || draws_.empty() || progress_.first_preflight_draws ||
         progress_.initial_clear_prefix>=source_->commands.size())
        throw std::invalid_argument("Invalid initial native clear prefix");
      xdk::Frame prefix{};
      prefix.sequence=source_->sequence;
      prefix.native_prefix_epoch=source_->native_prefix_epoch;
      prefix.commands.assign(source_->commands.begin(),
          source_->commands.begin()+progress_.initial_clear_prefix);
      if(!xdk::ValidateOriginalOpenCommandTimeline(prefix))
        throw std::invalid_argument("Initial native clear prefix includes invalid commands or Draws");
      prepared=target_.PreflightOriginalOpenClearPrefix(prefix);
      admitted=0;
    } else {
      prepared=draws_.empty() ?
          (source_ && target_.PreflightOriginalClearOnlyScene(*source_)) :
          target_.PreflightOriginalScene(draws_.first(first));
    }
    if(!prepared) {
      const auto* detail=draws_.empty()?nullptr:target_.LastOriginalPreflightFailure();
      throw std::runtime_error(detail && *detail?detail:
          "Source-proven native Vulkan frame PSO/resource preflight failed");
    }
    // Only NOW can the original source begin altering host color/depth.
    // A shader/owner/PSO rejection before this point must retain NativeX.
    // Mark before delegating: a failing driver bind may already touch RTs.
    preflight_end_=admitted;
    target_begin_attempted_=true;
    if(scene_begin_attempted_)*scene_begin_attempted_=true;
    return target_.BeginScene(size,samples);
  }
  void AbortScene() noexcept override {
    // A preflight rejection never opened a target scene. Calling the
    // underlying AbortScene here could disturb the compatible presenter.
    if(target_begin_attempted_)target_.AbortScene();
  }
  bool DrawIndexed(const native::IndexedDraw& draw) override {
    if(position_>=draws_.size())
      throw std::logic_error("EoR draw/compiled shader pairing overflow");
    const auto& pair=draws_[position_];
    // Reject mismatched source geometry BEFORE replaying any guest XDK
    // render-target or clear events into the live Vulkan context.
    if(pair.draw.vertex_buffer!=draw.vertex_buffer ||
       pair.draw.index_buffer!=draw.index_buffer ||
       pair.draw.vertex_shader!=draw.vertex_shader ||
       pair.draw.pixel_shader!=draw.pixel_shader ||
       pair.draw.original_vertex_only!=draw.original_vertex_only ||
       pair.draw.first_index!=draw.first_index ||
       pair.draw.index_count!=draw.index_count ||
       pair.draw.base_vertex!=draw.base_vertex ||
       pair.draw.source_frame!=draw.source_frame ||
       pair.draw.source_ordinal!=draw.source_ordinal)
      throw std::invalid_argument("EoR command/shader sequence mismatch");
    const auto* vs=bank_.Find(pair.vertex_source_sha256,Stage::Vertex);
    const auto* ps=bank_.Find(pair.pixel_source_sha256,Stage::Pixel);
    const auto* vr=reflection_.Find(pair.vertex_source_sha256,Stage::Vertex);
    const auto* pr=reflection_.Find(pair.pixel_source_sha256,Stage::Pixel);
    if(!vs || !vr || (!draw.original_vertex_only && (!ps || !pr)))
      throw std::logic_error("Unknown original Xenos shader or constant layout");
    // Missing original shader/reflection evidence must not replay GPU events.
    // Build diagnostic strings only on failure. The original city scene
    // can issue thousands of successful draws per frame; logging metadata
    // must not allocate strings in their normal submission path.
    const auto draw_position=position_;
    const auto draw_context=[&] {
      return "batch draw " + std::to_string(draw_position) +
          " (source frame " + std::to_string(draw.source_frame) +
          ", ordinal " + std::to_string(draw.source_ordinal) + ")";
    };
    // Replay intervening original state commands first, including any
    // surface expansion notified at their exact source boundary. Then
    // admit the next batch against the same retained scene.
    if(!ReplayBeforeDraw(draw))
      throw std::runtime_error("Original XDK timeline rejected " + draw_context());
    if(position_==preflight_end_) {
      if(!source_ || position_>UINT32_MAX ||
         !target_.AppendOriginalScenePreflight(source_->sequence,
             static_cast<uint32_t>(position_),draws_.subspan(position_))) {
        const auto* detail=target_.LastOriginalPreflightFailure();
        throw std::runtime_error(detail && *detail?detail:
            "Source-proven native Vulkan continuation preflight failed");
      }
      preflight_end_=draws_.size();
    }
    ++position_;
    // Preserve the exact first failed binding stage instead of reporting
    // only a generic native Draw submission failure after frame rollback.
    const auto reject=[&](const char* stage,const char* detail=nullptr)->bool {
      std::string message="EoR Vulkan " + draw_context() + " rejected at " + stage;
      if(detail && *detail) {message += ": ";message += detail;}
      throw std::runtime_error(std::move(message));
    };
    if(!(pair.original_runtime_draw ? target_.BindOriginalRuntimeSurface(pair.original_model_hash,pair.original_surface_ordinal) :
             target_.BindOriginalSurface(pair.original_model_hash,pair.original_surface_ordinal)))
      return reject("BindOriginalSurface");
    if(draw.original_vertex_only) {
      if(!target_.BindOriginalVertexOnlyProgram(pair.vertex_source_sha256,*vs,*vr))
        return reject("BindOriginalVertexOnlyProgram");
      if(!target_.BindOriginalSamplers(pair.original_samplers))
        return reject("BindOriginalSamplers");
      if(!target_.DrawIndexed(draw))
        return reject("VertexOnlyDrawIndexed",target_.LastOriginalDrawFailure());
      RecordPrefix();
      return true;
    }
    if(!target_.BindOriginalEffect(pair.effect_hash,pair.pass_index))
      return reject("BindOriginalEffect");
    if(!target_.BindOriginalConstants(*vr,*pr))
      return reject("BindOriginalConstants");
    if(!target_.BindVerifiedProgramPair(pair.vertex_source_sha256,*vs,
                                        pair.pixel_source_sha256,*ps))
      return reject("BindVerifiedProgramPair");
    if(!target_.BindOriginalSamplers(pair.original_samplers))
      return reject("BindOriginalSamplers");
    if(!target_.DrawIndexed(draw))
      return reject("DrawIndexed",target_.LastOriginalDrawFailure());
    RecordPrefix();
    return true;
  }
  bool ResolveScene(native::Size size) override {
    if(position_!=draws_.size())
      throw std::logic_error("Incomplete source shader-paired Draw sequence");
    if(source_) {
      const auto& events=source_->commands;
      while(cursor_+1<events.size()) {
        const auto& event=events[cursor_++];
        if(event.draw_ordinal!=UINT32_MAX ||
           !target_.ReplayOriginalXdkCommand(event))
          return false;
        RecordNonDraw(event);
      }
      if(cursor_+1!=events.size() ||
         events[cursor_].kind!=xdk::CommandKind::Present)
        return false;
    }
    if(!target_.ResolveScene(size))return false;
    terminal_copy_pending_=false;
    RecordPrefix();
    return true;
  }
  bool Composite(native::Rect rect,native::Size size) override {
    if(position_!=draws_.size())
      throw std::logic_error("Incomplete source shader-paired Draw sequence");
    if(source_) {
      // The terminal Present is part of the original source chronology.
      // Never expose the host frame before its source command succeeds.
      if(cursor_>=source_->commands.size() ||
         cursor_+1!=source_->commands.size())
        return false;
      const auto& terminal=source_->commands[cursor_];
      if(terminal.kind!=xdk::CommandKind::Present ||
         terminal.draw_ordinal!=UINT32_MAX ||
         !target_.ReplayOriginalXdkCommand(terminal))
        return false;
      ++cursor_;
    }
    if(!target_.Composite(rect,size))return false;
    RecordPrefix();
    return true;
  }
 private:
  void RecordPrefix() {if(source_ && !terminal_copy_pending_)progress_.Record(cursor_);}
  void RecordNonDraw(const xdk::RawCommand& event) {
    if(event.kind==xdk::CommandKind::Resolve && source_ &&
       event.gpr[3]==source_->commands.back().gpr[1])terminal_copy_pending_=true;
    RecordPrefix();
  }
  bool ReplayBeforeDraw(const native::IndexedDraw& draw) {
    if(!source_)return true;
    const auto& events=source_->commands;
    while(cursor_<events.size()) {
      const auto& event=events[cursor_++];
      if(event.draw_ordinal!=UINT32_MAX) {
        return event.draw_ordinal==position_ &&
               draw.source_frame==source_->sequence &&
               draw.source_ordinal==event.draw_ordinal &&
               position_<source_->calls.size();
      }
      // The actual XDK render-target/clear/resolve commands cannot vanish
      // when the original Draw list is converted to host indexed geometry.
      if(event.kind==xdk::CommandKind::Present ||
         !target_.ReplayOriginalXdkCommand(event))
        return false;
      RecordNonDraw(event);
    }
    return false;
  }
  std::span<const BoundIndexedDraw> draws_;
  const ShaderBank& bank_;
  const ReflectionBank& reflection_;
  ShaderBindingBackend& target_;
  const xdk::Frame* source_=nullptr;
  bool* scene_begin_attempted_=nullptr;
  bool target_begin_attempted_=false,terminal_copy_pending_=false;
  NativeReplayProgress progress_;
  size_t position_=0,cursor_=0,preflight_end_=0;
};}

std::optional<OriginalDrawVsMatrices> ExtractOriginalDrawVsMatrices(
    const ReflectedShader& vertex,const native::IndexedDraw& draw) noexcept {
  if(vertex.stage!=Stage::Vertex || !draw.guest_vs_matrices)
    return std::nullopt;
  const auto& source=*draw.guest_vs_matrices;
  if(draw.source_frame && (!source.original_guest_device ||
                            !source.original_vs_guest_object))
    return std::nullopt;
  OriginalDrawVsMatrices result{};
  auto extract=[&](RegisterSpan span,
                   std::optional<xdk::MatrixRegisters>& target) noexcept {
    if(!span.Present())return true;
    target=xdk::ReadOriginalMatrix(source,span.index,span.count);
    return target.has_value();
  };
  if(!extract(vertex.view_projection,result.view_projection) ||
     !extract(vertex.world,result.world) ||
     !extract(vertex.previous_world,result.previous_world) ||
     !extract(vertex.sky_view_projection,result.sky_view_projection))
    return std::nullopt;
  return result;
}
bool ValidateCapturedOriginalShaderRegisters(
    const ReflectedShader& vertex,const native::IndexedDraw& draw) noexcept {
  if(vertex.stage!=Stage::Vertex || !draw.guest_vs_matrices ||
     !draw.guest_shader_constants)return false;
  const auto& actual=*draw.guest_shader_constants;
  const auto& original=*draw.guest_vs_matrices;
  for(const auto span:{vertex.view_projection,vertex.world,
                       vertex.previous_world,vertex.sky_view_projection}) {
    if(!span.Present())continue;
    const auto source=xdk::ReadOriginalMatrix(original,span.index,span.count);
    if(!source)return false;
    for(uint32_t r=0;r<span.count;++r) {
      const auto full=xdk::ReadOriginalShaderFloat4(
          actual,xdk::OriginalShaderStage::Vertex,span.index+r);
      if(!full)return false;
      for(uint32_t k=0;k<4;++k)
        if(std::bit_cast<uint32_t>((*full)[k]) !=
           std::bit_cast<uint32_t>(source->values[r*4+k]))
          return false;
    }
  }
  return true;
}
namespace {
std::vector<native::IndexedDraw> ValidateAotDrawBatch(
    uint64_t source_frame,uint32_t first_ordinal,
    std::span<const xdk::RawDraw> original_draws,
    std::span<const BoundIndexedDraw> draws,
    const ShaderBank& bank,const EffectCatalog& effects,
    const ReflectionBank& reflection) {
  if (effects.EffectCount() == 0 ||
      effects.ShaderCount() != bank.expected())
    throw std::logic_error("Original EoR effect catalog/shader bank mismatch");
  if (reflection.size() != bank.expected())
    throw std::logic_error("Original EoR VS/PS constant reflection is incomplete");
  // A valid original scene may use a subset of the 5194 shader sources.
  // Every actual Draw shader is checked below BEFORE any GPU BeginScene.
  if (!bank.size())
    throw std::logic_error("No compiled original EoR shader program available");
  if(source_frame) {
    if(original_draws.size()!=draws.size() ||
       draws.size()>uint64_t(UINT32_MAX)-first_ordinal)
      throw std::invalid_argument("Incomplete or overflowing original Draw segment");
  } else if(draws.empty() || first_ordinal || !original_draws.empty()) {
    throw std::logic_error("No original EoR material Draw submissions or Clear-only timeline");
  }
  // All program identities must resolve BEFORE beginning an irreversible GPU
  // render pass. No placeholder shaders or compatibility GPU fallback.
  std::vector<native::IndexedDraw> commands;
  commands.reserve(draws.size());
  // Reuse the immutable shader-bank reflection across Presents. The
  // per-frame map only retains references to each distinct source module.
  std::map<Digest,std::shared_ptr<const std::vector<SpirvImageResource>>> vsImageCache,psImageCache;
  uint32_t expected_draw_ordinal=first_ordinal;
  for (const auto& value : draws) {
    // A real PPC frame is an ordered sequence, not a bag of verified Draws.
    // Shuffling, truncating the leading Draws, or mixing live and offline
    // submissions can replace surfaces using the wrong per-instance state.
    if(source_frame) {
      if(value.draw.source_frame!=source_frame ||
         value.draw.source_ordinal!=expected_draw_ordinal)
        throw std::invalid_argument("Captured Xbox source Draw order/frame mismatch");
      ++expected_draw_ordinal;
    } else if(value.draw.source_frame || value.draw.source_ordinal!=UINT32_MAX) {
      throw std::invalid_argument("Live original EoR Draw requires exact XDK frame timeline");
    }
    if (!value.original_model_hash ||
        value.original_surface_ordinal == UINT32_MAX)
      throw std::invalid_argument("Original EoR Draw has no model/surface owner");
    if(value.draw.original_vertex_only) {
      const auto* vs=bank.Find(value.vertex_source_sha256,Stage::Vertex);
      const auto* vr=reflection.Find(value.vertex_source_sha256,Stage::Vertex);
      if(!source_frame || !vs || !vr ||
         value.effect_hash || value.pass_index!=0 || value.draw.pixel_shader ||
         value.pixel_source_sha256!=Digest{} ||
         !ExtractOriginalDrawVsMatrices(*vr,value.draw) ||
         !ValidateCapturedOriginalShaderRegisters(*vr,value.draw))
        throw std::invalid_argument("Incomplete source vertex-only Draw");
      auto found=vsImageCache.find(value.vertex_source_sha256);
      if(found==vsImageCache.end())
        found=vsImageCache.emplace(value.vertex_source_sha256,
            bank.Images(value.vertex_source_sha256,Stage::Vertex)).first;
      gpu::ValidateOriginalEorSamplers(value.original_samplers);
      const auto& images=*found->second;
      if(images.size()!=value.original_samplers.size())
        throw std::invalid_argument("Vertex-only depth Draw has unbound source images");
      for(const auto& sampler:value.original_samplers) {
        if(!gpu::IsOriginalVertexOnlySampler(sampler) ||
           sampler.original_model_hash!=value.original_model_hash ||
           sampler.original_surface_ordinal!=value.original_surface_ordinal ||
           std::count_if(images.begin(),images.end(),[&](const auto& image) {
             return image.exact_variable_name==sampler.exact_shader_variable_name &&
                    image.spirv_dim==1u && !image.image_arrayed && !image.image_multisampled;
           })!=1)
          throw std::invalid_argument("Vertex-only Draw has mismatched original VS image");
      }
      commands.push_back(value.draw);
      continue;
    }
    gpu::ValidateOriginalEorSamplers(value.original_samplers);
    // Fail closed for ORIGINAL sampled images that have no resident material
    // ownership. The shader's Vulkan resource name is not its Xenos register.
    for (const auto stage : {Stage::Vertex,Stage::Pixel}) {
      const auto* program=bank.Find(
          stage==Stage::Vertex ? value.vertex_source_sha256 :
                                 value.pixel_source_sha256,stage);
      if(!program)
        throw std::logic_error("Original source shader stage unavailable");
      const auto& key=stage==Stage::Vertex ? value.vertex_source_sha256 :
                                              value.pixel_source_sha256;
      auto& cache=stage==Stage::Vertex ? vsImageCache : psImageCache;
      auto found=cache.find(key);
      if(found==cache.end())
        found=cache.emplace(key,bank.Images(key,stage)).first;
      const auto& images=*found->second;
      for(const auto& image:images) {
        size_t matches=0;
        const auto fixed=DecodeFixedAotImageSlot(image.exact_variable_name);
        for(const auto& slot:value.original_samplers)
          if(slot.exact_shader_variable_name==image.exact_variable_name &&
             (!fixed || slot.original_fetch_register==fixed->slot) &&
             slot.stage==(stage==Stage::Vertex ?
                   gpu::OriginalSamplerStage::Vertex :
                   gpu::OriginalSamplerStage::Pixel))
            ++matches;
        if(matches!=1)
          throw std::invalid_argument("Original material lacks exact sampled SPIR-V shader resource");
      }
      for(const auto& slot:value.original_samplers) {
        if(slot.stage!=(stage==Stage::Vertex ? gpu::OriginalSamplerStage::Vertex :
                                               gpu::OriginalSamplerStage::Pixel))continue;
        bool exists=false;
        for(const auto& image:images)
          if(image.exact_variable_name==slot.exact_shader_variable_name)
            exists=true;
        if(!exists)
          throw std::invalid_argument("Unmatched original material shader sampler name/stage");
      }
    }
    for (const auto& sampler : value.original_samplers) {
      if (sampler.original_runtime_material!=value.original_runtime_draw ||
          sampler.original_model_hash != value.original_model_hash ||
          sampler.original_surface_ordinal != value.original_surface_ordinal ||
          sampler.original_effect_hash != value.effect_hash ||
          sampler.original_pass_index != value.pass_index)
        throw std::invalid_argument("Original shader sampler belongs to a different Draw pass");
    }
    if (!value.effect_hash ||
        !effects.HasPair(value.effect_hash, value.pass_index,
                         value.vertex_source_sha256, value.pixel_source_sha256))
      throw std::logic_error("Shader programs do not belong to EoR material effect");
    const auto* vs_reflection=reflection.Find(value.vertex_source_sha256,
                                               Stage::Vertex);
    const auto* ps_reflection=reflection.Find(value.pixel_source_sha256,
                                               Stage::Pixel);
    if (!vs_reflection || !ps_reflection)
      throw std::logic_error("Original shader constant register layout unavailable");
    // A genuine captured PPC Draw has its own WORLD/ViewProj matrices.
    // Reject the whole batch BEFORE touching the GPU if any original
    // required register is missing or non-finite; never use the previous
    // model's constants or fabricate a 4th World row.
    if(value.draw.source_frame &&
       (!ExtractOriginalDrawVsMatrices(*vs_reflection,value.draw) ||
        !ValidateCapturedOriginalShaderRegisters(*vs_reflection,value.draw)))
      throw std::invalid_argument(
          "Captured Xbox USA Draw has mismatched/missing full VS/PS source constants");
    if (!bank.Find(value.vertex_source_sha256, Stage::Vertex) ||
        !bank.Find(value.pixel_source_sha256, Stage::Pixel))
      throw std::logic_error("Uncompiled Xenos shader pair in native EoR draw");
    commands.push_back(value.draw);
  }
  if(source_frame) {
    // One-to-one SAME USA call provenance, including nonindexed geometry
    // linearization, runtime material ownership and exact sampler bindings.
    for(size_t i=0;i<draws.size();++i)
      if(!MatchesOriginalXdkDraw(original_draws[i],draws[i]))
        throw std::invalid_argument(
            "Native indexed EoR Draw disagrees with the original USA XDK call");
  }
  return commands;
}
} // namespace
std::vector<native::IndexedDraw> ValidateOriginalAotDrawSegment(
    uint64_t source_frame,uint32_t first_ordinal,
    std::span<const xdk::RawDraw> original_draws,
    std::span<const BoundIndexedDraw> draws,
    const ShaderBank& bank,const EffectCatalog& effects,
    const ReflectionBank& reflection) {
  if(!source_frame)throw std::invalid_argument("Missing original Draw segment frame");
  return ValidateAotDrawBatch(source_frame,first_ordinal,original_draws,draws,bank,effects,reflection);
}
OriginalOpenAotRecorder::OriginalOpenAotRecorder(native::FrameGeometry frame,uint64_t sequence,
    uint32_t device,uint32_t front,std::shared_ptr<const uint8_t> epoch,
    const ShaderBank& bank,const EffectCatalog& effects,const ReflectionBank& reflection,
    ShaderBindingBackend& backend,bool* attempted,NativeReplayProgress progress)
    :frame_(frame),sequence_(sequence),device_(device),front_(front),epoch_(std::move(epoch)),
     bank_(bank),effects_(effects),reflection_(reflection),backend_(backend),
     attempted_(attempted),progress_(progress) {
  if(attempted_)*attempted_=false;
  native::ValidateNativeSceneGeometry(frame_);
  if(!sequence_ || !device_ || !epoch_)
    throw std::invalid_argument("Missing immutable original source epoch");
}
OriginalOpenAotRecorder::~OriginalOpenAotRecorder() noexcept {Abort();}
void OriginalOpenAotRecorder::Abort() noexcept {
  if(finished_ || failed_)return;
  failed_=true;
  if(begun_)backend_.AbortScene();
}
void OriginalOpenAotRecorder::CheckEpoch(const xdk::Frame& source) const {
  if(finished_ || failed_ || source.sequence!=sequence_ ||
     source.native_prefix_epoch!=epoch_ || source.dropped || source.dropped_commands ||
     source.commands.size()>xdk::FrameCapture::kMaxCommands ||
     source.calls.size()>xdk::FrameCapture::kMaxDraws ||
     source.commands.size()<=commands_ || source.calls.size()<draws_)
    throw std::invalid_argument("Noncontiguous immutable original source epoch");
}
void OriginalOpenAotRecorder::Append(const xdk::Frame& prefix,
    std::span<const BoundIndexedDraw> new_draws) {
  try {
    CheckEpoch(prefix);
    if(!xdk::ValidateOriginalOpenCommandTimeline(prefix) ||
       prefix.calls.size()-draws_!=new_draws.size())
      throw std::invalid_argument("Invalid original open Draw range");
    const auto checked=ValidateOriginalAotDrawSegment(sequence_,static_cast<uint32_t>(draws_),
        std::span<const xdk::RawDraw>(prefix.calls).subspan(draws_),new_draws,
        bank_,effects_,reflection_);
    native::ValidateNativeIndexedDraws(checked);
    const auto events=std::span<const xdk::RawCommand>(prefix.commands).subspan(commands_);
    for(const auto& event:events) {
      if(event.gpr[0]!=device_ ||
         (event.kind==xdk::CommandKind::Resolve &&
          (front_ ? event.gpr[3]==front_ :
            (event.gpr[1]!=4u && !backend_.CanReplayVerifiedOpenColorResolve(event)))) ||
         (event.draw_ordinal==UINT32_MAX && !backend_.CanReplayOriginalXdkCommand(event)))
        throw std::invalid_argument("Unsupported open source command or undecided terminal copy");
    }
    if(!begun_) {
      const bool admitted=new_draws.empty() ?
          backend_.PreflightOriginalOpenClearPrefix(prefix) :
          backend_.PreflightOriginalScene(new_draws);
      if(!admitted)throw std::runtime_error("Initial native source preflight failed");
      begun_=true;
      if(attempted_)*attempted_=true;
      if(!backend_.BeginScene(frame_.world,frame_.samples))
        throw std::runtime_error("Native source BeginScene failed");
    } else if(!new_draws.empty() && !backend_.AppendOriginalScenePreflight(
          sequence_,static_cast<uint32_t>(draws_),new_draws))
      throw std::runtime_error("Native source continuation preflight failed");
    // Reuse the SAME verified Draw/shader binding implementation as ordinary
    // replay, but give it only this already preflighted batch. The open
    // recorder, not the legacy full-frame adapter, owns command chronology.
    ForwardingBackend batch(new_draws,bank_,reflection_,backend_,nullptr,nullptr,{},true);
    size_t local=0;
    for(const auto& event:events) {
      if(event.draw_ordinal!=UINT32_MAX) {
        if(event.draw_ordinal!=draws_ || local>=checked.size() ||
           !batch.DrawIndexed(checked[local]))
          throw std::runtime_error("Native open source Draw failed");
        ++local;++draws_;
      } else if(!backend_.ReplayOriginalXdkCommand(event))
        throw std::runtime_error("Native open source state command failed");
      progress_.Record(++commands_);
    }
    if(local!=checked.size())throw std::logic_error("Incomplete native open Draw batch");
  } catch(...) {Abort();throw;}
}
void OriginalOpenAotRecorder::Finish(const xdk::Frame& complete) {
  try {
    CheckEpoch(complete);
    if(!begun_ || complete.calls.size()!=draws_ ||
       !xdk::ValidateOriginalCommandTimeline(complete) ||
       !backend_.CanReplayOriginalXdkTimeline(complete))
      throw std::invalid_argument("Unverified native terminal epoch");
    const auto tail=std::span<const xdk::RawCommand>(complete.commands).subspan(commands_);
    const auto front=tail.back().gpr[1];
    if(!front || (front_ && front!=front_) || tail.size()<2u ||
       tail.front().kind!=xdk::CommandKind::Resolve || tail.front().gpr[3]!=front)
      throw std::invalid_argument("Native source terminal Resolve not observed");
    for(size_t i=0;i<tail.size();++i) {
      const auto& event=tail[i];
      const bool selection=i && i+1u<tail.size();
      if(event.gpr[0]!=device_ || event.draw_ordinal!=UINT32_MAX ||
         (selection ? (!xdk::IsOriginalTerminalTargetSelection(event.kind,event.gpr[1]) ||
                        !backend_.CanReplayOriginalXdkTerminalSelection(event)) :
                       !backend_.CanReplayOriginalXdkCommand(event)))
        throw std::invalid_argument("Unsupported native terminal source command");
    }
    for(size_t i=0;i+1u<tail.size();++i) {
      if(!backend_.ReplayOriginalXdkCommand(tail[i]))
        throw std::runtime_error("Native terminal state failed");
      ++commands_;
    }
    if(!backend_.ResolveScene(frame_.world))throw std::runtime_error("Native terminal Resolve failed");
    progress_.Record(commands_);
    if(!backend_.ReplayOriginalXdkCommand(tail.back()) ||
       !backend_.Composite(frame_.composite,frame_.backbuffer))
      throw std::runtime_error("Native terminal Present failed");
    ++commands_;finished_=true;
    progress_.Record(commands_);
  } catch(...) {Abort();throw;}
}
void ReplayAotScene(const native::FrameGeometry& frame,
                    std::span<const BoundIndexedDraw> draws,
                    const ShaderBank& bank, const EffectCatalog& effects,
                    const ReflectionBank& reflection,
                    ShaderBindingBackend& backend,
                    const xdk::Frame* exact_original_timeline,
                    bool* scene_begin_attempted,NativeReplayProgress progress) {
  if(scene_begin_attempted)*scene_begin_attempted=false;
  // Use the same shader/geometry checks for the full-frame caller and
  // for future incremental callers. Keep all graph admission below.
  const auto commands=exact_original_timeline ?
      ValidateOriginalAotDrawSegment(exact_original_timeline->sequence,0,
          exact_original_timeline->calls,draws,bank,effects,reflection) :
      ValidateAotDrawBatch(0,0,{},draws,bank,effects,reflection);
  // The live EoR Vulkan presenter must replay the COMPLETE source
  // RT/ClearF/Resolve/Tiling/Present chronology. A backend which cannot
  // reproduce even one source command is rejected before BeginScene.
  if(exact_original_timeline) {
    const auto& source=*exact_original_timeline;
    if(!xdk::ValidateOriginalCommandTimeline(source))
      throw std::invalid_argument(
          "Incomplete original Xbox XDK command timeline for native GPU");
    if(!backend.CanReplayOriginalXdkTimeline(source))
      throw std::invalid_argument(
          "Incomplete original Xbox XDK command timeline for native GPU");
    bool terminal_resolved=false;
    const auto front=source.commands.back().gpr[1];
    for(const auto& event:source.commands) {
      if(event.draw_ordinal!=UINT32_MAX)continue;
      // Individual command admission must use the same chronological
      // distinction as the authenticated native target graph. Otherwise
      // an unused next-frame surface rejects a valid final Resolve.
      const bool selection=terminal_resolved &&
          xdk::IsOriginalTerminalTargetSelection(event.kind,event.gpr[1]);
      const bool supported=selection ?
          backend.CanReplayOriginalXdkTerminalSelection(event) :
          backend.CanReplayOriginalXdkCommand(event);
      if(!supported)
        throw std::invalid_argument(
            "Native Vulkan has no source-proven RT/Clear/Resolve/Present handler");
      if(event.kind==xdk::CommandKind::Resolve && front && event.gpr[3]==front)
        terminal_resolved=true;
    }
  }
  // Shader/texture source validation above is complete. Vulkan prepares
  // actual PSOs and validates native geometry before opening any GPU scene;
  // a driver compile failure is no longer allowed halfway through a frame.
  // The forwarding BeginScene performs PSO preparation only after the
  // native frame/Draw validation has passed, but before any target bind.
  ForwardingBackend forward(draws,bank,reflection,backend,
                            exact_original_timeline,scene_begin_attempted,progress);
  native::ReplayNativeScene(frame,commands,forward);
}
}  // namespace hulk::eor::aot
