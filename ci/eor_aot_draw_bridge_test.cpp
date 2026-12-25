#include "../native_port/src/eor_aot_draw_bridge.h"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>
#include <utility>
using namespace hulk::eor;
using namespace hulk::eor::aot;
struct Backend final:ShaderBindingBackend {
  unsigned begin=0,bind=0,effect=0,constants=0,draw=0,resolve=0,composite=0,abort=0,samplers=0,surfaces=0;
  std::vector<std::pair<uint32_t,uint32_t>> surface_history;
  bool refuse_samplers=false,refuse_preflight=false;
  bool accept_original_timeline=false,accept_clear_only=false;
  bool refuse_terminal_present=false;
  bool refuse_draw=false;
  std::string draw_failure;
  bool allow_terminal_selection=false;
  bool refuse_next_frame_target=false;
  std::vector<xdk::CommandKind> original_gpu_commands;
  std::vector<char> presentation_order;
  bool CanReplayOriginalXdkTimeline(const xdk::Frame& source) const override {
    return accept_original_timeline &&
           xdk::ValidateOriginalCommandTimeline(source);
  }
  bool CanReplayOriginalXdkCommand(const xdk::RawCommand& cmd) const override {
    return accept_original_timeline &&
        !(refuse_next_frame_target && cmd.kind==xdk::CommandKind::SetRenderTarget &&
          cmd.gpr[2]==0x8200EE00u);
  }
  bool CanReplayOriginalXdkTerminalSelection(const xdk::RawCommand& cmd) const override {
    return (allow_terminal_selection && accept_original_timeline &&
            xdk::IsOriginalTerminalTargetSelection(cmd.kind,cmd.gpr[1])) ||
        CanReplayOriginalXdkCommand(cmd);
  }
  bool ReplayOriginalXdkCommand(const xdk::RawCommand& call) override {
    if(!accept_original_timeline ||
       (refuse_terminal_present && call.kind==xdk::CommandKind::Present))
      return false;
    original_gpu_commands.push_back(call.kind);
    if(call.kind==xdk::CommandKind::Present)
      presentation_order.push_back('P');
    return true;
  }
  unsigned preflights=0,append_preflights=0;
  bool refuse_append=false;
  bool accept_open_clear=false;
  unsigned open_clear_preflights=0;
  std::vector<size_t> admitted_sizes;
  bool PreflightOriginalScene(std::span<const BoundIndexedDraw> draws) override {
    ++preflights;admitted_sizes.push_back(draws.size());
    return !refuse_preflight && !draws.empty();
  }
  bool AppendOriginalScenePreflight(uint64_t frame,uint32_t first,
      std::span<const BoundIndexedDraw> draws) override {
    ++append_preflights;admitted_sizes.push_back(draws.size());
    return !refuse_append && begin==1 && draw==first && !draws.empty() &&
        draws.front().draw.source_frame==frame &&
        draws.front().draw.source_ordinal==first;
  }
  bool PreflightOriginalOpenClearPrefix(const xdk::Frame& source) override {
    ++open_clear_preflights;
    return accept_open_clear && source.calls.empty() && !begin && !draw &&
           xdk::ValidateOriginalOpenCommandTimeline(source);
  }
  bool PreflightOriginalClearOnlyScene(const xdk::Frame& source) override {
    ++preflights;
    return accept_clear_only && !refuse_preflight && source.calls.empty() &&
           CanReplayOriginalXdkTimeline(source);
  }
  Digest received_vs{},received_ps{};
  unsigned verified_program_pairs=0,verified_vertex_only_programs=0;
  bool BindOriginalRuntimeSurface(uint32_t model,uint32_t ordinal) override {
    return BindOriginalSurface(model,ordinal);
  }
  bool BindOriginalVertexOnlyProgram(const Digest& vs_id,const Blob& vs,
                                    const ReflectedShader& reflected) override {
    assert(vs.stage==Stage::Vertex && reflected.stage==Stage::Vertex);
    received_vs=vs_id;++verified_vertex_only_programs;return true;
  }
  bool BindVerifiedProgramPair(const Digest& vs_id,const Blob& vs,
                               const Digest& ps_id,const Blob& ps) override {
    assert(vs.stage==Stage::Vertex && ps.stage==Stage::Pixel);
    received_vs=vs_id;received_ps=ps_id;
    ++verified_program_pairs;
    return ShaderBindingBackend::BindVerifiedProgramPair(vs_id,vs,ps_id,ps);
  }
  bool BeginScene(native::Size size,uint32_t) override {
    assert(size.width==2560 && size.height==1600); ++begin;return true;}
  bool BindOriginalSurface(uint32_t model,uint32_t ordinal) override {
    ++surfaces;surface_history.emplace_back(model,ordinal);
    return model!=0 && ordinal!=UINT32_MAX;
  }
  bool BindOriginalEffect(uint32_t hash, uint32_t pass) override {
    assert(hash == 0x123u && pass == 0u); ++effect; return true;
  }
  bool BindOriginalConstants(const ReflectedShader& vs,
                             const ReflectedShader& ps) override {
    assert(vs.stage==Stage::Vertex && ps.stage==Stage::Pixel);
    assert(vs.view_projection.index==11 && vs.view_projection.count==4);
    assert(!ps.view_projection.Present());
    ++constants;return true;
  }
  bool BindOriginalSamplers(std::span<const gpu::VerifiedEorSampler> slots) override {
    ++samplers;
    for(const auto& slot:slots)
      assert(slot.original_effect_hash==0x123 && slot.original_pass_index==0);
    return !refuse_samplers || slots.empty();
  }
  bool BindOfflineShaders(std::span<const uint32_t> vs,
                          std::span<const uint32_t> ps) override {
    assert(vs[0]==0x07230203 && ps[0]==0x07230203);++bind;return true;}
  void AbortScene() noexcept override {++abort;}
  bool DrawIndexed(const native::IndexedDraw&) override {++draw;return !refuse_draw;}
  const char* LastOriginalDrawFailure() const noexcept override {
    return draw_failure.empty()?nullptr:draw_failure.c_str();
  }
  bool ResolveScene(native::Size size) override {assert(size.width==2560);++resolve;return true;}
  bool Composite(native::Rect r,native::Size) override {
    assert(r.height==1600);
    presentation_order.push_back('C');
    ++composite;return true;
  }
};
void I32(std::vector<uint8_t>& b,uint32_t v){for(unsigned i=0;i<4;++i)b.push_back(uint8_t(v>>(8*i)));}
void Add(std::vector<uint8_t>& b,uint8_t digest,uint32_t stage,bool sampled=false) {
  for(unsigned i=0;i<32;++i)b.push_back(digest);
  std::vector<uint32_t> words{
      0x07230203u,0x10500u,0u,16u,0u,
      0x00020011u,1u,
      0x0003000eu,0u,1u,
      0x0005000fu,stage==1?0u:4u,1u,0x6e69616du,0u
  };
  if(sampled && stage==2) {
    // Original shader fixture with a *named* UniformConstant image at
    // descriptor set 0, Vulkan binding 2. Unnamed/absent slots must fail.
    const uint32_t image_resource[] = {
      0x00050005u,4u,0x69445f67u,0x73756666u,0x00000065u,
      0x00040047u,4u,33u,2u,
      0x00040047u,4u,34u,0u,
      0x00090019u,2u,5u,1u,0u,0u,0u,1u,0u,
      0x00040020u,3u,0u,2u,
      0x0004003bu,3u,4u,0u
    };
    words.insert(words.end(),std::begin(image_resource),std::end(image_resource));
  }
  I32(b,stage);I32(b,static_cast<uint32_t>(words.size()));
  for(uint32_t v:words)I32(b,v);
}
int main(){
  auto file=std::filesystem::temp_directory_path()/"hulk_native_aot_pair_test.bin";
  std::vector<uint8_t> b{'H','E','O','R','S','P','V','1'};
  I32(b,2);I32(b,2);Add(b,0x11,1);Add(b,0x22,2);
  {std::ofstream out(file,std::ios::binary);out.write(reinterpret_cast<const char*>(b.data()),b.size());}
  ShaderBank shaders;shaders.Load(file);std::filesystem::remove(file);
  auto effect_file=std::filesystem::temp_directory_path()/"hulk_aot_effect_pair.bin";
  std::vector<uint8_t> catalog{'H','E','O','R','M','A','T','2'};
  I32(catalog,1);I32(catalog,2);
  I32(catalog,0x123);I32(catalog,0); // Candidate first pass.
  for(unsigned i=0;i<32;++i)catalog.push_back(0x11);
  for(unsigned i=0;i<32;++i)catalog.push_back(0x22);
  {std::ofstream out(effect_file,std::ios::binary);
   out.write(reinterpret_cast<const char*>(catalog.data()),catalog.size());}
  EffectCatalog effects;effects.Load(effect_file);std::filesystem::remove(effect_file);
  auto reflection_file=std::filesystem::temp_directory_path()/"hulk_aot_reflection_test.bin";
  std::vector<uint8_t> reflected{'H','E','O','R','R','E','F','1'};
  I32(reflected,2);I32(reflected,1);
  for(uint8_t id:{uint8_t(0x11),uint8_t(0x22)}) {
    for(unsigned i=0;i<32;++i)reflected.push_back(id);
    I32(reflected,id==0x11?1:2);
    I32(reflected,id==0x11?11:UINT32_MAX);
    I32(reflected,id==0x11?4:0);
    for(unsigned j=0;j<3;++j){I32(reflected,UINT32_MAX);I32(reflected,0);}
  }
  {std::ofstream out(reflection_file,std::ios::binary);
   out.write(reinterpret_cast<const char*>(reflected.data()),reflected.size());}
  ReflectionBank reflection;reflection.Load(reflection_file);
  std::filesystem::remove(reflection_file);
  native::FrameGeometry geometry=native::PlanFrame({{2560,1600},{1280,720},true,true,true,4});
  BoundIndexedDraw entry{{1,2,3,4,12,0},{},{}};
  entry.vertex_source_sha256.fill(0x11);entry.pixel_source_sha256.fill(0x22);
  entry.effect_hash=0x123;
  entry.pass_index=0;
  entry.original_model_hash=0xCAFE;
  entry.original_surface_ordinal=0;
  // Verify real c11-c14 ViewProj is attached to the exact original Draw
  // before Vulkan BeginScene. The test uses synthetic BE-decoded numbers.
  native::IndexedDraw tagged=entry.draw;
  tagged.source_frame=17;tagged.source_ordinal=0;
  tagged.guest_vs_matrices=xdk::OriginalVsMatrices{};
  tagged.guest_vs_matrices->original_guest_device=0x40002880u;
  tagged.guest_vs_matrices->original_vs_guest_object=0x82001234u;
  tagged.guest_vs_matrices->finite_register_mask=(1u<<19)-1u;
  tagged.guest_vs_matrices->c7_through_c25[(11-7)*4]=2.5f;
  auto original_constants=std::make_shared<xdk::OriginalShaderRegisters>();
  for(uint32_t reg=11;reg<15;++reg)
    original_constants->finite_vertex[reg/64]|=uint64_t(1)<<(reg%64);
  original_constants->vertex[11*4]=2.5f;
  original_constants->pixel[0]=0.125f;
  original_constants->finite_pixel[0]|=1u;
  tagged.guest_shader_constants=original_constants;
  ReflectedShader view_only;
  view_only.stage=Stage::Vertex;
  view_only.view_projection={11,4};
  const auto real_matrices=ExtractOriginalDrawVsMatrices(view_only,tagged);
  assert(real_matrices && real_matrices->view_projection &&
         real_matrices->view_projection->values[0]==2.5f);
  assert(ValidateCapturedOriginalShaderRegisters(view_only,tagged));
  auto conflicting_full=std::make_shared<xdk::OriginalShaderRegisters>(
      *original_constants);
  conflicting_full->vertex[11*4]=3.5f;
  tagged.guest_shader_constants=conflicting_full;
  assert(!ValidateCapturedOriginalShaderRegisters(view_only,tagged));
  tagged.guest_shader_constants=original_constants;
  tagged.guest_vs_matrices->finite_register_mask &= ~(1u<<(11-7));
  assert(!ExtractOriginalDrawVsMatrices(view_only,tagged));
  tagged.guest_vs_matrices->finite_register_mask=(1u<<19)-1u;
  Backend target;
  std::vector<BoundIndexedDraw> draws{entry};
  bool native_scene_attempted=false;
  ReplayAotScene(geometry,draws,shaders,effects,reflection,target,
                 nullptr,&native_scene_attempted);
  assert(native_scene_attempted);
  // A captured source Draw with missing registers is rejected before any
  // live GPU render target is cleared or submitted.
  BoundIndexedDraw captured=entry;
  captured.draw=tagged;
  Backend bound;
  std::vector<BoundIndexedDraw> capturedDraws{captured};
  bool missing_timeline=false;
  try {ReplayAotScene(geometry,capturedDraws,shaders,effects,reflection,bound);}
  catch(const std::invalid_argument&) {missing_timeline=true;}
  assert(missing_timeline && bound.begin==0 && bound.draw==0);
  // Actual original RT0 -> ClearF -> indexed Draw -> Resolve -> Present
  // must be replayed in ORDER on the same backend. The previous bridge
  // silently discarded every non-Draw XDK GPU command.
  xdk::RawDraw real_call{xdk::Kind::DrawIndexedVertices,
       0x8288E318u,0x8263BF50u,{0x40002880u,4,0,0,12,0,0,0}};
  {
    auto direct=real_call;
    direct.observed_vs_matrices=xdk::OriginalVsMatrices{};
    direct.observed_vs_matrices->original_guest_device=direct.gpr[0];
    direct.captured_vertex_bindings=true;
    direct.vertex_declaration=xdk::UsaVertexDeclaration{};
    direct.observed_live_vertex_shader_header=OriginalLiveXdkShaderHeaderWitness{};
    direct.observed_live_pixel_shader_header=OriginalLiveXdkShaderHeaderWitness{};
    direct.observed_live_pixel_shader_header->pixel_sampling=OriginalPixelSamplerControls{};
    direct.observed_live_eor_effect_pass=OriginalEffectPass{0x123u,0u};
    auto constants=std::make_shared<xdk::OriginalShaderRegisters>();
    constants->fixed_graphics_state=xdk::OriginalXdkFixedGraphicsState{};
    constants->fixed_graphics_state->original_guest_device=direct.gpr[0];
    direct.observed_shader_constants=constants;
    assert(ProvesDirectXdkRuntimeBindings(direct,{},direct.gpr[0]));
    assert(!ProvesDirectXdkRuntimeBindings(direct,{},direct.gpr[0]+4));
    direct.observed_live_pixel_shader_header->pixel_sampling->sampled_slots=2u;
    assert(!ProvesDirectXdkRuntimeBindings(direct,{},direct.gpr[0]));
    direct.observed_vs_matrices->original_texture_guest_objects[1]=0x82004000u;
    constants->valid_pixel_fetch=2u;
    gpu::VerifiedEorSampler image{};
    image.original_runtime_material=true;image.original_model_hash=direct.gpr[0];
    image.original_effect_hash=0x123u;image.original_pass_index=0u;
    image.original_fetch_register=1u;image.stage=gpu::OriginalSamplerStage::Pixel;
    image.original_resolved_guest_object=0x82004000u;
    assert(ProvesDirectXdkRuntimeBindings(direct,{&image,1},direct.gpr[0]));
    image.original_texture_hash=0x1234u;
    assert(!ProvesDirectXdkRuntimeBindings(direct,{&image,1},direct.gpr[0]));
    image.original_texture_hash=0u;image.original_resolved_guest_object=0x82004004u;
    assert(!ProvesDirectXdkRuntimeBindings(direct,{&image,1},direct.gpr[0]));
  }
  xdk::RawCommand rt{xdk::CommandKind::SetRenderTarget,
       0x8287F2C0u,0x8263A000u,{0x40002880u,0,0x82001234u,0,0,0,0,0}};
  xdk::RawCommand clr{xdk::CommandKind::ClearF,
       0x82888C40u,0x8263A004u,{0x40002880u,1,0,0x82002000u,0,0,0,0}};
  clr.captured_clear=xdk::OriginalXdkClearF{};
  clr.captured_clear->flags=1;
  clr.captured_clear->has_color=true;
  clr.captured_clear->color={0.25f,0.5f,0.75f,1.f};
  xdk::RawCommand original_draw{xdk::CommandKind::DrawIndexedVertices,
       real_call.function,real_call.lr,real_call.gpr,0u};
  xdk::RawCommand resolve{xdk::CommandKind::Resolve,
       0x828897F8u,0x8263A008u,{0x40002880u,1,0,0x82003000u,0,0,0,0}};
  xdk::RawCommand present{xdk::CommandKind::Present,
       0x82880778u,0x8263A00Cu,{0x40002880u,0x82004000u,0,0,0,0,0,0}};
  xdk::Frame source_frame{};
  source_frame.sequence=17;
  source_frame.calls={real_call};
  source_frame.commands={rt,clr,original_draw,resolve,present};
  assert(xdk::ValidateOriginalCommandTimeline(source_frame));
  Backend chronological;
  chronological.accept_original_timeline=true;
  ReplayAotScene(geometry,capturedDraws,shaders,effects,reflection,
                 chronological,&source_frame);
  assert(chronological.begin==1 && chronological.draw==1 &&
         chronological.resolve==1 && chronological.composite==1 &&
         chronological.presentation_order==std::vector<char>({'P','C'}) &&
         chronological.original_gpu_commands==
             std::vector<xdk::CommandKind>({
                xdk::CommandKind::SetRenderTarget,
                xdk::CommandKind::ClearF,
                xdk::CommandKind::Resolve,
                xdk::CommandKind::Present}));
  // Replay real Clear/Resolve/Present events with zero geometry only
  // when the dedicated backend preflight accepts this immutable source.
  auto clear_source=source_frame;
  clear_source.calls.clear();
  clear_source.commands.erase(clear_source.commands.begin()+2);
  clear_source.commands[2].gpr[3]=present.gpr[1];
  auto clear_state=std::make_shared<xdk::OriginalVsMatrices>();
  clear_state->original_guest_device=clr.gpr[0];
  auto clear_fixed=std::make_shared<xdk::OriginalXdkFixedGraphicsState>();
  clear_fixed->original_guest_device=clr.gpr[0];
  clear_source.commands[1].captured_clear_targets=clear_state;
  clear_source.commands[1].captured_clear_fixed=clear_fixed;
  assert(xdk::ValidateOriginalCommandTimeline(clear_source));
  Backend clear_backend;
  clear_backend.accept_original_timeline=true;
  clear_backend.accept_clear_only=true;
  ReplayAotScene(geometry,{},shaders,effects,reflection,clear_backend,&clear_source);
  assert(clear_backend.begin==1 && clear_backend.draw==0 &&
         clear_backend.resolve==1 && clear_backend.composite==1 &&
         clear_backend.original_gpu_commands==chronological.original_gpu_commands);
  Backend clear_refused;
  clear_refused.accept_original_timeline=true;
  bool clear_blocked=false;
  try {ReplayAotScene(geometry,{},shaders,effects,reflection,clear_refused,&clear_source);}
  catch(const std::runtime_error&) {clear_blocked=true;}
  assert(clear_blocked && clear_refused.begin==0 && clear_refused.original_gpu_commands.empty());
  // The real whole-frame graph may admit a future attachment without
  // allocating it in the current native frame. The generic replay gate
  // must agree with that chronological capability, but not before Resolve.
  auto next_target=rt;next_target.gpr[2]=0x8200EE00u;
  auto terminal_selection=source_frame;
  terminal_selection.commands[3].gpr[3]=present.gpr[1];
  terminal_selection.commands.insert(terminal_selection.commands.end()-1,next_target);
  Backend terminal_ok;
  terminal_ok.accept_original_timeline=true;
  terminal_ok.refuse_next_frame_target=true;
  terminal_ok.allow_terminal_selection=true;
  ReplayAotScene(geometry,capturedDraws,shaders,effects,reflection,
                 terminal_ok,&terminal_selection);
  assert(terminal_ok.draw==1 && terminal_ok.composite==1 &&
         terminal_ok.original_gpu_commands.size()==5);
  auto early_selection=source_frame;
  early_selection.commands[3].gpr[3]=present.gpr[1];
  early_selection.commands.insert(early_selection.commands.begin()+1,next_target);
  Backend early_rejected;
  early_rejected.accept_original_timeline=true;
  early_rejected.refuse_next_frame_target=true;
  early_rejected.allow_terminal_selection=true;
  bool early_refused=false;
  try {ReplayAotScene(geometry,capturedDraws,shaders,effects,reflection,
                      early_rejected,&early_selection);}
  catch(const std::invalid_argument&) {early_refused=true;}
  assert(early_refused && early_rejected.begin==0 && early_rejected.preflights==0);
  Backend legacy_selection;
  legacy_selection.accept_original_timeline=true;
  legacy_selection.refuse_next_frame_target=true;
  bool legacy_refused=false;
  try {ReplayAotScene(geometry,capturedDraws,shaders,effects,reflection,
                      legacy_selection,&terminal_selection);}
  catch(const std::invalid_argument&) {legacy_refused=true;}
  assert(legacy_refused && legacy_selection.begin==0);
  // A host indexed Draw MUST correspond to the same original USA indexed
  // XDK call, not merely a matching ordinal or shader pair. The host mesh
  // offsets can be rebased, but index COUNT and guest device cannot.
  auto RejectSourceMismatch=[&](const xdk::Frame& candidate,
                                const std::vector<BoundIndexedDraw>& host) {
    assert(xdk::ValidateOriginalCommandTimeline(candidate));
    Backend rejected;
    rejected.accept_original_timeline=true;
    bool refused=false;
    try {ReplayAotScene(geometry,host,shaders,effects,reflection,
                        rejected,&candidate);}
    catch(const std::invalid_argument&) {refused=true;}
    assert(refused && rejected.preflights==0 && rejected.begin==0 &&
           rejected.draw==0 && rejected.original_gpu_commands.empty());
  };
  // A real null-PS depth/stencil command is not a fabricated VS/PS pair.
  // Keep it in the original order and reject a false null-stage assertion
  // before touching any backend render target.
  {
    auto depth_source=source_frame;
    auto depth_draw=captured;
    depth_draw.draw.original_vertex_only=true;
    depth_draw.draw.pixel_shader=0;
    depth_draw.draw.guest_vs_matrices->original_ps_guest_object=0;
    depth_draw.draw.guest_vs_matrices->original_depth_guest_object=0x8200D000u;
    depth_draw.effect_hash=0;depth_draw.pass_index=0;
    depth_draw.pixel_source_sha256={};
    depth_draw.original_model_hash=real_call.gpr[0];
    depth_draw.original_runtime_draw=true;
    depth_draw.original_direct_xdk_runtime=true;
    auto depth_registers=std::make_shared<xdk::OriginalShaderRegisters>(*depth_draw.draw.guest_shader_constants);
    depth_registers->fixed_graphics_state=xdk::OriginalXdkFixedGraphicsState{};
    depth_registers->fixed_graphics_state->original_guest_device=real_call.gpr[0];
    constexpr size_t depth_control_index=16u+21u+5u; // 0x2200
    depth_registers->fixed_graphics_state->original_register_values[depth_control_index]=6u;
    depth_draw.draw.guest_shader_constants=depth_registers;
    auto& original=depth_source.calls[0];
    original.observed_vs_matrices=depth_draw.draw.guest_vs_matrices;
    original.observed_shader_constants=depth_draw.draw.guest_shader_constants;
    original.observed_live_vertex_shader_header=OriginalLiveXdkShaderHeaderWitness{};
    original.original_pixel_stage=xdk::OriginalPixelStageKind::VertexOnlyDepthStencil;
    Backend depth_backend;depth_backend.accept_original_timeline=true;
    ReplayAotScene(geometry,std::span<const BoundIndexedDraw>(&depth_draw,1),
                   shaders,effects,reflection,depth_backend,&depth_source);
    assert(depth_backend.verified_vertex_only_programs==1 &&
           depth_backend.verified_program_pairs==0 && depth_backend.draw==1 &&
           depth_backend.composite==1);
    // Verify ownership of a source-proven VS-only sampled image separately
    // from the synthetic untextured shader used by this replay fixture.
    auto sampled=original;
    auto regs=std::make_shared<xdk::OriginalShaderRegisters>(*original.observed_shader_constants);
    sampled.observed_shader_constants=regs;
    sampled.observed_live_vertex_shader_header->vertex_sampling=OriginalVertexSamplerControls{};
    sampled.observed_live_vertex_shader_header->vertex_sampling->source=depth_draw.vertex_source_sha256;
    sampled.observed_live_vertex_shader_header->vertex_sampling->sampled_slots=1u;
    regs->valid_vertex_fetch=1u;
    sampled.observed_vs_matrices->original_vertex_texture_guest_objects[0]=0x82004000u;
    gpu::VerifiedEorSampler depth_image{};
    depth_image.original_runtime_material=true;depth_image.original_model_hash=sampled.gpr[0];
    depth_image.original_surface_ordinal=0;depth_image.original_pass_index=0;
    depth_image.original_fetch_register=0;depth_image.stage=gpu::OriginalSamplerStage::Vertex;
    depth_image.exact_shader_variable_name="HulkTexture2D_s0";
    depth_image.original_resolved_guest_object=0x82004000u;
    depth_image.original_material_ownership_verified=true;
    depth_image.original_shader_fetch_slot_verified=true;
    depth_image.original_texture_format_and_mips_verified=true;
    assert(ProvesOriginalVertexOnlyTextureBindings(sampled,{&depth_image,1},sampled.gpr[0],
        0,depth_draw.vertex_source_sha256));
    assert(!ProvesOriginalVertexOnlyTextureBindings(sampled,{},sampled.gpr[0],
        0,depth_draw.vertex_source_sha256));
    depth_image.original_surface_ordinal=1;
    assert(!ProvesOriginalVertexOnlyTextureBindings(sampled,{&depth_image,1},sampled.gpr[0],
        0,depth_draw.vertex_source_sha256));
    depth_image.original_surface_ordinal=0;depth_image.original_resolved_guest_object+=4;
    assert(!ProvesOriginalVertexOnlyTextureBindings(sampled,{&depth_image,1},sampled.gpr[0],
        0,depth_draw.vertex_source_sha256));
    auto no_color_source=depth_source;
    auto no_color_draw=depth_draw;
    auto no_color_regs=std::make_shared<xdk::OriginalShaderRegisters>(*depth_registers);
    no_color_regs->fixed_graphics_state->original_register_values[depth_control_index]=0u;
    no_color_draw.draw.guest_shader_constants=no_color_regs;
    no_color_draw.draw.guest_vs_matrices->original_depth_guest_object=0;
    auto& no_color=no_color_source.calls[0];
    no_color.original_pixel_stage=xdk::OriginalPixelStageKind::VertexOnlyNoColor;
    no_color.observed_shader_constants=no_color_regs;
    no_color.observed_vs_matrices=no_color_draw.draw.guest_vs_matrices;
    assert(xdk::MatchesOriginalVertexOnlyFixedState(no_color));
    Backend no_color_backend;no_color_backend.accept_original_timeline=true;
    ReplayAotScene(geometry,std::span<const BoundIndexedDraw>(&no_color_draw,1),
                   shaders,effects,reflection,no_color_backend,&no_color_source);
    assert(no_color_backend.verified_vertex_only_programs==1 &&
           no_color_backend.draw==1 && no_color_backend.composite==1);
    no_color_regs->fixed_graphics_state->original_register_values[16u+4u]=1u;
    RejectSourceMismatch(no_color_source,{no_color_draw});
    no_color_regs->fixed_graphics_state->original_register_values[16u+4u]=0u;
    no_color_regs->fixed_graphics_state->original_register_values[depth_control_index]=2u;
    RejectSourceMismatch(no_color_source,{no_color_draw});
    original.original_pixel_stage=xdk::OriginalPixelStageKind::Unknown;
    RejectSourceMismatch(depth_source,{depth_draw});
    original.original_pixel_stage=xdk::OriginalPixelStageKind::VertexOnlyDepthStencil;
    auto false_pair=depth_draw;
    false_pair.pixel_source_sha256.fill(0x22);
    RejectSourceMismatch(depth_source,{false_pair});
  }
  auto wrong_count=source_frame;
  wrong_count.calls[0].gpr[4]=9;
  wrong_count.commands[2].gpr=wrong_count.calls[0].gpr;
  RejectSourceMismatch(wrong_count,capturedDraws);
  auto wrong_device=source_frame;
  wrong_device.calls[0].gpr[0]=0x40002884u;
  wrong_device.commands[2].gpr=wrong_device.calls[0].gpr;
  RejectSourceMismatch(wrong_device,capturedDraws);
  auto wrong_kind=source_frame;
  wrong_kind.calls[0].kind=xdk::Kind::DrawVertices;
  wrong_kind.calls[0].function=0x8288DF30u;
  wrong_kind.calls[0].gpr[2]=0; // DrawVertices first vertex
  wrong_kind.calls[0].gpr[3]=12; // DrawVertices vertex count
  wrong_kind.calls[0].gpr[4]=0; // no indexed count
  wrong_kind.commands[2].kind=xdk::CommandKind::DrawVertices;
  wrong_kind.commands[2].function=wrong_kind.calls[0].function;
  wrong_kind.commands[2].gpr=wrong_kind.calls[0].gpr;
  RejectSourceMismatch(wrong_kind,capturedDraws);
  // Upstream verified DrawVertices->sequential host index conversion is
  // the ONLY permitted non-indexed-to-indexed submission. Preserve the
  // existing mixed-primitive Vulkan path rather than dropping real objects.
  auto linearized=capturedDraws;
  linearized[0].source_nonindexed_linearization_verified=true;
  Backend converted;
  converted.accept_original_timeline=true;
  ReplayAotScene(geometry,linearized,shaders,effects,reflection,
                 converted,&wrong_kind);
  assert(converted.begin==1 && converted.draw==1 &&
         converted.composite==1);
  RejectSourceMismatch(source_frame,linearized); // wrong source method
  auto wrong_host_count=capturedDraws;
  wrong_host_count[0].draw.index_count=9;
  RejectSourceMismatch(source_frame,wrong_host_count);
  // A rejected source Present must abort the scene without presenting
  // the host swapchain, even after a successful Draw and Resolve.
  Backend terminal_rejected;
  terminal_rejected.accept_original_timeline=true;
  terminal_rejected.refuse_terminal_present=true;
  bool terminal_failed=false;
  try {ReplayAotScene(geometry,capturedDraws,shaders,effects,reflection,
                      terminal_rejected,&source_frame);}
  catch(const std::runtime_error&) {terminal_failed=true;}
  assert(terminal_failed && terminal_rejected.draw==1 &&
         terminal_rejected.resolve==1 && terminal_rejected.composite==0 &&
         terminal_rejected.abort==1);

  Backend cannot_present;
  bool rejected_original=false;
  try{ReplayAotScene(geometry,capturedDraws,shaders,effects,reflection,
                     cannot_present,&source_frame);}
  catch(const std::invalid_argument&){rejected_original=true;}
  assert(rejected_original && cannot_present.begin==0 &&
         cannot_present.preflights==0);
  auto missing_original_clear=source_frame;
  missing_original_clear.commands[1].captured_clear.reset();
  Backend invalid_original;
  invalid_original.accept_original_timeline=true;
  rejected_original=false;
  try{ReplayAotScene(geometry,capturedDraws,shaders,effects,reflection,
                     invalid_original,&missing_original_clear);}
  catch(const std::invalid_argument&){rejected_original=true;}
  assert(rejected_original && invalid_original.begin==0);
  auto wrong_full=captured;
  auto corrupted=std::make_shared<xdk::OriginalShaderRegisters>(
      *original_constants);
  corrupted->vertex[11*4]=1.f;
  wrong_full.draw.guest_shader_constants=corrupted;
  Backend conflicting;
  conflicting.accept_original_timeline=true;
  bool mismatch_refused=false;
  try{ReplayAotScene(geometry,std::span<const BoundIndexedDraw>(&wrong_full,1),
                     shaders,effects,reflection,conflicting,&source_frame);}
  catch(const std::invalid_argument&){mismatch_refused=true;}
  assert(mismatch_refused && conflicting.begin==0 && conflicting.draw==0);
  // The source frame is an ordered original PPC command stream: two
  // legitimate draws numbered 0,1 succeed, but reverse order, gaps,
  // missing leading draw and mixing offline/captured streams cannot begin.
  BoundIndexedDraw another=captured;
  another.draw.source_ordinal=1;
  std::vector<BoundIndexedDraw> ordered{captured,another};
  auto orderedSource=source_frame;
  orderedSource.calls.push_back(real_call);
  auto secondDrawCommand=original_draw;
  secondDrawCommand.draw_ordinal=1;
  orderedSource.commands.insert(orderedSource.commands.begin()+3,secondDrawCommand);
  assert(xdk::ValidateOriginalCommandTimeline(orderedSource));
  Backend orderedBackend;
  orderedBackend.accept_original_timeline=true;
  ReplayAotScene(geometry,ordered,shaders,effects,reflection,orderedBackend,&orderedSource);
  assert(orderedBackend.begin==1 && orderedBackend.draw==2);
  assert(orderedBackend.preflights==1 && orderedBackend.append_preflights==0);
  NativeReplayProgress split_progress{};split_progress.first_preflight_draws=1;
  Backend split_backend;split_backend.accept_original_timeline=true;
  ReplayAotScene(geometry,ordered,shaders,effects,reflection,split_backend,&orderedSource,
      nullptr,split_progress);
  assert(split_backend.preflights==1 && split_backend.append_preflights==1 &&
         split_backend.begin==1 && split_backend.draw==2 && split_backend.resolve==1 &&
         split_backend.composite==1 && split_backend.abort==0 &&
         (split_backend.admitted_sizes==std::vector<size_t>{1u,1u}) &&
         split_backend.original_gpu_commands==orderedBackend.original_gpu_commands);
  Backend bad_continuation;bad_continuation.accept_original_timeline=true;
  bad_continuation.refuse_append=true;
  bool refused_continuation=false;
  try {ReplayAotScene(geometry,ordered,shaders,effects,reflection,bad_continuation,
          &orderedSource,nullptr,split_progress);}
  catch(const std::runtime_error&) {refused_continuation=true;}
  assert(refused_continuation && bad_continuation.begin==1 && bad_continuation.draw==1 &&
         bad_continuation.append_preflights==1 && bad_continuation.abort==1 &&
         !bad_continuation.resolve && !bad_continuation.composite);
  // Future Draw preflight must wait until the initial Clear records.
  Backend clear_first;clear_first.accept_original_timeline=true;
  clear_first.accept_open_clear=true;
  NativeReplayProgress clear_progress{};clear_progress.initial_clear_prefix=2;
  ReplayAotScene(geometry,ordered,shaders,effects,reflection,clear_first,
      &orderedSource,nullptr,clear_progress);
  assert(clear_first.open_clear_preflights==1 && clear_first.preflights==0 &&
         clear_first.append_preflights==1 && clear_first.begin==1 &&
         clear_first.draw==2 && clear_first.composite==1 && !clear_first.abort &&
         clear_first.original_gpu_commands==orderedBackend.original_gpu_commands);
  Backend bad_initial;bad_initial.accept_original_timeline=true;
  bool refused_initial=false;
  try {ReplayAotScene(geometry,ordered,shaders,effects,reflection,bad_initial,
      &orderedSource,nullptr,clear_progress);}
  catch(const std::runtime_error&) {refused_initial=true;}
  assert(refused_initial && bad_initial.open_clear_preflights==1 &&
         !bad_initial.begin && !bad_initial.draw && !bad_initial.abort);
  clear_progress.initial_clear_prefix=3; // includes the first Draw
  Backend invalid_prefix;invalid_prefix.accept_original_timeline=true;
  invalid_prefix.accept_open_clear=true;
  bool refused_prefix=false;
  try {ReplayAotScene(geometry,ordered,shaders,effects,reflection,invalid_prefix,
      &orderedSource,nullptr,clear_progress);}
  catch(const std::invalid_argument&) {refused_prefix=true;}
  assert(refused_prefix && !invalid_prefix.open_clear_preflights && !invalid_prefix.begin);
  // Independent source prefixes can issue Draws without access to a
  // completed timeline, while final Resolve and Present are separate.
  {
    auto complete=orderedSource;
    complete.native_prefix_epoch=std::make_shared<const uint8_t>(uint8_t{0});
    complete.commands[4].gpr[3]=present.gpr[1];
    xdk::Frame prefix{};prefix.sequence=complete.sequence;
    prefix.native_prefix_epoch=complete.native_prefix_epoch;
    prefix.commands.assign(complete.commands.begin(),complete.commands.begin()+2);
    Backend streamed;streamed.accept_original_timeline=true;streamed.accept_open_clear=true;
    std::vector<size_t> recorded;
    NativeReplayProgress progress{&recorded,[](void* p,size_t n){
      static_cast<std::vector<size_t>*>(p)->push_back(n);
    }};
    OriginalOpenAotRecorder session(geometry,complete.sequence,real_call.gpr[0],0,
        complete.native_prefix_epoch,shaders,effects,reflection,streamed,nullptr,progress);
    session.Append(prefix,{});
    assert(streamed.begin==1 && !streamed.draw && !streamed.resolve && !streamed.composite);
    prefix.commands.push_back(complete.commands[2]);prefix.calls.push_back(complete.calls[0]);
    session.Append(prefix,std::span<const BoundIndexedDraw>(ordered).first(1));
    assert(streamed.draw==1 && !streamed.composite && recorded.size()==3);
    prefix.commands.push_back(complete.commands[3]);prefix.calls.push_back(complete.calls[1]);
    session.Append(prefix,std::span<const BoundIndexedDraw>(ordered).subspan(1));
    assert(streamed.draw==2 && streamed.append_preflights==2 && !streamed.resolve);
    session.Finish(complete);
    assert(streamed.begin==1 && streamed.resolve==1 && streamed.composite==1 &&
           !streamed.abort && recorded==std::vector<size_t>({1,2,3,4,5,6}));
    bool duplicate=false;
    try {session.Finish(complete);}catch(const std::invalid_argument&){duplicate=true;}
    assert(duplicate && streamed.composite==1);
    Backend rejected;rejected.accept_original_timeline=true;
    OriginalOpenAotRecorder stale(geometry,complete.sequence,real_call.gpr[0],present.gpr[1],
        complete.native_prefix_epoch,shaders,effects,reflection,rejected);
    prefix.commands.resize(3);prefix.calls.resize(1);
    stale.Append(prefix,std::span<const BoundIndexedDraw>(ordered).first(1));
    prefix.commands.push_back(complete.commands[3]);prefix.calls.push_back(complete.calls[1]);
    prefix.native_prefix_epoch=std::make_shared<const uint8_t>(uint8_t{0});
    bool refused=false;
    try {stale.Append(prefix,std::span<const BoundIndexedDraw>(ordered).subspan(1));}
    catch(const std::invalid_argument&){refused=true;}
    assert(refused && rejected.draw==1 && rejected.abort==1 && !rejected.composite);
  }
  // Migrate the experimental three-Draw FIFO regression to the newer
  // main OriginalOpenAotRecorder, not the superseded prefix API.
  {
    auto complete=orderedSource;
    complete.native_prefix_epoch=std::make_shared<const uint8_t>(uint8_t{0});
    complete.calls.push_back(real_call);
    auto third_command=original_draw;third_command.draw_ordinal=2u;
    complete.commands.insert(complete.commands.begin()+4,third_command);
    complete.commands[5].gpr[3]=present.gpr[1];
    auto third=another;third.draw.source_ordinal=2u;
    std::vector<BoundIndexedDraw> three{captured,another,third};
    Backend reference;reference.accept_original_timeline=true;
    ReplayAotScene(geometry,three,shaders,effects,reflection,reference,&complete);
    Backend streamed;streamed.accept_original_timeline=true;
    std::vector<size_t> recorded;
    NativeReplayProgress progress{&recorded,[](void* p,size_t n){
      static_cast<std::vector<size_t>*>(p)->push_back(n);
    }};
    OriginalOpenAotRecorder session(geometry,complete.sequence,real_call.gpr[0],present.gpr[1],
        complete.native_prefix_epoch,shaders,effects,reflection,streamed,nullptr,progress);
    for(size_t n=1;n<=3;++n) {
      auto prefix=complete;
      prefix.commands.resize(2+n);
      prefix.calls.resize(n);
      session.Append(prefix,std::span<const BoundIndexedDraw>(three).subspan(n-1,1));
      assert(streamed.begin==1 && streamed.draw==n && !streamed.resolve && !streamed.composite);
    }
    session.Finish(complete);
    assert(streamed.begin==1 && streamed.draw==3 && streamed.append_preflights==2 &&
           streamed.resolve==1 && streamed.composite==1 && !streamed.abort &&
           streamed.original_gpu_commands==reference.original_gpu_commands &&
           streamed.presentation_order==reference.presentation_order &&
           recorded==std::vector<size_t>({1,2,3,4,5,6,7}));
  }
  // The second Draw can be authenticated as an absolute source segment
  // without fabricating a leading Draw or supplying any Present command.
  const auto second_source=std::span<const xdk::RawDraw>(orderedSource.calls).subspan(1);
  const auto second_host=std::span<const BoundIndexedDraw>(ordered).subspan(1);
  const auto segment=ValidateOriginalAotDrawSegment(17,1,second_source,second_host,
      shaders,effects,reflection);
  assert(segment.size()==1 && segment[0].source_frame==17 && segment[0].source_ordinal==1);
  auto RejectSegment=[&](uint64_t frame,uint32_t first,std::span<const xdk::RawDraw> source) {
    bool refused=false;
    try { (void)ValidateOriginalAotDrawSegment(frame,first,source,second_host,
              shaders,effects,reflection); }
    catch(const std::invalid_argument&) {refused=true;}
    assert(refused);
  };
  RejectSegment(0,1,second_source);
  RejectSegment(18,1,second_source);
  RejectSegment(17,0,second_source);
  RejectSegment(17,UINT32_MAX,second_source);
  RejectSegment(17,1,{});

  auto RejectBeforeBegin=[&](std::vector<BoundIndexedDraw> broken) {
    Backend candidate;
    candidate.accept_original_timeline=true;
    bool refused=false;
    try { ReplayAotScene(geometry,broken,shaders,effects,reflection,candidate,&orderedSource); }
    catch(const std::invalid_argument&) {refused=true;}
    assert(refused && candidate.begin==0 && candidate.draw==0 &&
           candidate.preflights==0);
  };
  RejectBeforeBegin({another,captured});
  RejectBeforeBegin({another});
  auto wrongFrame=another;
  wrongFrame.draw.source_frame=18;
  RejectBeforeBegin({captured,wrongFrame});
  RejectBeforeBegin({captured,entry});
  RejectBeforeBegin({entry,captured});
  auto duplicate=captured;
  RejectBeforeBegin({captured,duplicate});
  captured.draw.guest_vs_matrices->finite_register_mask=0;
  capturedDraws={captured};
  Backend missing_constants;
  bool rejected_constants=false;
  try {ReplayAotScene(geometry,capturedDraws,shaders,effects,
                      reflection,missing_constants);}
  catch(const std::invalid_argument&){rejected_constants=true;}
  assert(rejected_constants && missing_constants.begin==0 &&
         missing_constants.draw==0);
  assert(target.samplers==1 && target.verified_program_pairs==1);
  assert(target.preflights==1);
  // Native backend refuses an unresolved actual PSO BEFORE BeginScene,
  // never presenting a partially rendered frame.
  Backend no_pso;
  no_pso.refuse_preflight=true;
  bool preflight_rejected=false;
  bool refused_before_gpu=true;
  try { ReplayAotScene(geometry,draws,shaders,effects,reflection,no_pso,
                       nullptr,&refused_before_gpu); }
  catch(const std::runtime_error&) { preflight_rejected=true; }
  assert(preflight_rejected && !refused_before_gpu && no_pso.preflights==1 &&
         no_pso.begin==0 && no_pso.draw==0 && no_pso.abort==0);
  // Invalid physical geometry must not leave an active material/PSO
  // preflight epoch. The same backend can accept the next valid frame.
  auto invalid_geometry=geometry;
  invalid_geometry.samples=3;
  Backend retry;
  bool geometry_rejected=false;
  bool geometry_began=true;
  try { ReplayAotScene(invalid_geometry,draws,shaders,effects,reflection,retry,
                       nullptr,&geometry_began); }
  catch(const std::invalid_argument&) { geometry_rejected=true; }
  assert(geometry_rejected && !geometry_began && retry.preflights==0 &&
         retry.begin==0 && retry.draw==0 && retry.abort==0);
  ReplayAotScene(geometry,draws,shaders,effects,reflection,retry);
  assert(retry.preflights==1 && retry.begin==1 && retry.draw==1 &&
         retry.resolve==1 && retry.composite==1 && retry.abort==0);
  assert(target.surfaces==1 &&
         target.surface_history[0]==std::make_pair(0xCAFEu,0u));
  assert(target.received_vs==entry.vertex_source_sha256 &&
         target.received_ps==entry.pixel_source_sha256);
  assert(target.begin==1 && target.bind==1 && target.effect==1 &&
         target.constants==1 && target.draw==1 &&
         target.resolve==1 && target.composite==1);
  // Shared VS/PS and technique do not make two original models identical.
  BoundIndexedDraw other=entry;
  other.original_model_hash=0xBABE;
  other.original_surface_ordinal=7;
  Backend shared;
  draws={entry,other};
  ReplayAotScene(geometry,draws,shaders,effects,reflection,shared);
  assert(shared.surfaces==2 && shared.effect==2 && shared.draw==2);
  assert(shared.surface_history[0]==std::make_pair(0xCAFEu,0u));
  assert(shared.surface_history[1]==std::make_pair(0xBABEu,7u));
  other.original_model_hash=0;
  draws={entry,other};
  Backend rejected_owner;
  bool missing_owner=false;
  try {ReplayAotScene(geometry,draws,shaders,effects,reflection,rejected_owner);}
  catch(const std::invalid_argument&){missing_owner=true;}
  assert(missing_owner && rejected_owner.begin==0);
  entry.effect_hash=0x456; // Shader pair exists but belongs to ANOTHER effect.
  draws={entry};
  bool effect_rejected=false;
  try {ReplayAotScene(geometry,draws,shaders,effects,reflection,target);}
  catch(const std::logic_error&){effect_rejected=true;}
  assert(effect_rejected && target.begin==1);
  entry.effect_hash=0x123;
  entry.pass_index=1; // Same shader bytes, wrong technique ordinal.
  draws={entry};
  bool pass_rejected=false;
  try {ReplayAotScene(geometry,draws,shaders,effects,reflection,target);}
  catch(const std::logic_error&){pass_rejected=true;}
  assert(pass_rejected && target.begin==1);
  entry.pass_index=0;
  entry.pixel_source_sha256.fill(0x33);
  draws={entry};
  bool rejected=false;
  try {ReplayAotScene(geometry,draws,shaders,effects,reflection,target);}
  catch(const std::logic_error&){rejected=true;}
  assert(rejected && target.begin==1); // Must reject before opening GPU RT.
  // Both shader records exist, but a malformed second draw must be rejected
  // before BeginScene, not after binding or submitting the first draw.
  entry.pixel_source_sha256.fill(0x22);
  auto later=entry;
  later.draw.index_buffer=0;
  Backend fresh;
  draws={entry,later};
  rejected=false;
  try {ReplayAotScene(geometry,draws,shaders,effects,reflection,fresh);}
  catch(const std::invalid_argument&){rejected=true;}
  assert(rejected && fresh.begin==0 && fresh.bind==0 && fresh.draw==0);

  // A real sample/texture hash must reach the intended Draw only AFTER
  // validated VS/PS programs and before submission, not from guesses.
  gpu::VerifiedEorSampler texture;
  texture.original_model_hash=0xCAFE;
  texture.original_surface_ordinal=0;
  texture.original_effect_hash=0x123;
  texture.original_pass_index=0;
  texture.original_texture_hash=0xBEEF;
  texture.original_fetch_register=2;
  texture.stage=gpu::OriginalSamplerStage::Pixel;
  texture.exact_shader_variable_name="g_Diffuse";
  texture.original_material_ownership_verified=true;
  texture.original_shader_fetch_slot_verified=true;
  texture.original_texture_format_and_mips_verified=true;
  // The original dummy programs have no declared images. Replace only
  // the pixel module with an explicit named image variable for this test.
  std::vector<uint8_t> texturedBank{'H','E','O','R','S','P','V','1'};
  I32(texturedBank,2);I32(texturedBank,2);
  Add(texturedBank,0x11,1);
  Add(texturedBank,0x22,2,true);
  const auto texturedFile=std::filesystem::temp_directory_path()/
                          "hulk_original_textured_aot_test.bin";
  {std::ofstream out(texturedFile,std::ios::binary);
   out.write(reinterpret_cast<const char*>(texturedBank.data()),texturedBank.size());}
  ShaderBank texturedShaders;
  texturedShaders.Load(texturedFile);
  std::filesystem::remove(texturedFile);
  entry.original_samplers={texture};
  Backend textured;
  draws={entry};
  ReplayAotScene(geometry,draws,texturedShaders,effects,reflection,textured);
  assert(textured.begin==1 && textured.bind==1 && textured.samplers==1 &&
         textured.draw==1 && textured.abort==0);
  Backend blocked;
  auto invalid_texture=texture;
  invalid_texture.original_effect_hash=0xFAFE;
  entry.original_samplers={invalid_texture};
  draws={entry};
  bool wrong_owner=false;
  try {ReplayAotScene(geometry,draws,texturedShaders,effects,reflection,blocked);}
  catch(const std::invalid_argument&){wrong_owner=true;}
  assert(wrong_owner && blocked.begin==0 && blocked.samplers==0 &&
         blocked.draw==0);
  entry.original_samplers={texture};
  Backend missing_resource;
  missing_resource.refuse_samplers=true;
  draws={entry};
  bool refused=false;
  try {ReplayAotScene(geometry,draws,texturedShaders,effects,reflection,missing_resource);}
  catch(const std::runtime_error& error) {
    const std::string diagnostic=error.what();
    refused=diagnostic.find("batch draw 0")!=std::string::npos &&
            diagnostic.find("BindOriginalSamplers")!=std::string::npos;
  }
  assert(refused && missing_resource.begin==1 && missing_resource.abort==1 &&
         missing_resource.draw==0 && missing_resource.resolve==0);
  // A partially compiled original shader bank must be usable for an exact
  // source-verified scene; the full effect and register-reflection ledgers
  // are still required. Absent shader variants can never be substituted.
  std::vector<uint8_t> subsetBytes{'H','E','O','R','S','P','V','1'};
  I32(subsetBytes,4);I32(subsetBytes,2);
  Add(subsetBytes,0x11,1);Add(subsetBytes,0x22,2);
  auto subsetPath=std::filesystem::temp_directory_path()/
                  "hulk_eor_subset_shader_test.bin";
  {std::ofstream out(subsetPath,std::ios::binary);
   out.write(reinterpret_cast<const char*>(subsetBytes.data()),subsetBytes.size());}
  ShaderBank subsetShaders;subsetShaders.Load(subsetPath);
  std::filesystem::remove(subsetPath);
  assert(subsetShaders.expected()==4 && subsetShaders.size()==2 &&
         !subsetShaders.HasFullArchiveCoverage());

  std::vector<uint8_t> fullEffects{'H','E','O','R','M','A','T','2'};
  I32(fullEffects,2);I32(fullEffects,2);
  for(uint32_t effect:{0x123u,0xABCDu}) {
    I32(fullEffects,effect);I32(fullEffects,0);
    for(int i=0;i<32;++i)fullEffects.push_back(effect==0x123u?0x11:0x33);
    for(int i=0;i<32;++i)fullEffects.push_back(effect==0x123u?0x22:0x44);
  }
  auto effectsPath=std::filesystem::temp_directory_path()/
                   "hulk_eor_subset_effects_test.bin";
  {std::ofstream out(effectsPath,std::ios::binary);
   out.write(reinterpret_cast<const char*>(fullEffects.data()),fullEffects.size());}
  EffectCatalog completeEffects;completeEffects.Load(effectsPath);
  std::filesystem::remove(effectsPath);
  assert(completeEffects.ShaderCount()==4);

  std::vector<uint8_t> fullReflection{'H','E','O','R','R','E','F','1'};
  I32(fullReflection,4);I32(fullReflection,1);
  for(uint8_t id:{uint8_t(0x11),uint8_t(0x22),uint8_t(0x33),uint8_t(0x44)}) {
    for(int i=0;i<32;++i)fullReflection.push_back(id);
    const bool vertex=id==0x11 || id==0x33;
    I32(fullReflection,vertex?1u:2u);
    I32(fullReflection,vertex?11u:UINT32_MAX);
    I32(fullReflection,vertex?4u:0u);
    for(int i=0;i<3;++i){I32(fullReflection,UINT32_MAX);I32(fullReflection,0);}
  }
  auto reflectionPath=std::filesystem::temp_directory_path()/
                      "hulk_eor_subset_reflection_test.bin";
  {std::ofstream out(reflectionPath,std::ios::binary);
   out.write(reinterpret_cast<const char*>(fullReflection.data()),fullReflection.size());}
  ReflectionBank completeReflection;completeReflection.Load(reflectionPath);
  std::filesystem::remove(reflectionPath);

  BoundIndexedDraw subsetDraw{{1,2,3,4,12,0},{},{}};
  subsetDraw.vertex_source_sha256.fill(0x11);
  subsetDraw.pixel_source_sha256.fill(0x22);
  subsetDraw.effect_hash=0x123;subsetDraw.pass_index=0;
  subsetDraw.original_model_hash=0xCAFE;subsetDraw.original_surface_ordinal=0;
  std::vector<BoundIndexedDraw> subsetDraws{subsetDraw};
  Backend subsetBackend;
  ReplayAotScene(geometry,subsetDraws,subsetShaders,completeEffects,
                 completeReflection,subsetBackend);
  assert(subsetBackend.begin==1 && subsetBackend.draw==1 &&
         subsetBackend.composite==1);
  auto missingVariant=subsetDraw;
  missingVariant.effect_hash=0xABCD;
  missingVariant.vertex_source_sha256.fill(0x33);
  missingVariant.pixel_source_sha256.fill(0x44);
  subsetDraws={missingVariant};
  Backend noFallback;
  bool missingWasRejected=false;
  try {ReplayAotScene(geometry,subsetDraws,subsetShaders,completeEffects,
                      completeReflection,noFallback);}
  catch(const std::logic_error&){missingWasRejected=true;}
  assert(missingWasRejected && noFallback.begin==0 && noFallback.draw==0);


  // Preserve the production Vulkan backend's bounded DrawIndexed rejection
  // witness through the EoR source replay bridge and frame rollback.
  Backend drawRejected;
  drawRejected.refuse_draw=true;
  drawRejected.draw_failure=
      "Native Vulkan DrawIndexed rejected: phase=vertex layout; frame=7; ordinal=0; index=0+12";
  subsetDraws={subsetDraw};
  bool drawFailureDetail=false;
  try {
    ReplayAotScene(geometry,subsetDraws,subsetShaders,completeEffects,
                   completeReflection,drawRejected);
  } catch(const std::runtime_error& error) {
    const std::string diagnostic=error.what();
    drawFailureDetail=
        diagnostic.find("rejected at DrawIndexed")!=std::string::npos &&
        diagnostic.find("phase=vertex layout")!=std::string::npos &&
        diagnostic.find("frame=7")!=std::string::npos &&
        diagnostic.find("ordinal=0")!=std::string::npos;
  }
  assert(drawFailureDetail && drawRejected.begin==1 && drawRejected.draw==1 &&
         drawRejected.abort==1 && drawRejected.resolve==0 &&
         drawRejected.composite==0);

}

