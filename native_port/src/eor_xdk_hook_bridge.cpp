// Read-only connection to REAL Hulk USA XDK Draw and Present wrappers.
// Never writes guest memory, never bypasses the original NativeX or Xenos.
// This is an input provenance oracle, not a completed Vulkan renderer.
#include "eor_xdk_hook_bridge.h"
#include "eor_xex_source_capture.h"
#include "eor_xex_runtime_mode.h"
#include "eor_xex_guest_context_view.h"
#include "eor_original_retained_texture.h"
#include "eor_engine_material_pass.h"
#include "eor_engine_index_allocation.h"
#include "eor_xdk_guest_memory.h"
#include "eor_original_fence_pending.h"
#include "eor_vm_scalar_frame.h"
#include "eor_pass_ledger.h"
#include "eor_original_archive_layout.h"
#include "eor_original_pause_vm.h"
#include "eor_original_menu_shader_fields.h"
#include "eor_original_committed_state.h"
#include "eor_native_ui_prompts.h"
#include "eor_original_pc_menu.h"
#include "eor_original_frontend_exit.h"
#include "eor_original_notification.h"
#include "eor_frontend_pointer_navigation.h"
#include "launcher/native_input_map.h"
#include "launcher/native_camera_direct.h"
#include "launcher/native_menu_press_latch.h"
#include "eor_original_item_draw_owner.h"
#include "native_pc_options_store.h"
#include "native_pc_menu_actions.h"
#include <string>
#include <string_view>
#include <cmath>
#include "eor_original_havok_step.h"
#include "eor_original_havok_catchup.h"
#include "eor_guest_memory_range.h"
#include "eor_original_fog.h"
#include "eor_original_city_lod.h"
#include "eor_usa_material_textures.h"
#include "eor_xdk_source_scope_state.h"
#include "eor_original_pixel_group_owners.h"
#include "eor_material_sampled_archive_keys.h"
#include "eor_live_pass_selector.h"
#include "eor_diligent_aot_backend.h"
#include "eor_diligent_original_texture_residency.h"
#include "eor_original_texture_assets.h"
#ifdef _WIN32
#include "eor_native_frame_executor.h"
#include <cstdlib>
#endif
#ifndef _WIN32
#include "eor_diligent_host_output.h"
#endif
#include "eor_live_material_producer.h"
#include "eor_live_projection.h"
#include "eor_clip_coverage.h"
#include "eor_original_affine_ui.h"
#include "eor_resource_generation.h"
#include "eor_native_prefix_prefetch.h"
#include "eor_live_prefix_source.h"
#include "eor_spirv_clip_position.h"
#include "eor_spirv_full_color_write.h"
#include "eor_qa_rejected_frame.h"
#include "eor_original_surface_epochs.h"
#include "Buffer.h"
#include "RenderDevice.h"
#include "DeviceContext.h"
#include "Fence.h"
#include "RefCntAutoPtr.hpp"
#include "ShaderResourceVariable.h"
#include "eor_original_font_source.h"
#include "eor_native_world_stream.h"
#include "eor_native_archive_source.h"
#include "eor_original_material_candidate_index.h"
#if !defined(HULK_EOR_ONLY)
#include "device.h"
#endif
#include "SwapChain.h"
#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/runtime.h>
#include <rex/memory.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <array>
#include <cstring>
#include <deque>
#include <exception>
#include <stdexcept>
#include <filesystem>
#include <fstream>
#include <cstdint>
#include <limits>
#include <map>
#include <set>
#include <mutex>
#include <memory>
#include <new>
#include <utility>
#include <variant>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

REXCVAR_DEFINE_BOOL(hulk_eor_xdk_capture, false, "Hulk/Diagnostics",
                    "Opt-in original XDK Draw/Present call snapshot; no rendering redirection");
// Real original GPU vertex/index byte snapshots can be requested separately.
// They remain read-only and are retained only for the current Present.
// This permits source-model identity research with Xenos still presenting,
// without enabling a second Vulkan renderer or guessing material owners.
REXCVAR_DEFINE_BOOL(hulk_eor_xdk_source_mesh_capture, false, "Hulk/Diagnostics",
                    "Read-only original XDK VB/IB bytes; 64 MiB frame cap");
REXCVAR_DEFINE_BOOL(hulk_eor_xdk_callsite_ledger, false, "Hulk/Diagnostics",
                    "Collect cumulative PPC callsite research statistics during native replay");
REXCVAR_DEFINE_BOOL(hulk_eor_signal_witness, false, "Hulk/Diagnostics",
                    "Bounded physical original fence issue and execution witnesses; no synchronization ownership change");
REXCVAR_DEFINE_BOOL(hulk_eor_pass_ledger, false, "Hulk/Diagnostics",
                    "Summarize observed command segments at sampled rejected frames; no GPU timing");
REXCVAR_DEFINE_BOOL(hulk_eor_vulkan_replay, false, "Hulk/Diagnostics",
                    "Opt-in direct EoR Vulkan replay; requires verified sole presenter");
REXCVAR_DEFINE_BOOL(hulk_native_vm_scalar, false, "Hulk/VM",
                    "Opt-in authenticated native EInstance scalar VM leaf execution");
REXCVAR_DEFINE_BOOL(hulk_original_havok_step_probe, false, "Hulk/Diagnostics",
                    "Verify original Havok world and split-step delta; does not modify timing");
REXCVAR_DEFINE_BOOL(hulk_original_havok_catchup, false, "Hulk/Physics",
                    "Experimental bounded catch-up in original 60Hz EoR physics scheduler");
REXCVAR_DEFINE_BOOL(hulk_eor_spatial_aa,false,"Hulk/Graphics",
                    "Optional native physical-pixel spatial edge antialiasing");
REXCVAR_DEFINE_BOOL(hulk_world_full_mips,true,"Hulk/Graphics",
                    "Use resident original full-resolution world mips for verified implicit sampling");
REXCVAR_DEFINE_INT32(hulk_world_anisotropy,16,"Hulk/Graphics",
                    "Native Vulkan world texture anisotropy: -1 original, 1/2/4/8/16x").range(-1,16);
REXCVAR_DEFINE_INT32(hulk_original_fog_distance_multiplier,1,"Hulk/Graphics",
                    "Experimental original atmosphere distance multiplier; 1 preserves original fog").range(1,4);
REXCVAR_DEFINE_INT32(hulk_original_subtitles, -1, "Hulk/Original Settings",
                    "Original subtitle preference: -1 inherits the game, 0 off, 1 on").range(-1,1);
REXCVAR_DEFINE_INT32(hulk_original_music_volume,-1,"Hulk/Original Settings",
                    "Original EoR music volume, -1 inherits game").range(-1,100);
REXCVAR_DEFINE_INT32(hulk_original_sfx_volume,-1,"Hulk/Original Settings",
                    "Original EoR effects volume, -1 inherits game").range(-1,100);
REXCVAR_DEFINE_INT32(hulk_original_dialog_volume,-1,"Hulk/Original Settings",
                    "Original EoR dialogue volume, -1 inherits game").range(-1,100);
REXCVAR_DEFINE_BOOL(hulk_mouse_invert_x,false,"Hulk/PC Controls",
                    "Invert horizontal mouse motion");
REXCVAR_DEFINE_BOOL(hulk_mouse_invert_y,false,"Hulk/PC Controls",
                    "Invert vertical mouse motion");
namespace hulk::xexrecomp {
bool ApplyNativePcOption(std::string_view key,std::string_view value) noexcept;
}
namespace hulk {
bool GameWindowRequestClose();
bool GameWindowNativeMenuPointer(float& x,float& y);
#ifdef _WIN32
void GameWindowPublishNativeViewport(uint32_t width,uint32_t height,
    uint32_t source_width,uint32_t source_height) noexcept;
#endif
void NativeInputSetMenuPointerActive(bool active);
uint32_t NativeInputPcMenuHeld();
uint32_t NativeInputPcMenuMouseHeld();
std::string GameWindowNextResolution(std::string_view current,bool forward);
bool GameWindowQueueResolution(std::string_view value);
bool GameWindowResolutionPending(std::string_view value);

namespace {
std::mutex g_camera_menu_option_mutex;
uint8_t* g_camera_menu_option_base=nullptr;
std::optional<camera::OriginalLookInversion> g_camera_menu_option_previous;
}
void RestoreOriginalCameraMenuOptions(uint8_t* base) noexcept {
#ifdef _WIN32
  if(!base)return;
  try {
    std::lock_guard lock(g_camera_menu_option_mutex);
    if(g_camera_menu_option_base!=base) {
      g_camera_menu_option_base=base;
      g_camera_menu_option_previous.reset();
    }
    if(g_camera_menu_option_previous)return;
    const auto original=camera::ReadGameLookInversion(base);
    if(!original)return;
    const camera::OriginalLookInversion desired{
        REXCVAR_GET(hulk_mouse_invert_x),REXCVAR_GET(hulk_mouse_invert_y)};
    if(desired==*original || camera::WriteGameLookInversion(base,*original,desired))
      g_camera_menu_option_previous=desired;
  } catch (...) {}
#else
  (void)base;
#endif
}
void CommitOriginalCameraMenuOption(bool yaw,bool value,uint8_t* base) noexcept {
#ifdef _WIN32
  if(!base)return;
  try {
    std::lock_guard lock(g_camera_menu_option_mutex);
    const auto original=camera::ReadGameLookInversion(base);
    if(!original || (yaw?original->yaw:original->pitch)!=value)return;
    if(g_camera_menu_option_base!=base) {
      g_camera_menu_option_base=base;
      g_camera_menu_option_previous.reset();
    }
    if(yaw)REXCVAR_SET(hulk_mouse_invert_x,value);
    else REXCVAR_SET(hulk_mouse_invert_y,value);
    const bool saved=options::SaveOriginalLookInversion(
        yaw?std::optional<bool>{value}:std::nullopt,
        yaw?std::nullopt:std::optional<bool>{value});
    if(!g_camera_menu_option_previous)g_camera_menu_option_previous=*original;
    if(yaw)g_camera_menu_option_previous->yaw=saved?value:!value;
    else g_camera_menu_option_previous->pitch=saved?value:!value;
    if(!saved)REXLOG_WARN("[HULK/INPUT] Original EoR camera menu option applied; PC TOML save failed");
  } catch (...) {}
#else
  (void)yaw;(void)value;(void)base;
#endif
}
}
namespace hulk::eor::xdk {
namespace {
std::mutex g_mutex;
std::mutex g_subtitle_mutex;
std::mutex g_original_audio_menu_mutex;
std::atomic<uint64_t> g_eor_ready_backbuffers{0};
std::atomic<uint64_t> g_eor_gpu_failures{0};
OriginalEorSourceCoverage g_original_source_coverage; // guarded by g_mutex
std::filesystem::path g_original_game_asset_root; // guarded by g_mutex
std::filesystem::path g_original_material_candidate_index; // guarded by g_mutex
std::filesystem::path g_original_shader_aot_demand_path; // guarded by g_mutex
std::filesystem::path g_last_incremental_spirv_file; // guarded by g_mutex
std::filesystem::file_time_type g_last_incremental_spirv_write{}; // guarded
uint64_t g_last_incremental_spirv_poll=0; // guarded by g_mutex
std::uintmax_t g_last_incremental_spirv_size=0; // guarded
std::set<std::pair<uint32_t,uint32_t>> g_original_shader_aot_requests; // guarded
FrameCapture g_collector;
// Capture at entry requires all graphics scopes to finish. Standalone
// Kick/NewSegment scopes carry no Draw/Clear/binding capture themselves.
// Allow the actual producer's segment scope, never another thread's.
gpu::NativeSourceScopeEpoch g_source_scopes;
thread_local uint32_t g_source_local_segments=0;
// Full native replay needs every original shader pair. Once a Draw in
// this epoch is unresolvable, do not copy large VB/IB allocations for
// later Draws which cannot possibly be submitted. Still observe identities.
std::atomic<bool> g_frame_shader_complete{true}; // writes serialized by g_mutex
uint32_t g_frame_heavy_capture_skipped=0; // guarded by g_mutex
// Retail startup profiling: count host work in original XDK observation,
// not GPU duration. Atomic totals include overlapping producers; elapsed
// intervals are not claimed to be single-thread CPU time. Keep the
// original game logic, capture provenance and lock boundaries intact.
using EorProfileClock=std::chrono::steady_clock;
struct EorHookCost {
  std::atomic<uint64_t> ns{0};
};
EorHookCost g_draw_hook_cost,g_command_hook_cost;
// Disjoint producer phases, measured without per-Draw logging.
std::array<EorHookCost,5> g_draw_phase_cost;
struct EorDrawPhaseTimer {
  EorProfileClock::time_point start=EorProfileClock::now();
  size_t phase=0;
  void Next() noexcept {
    if(phase>=g_draw_phase_cost.size())return;
    const auto now=EorProfileClock::now();
    const auto elapsed=std::chrono::duration_cast<std::chrono::nanoseconds>(now-start).count();
    if(elapsed>0)g_draw_phase_cost[phase].ns.fetch_add(static_cast<uint64_t>(elapsed),std::memory_order_relaxed);
    start=now;++phase;
  }
  ~EorDrawPhaseTimer() noexcept {Next();}
};
struct EorHookTimer {
  EorHookCost& cost;
  EorProfileClock::time_point start=EorProfileClock::now();
  ~EorHookTimer() noexcept {
    const auto elapsed=std::chrono::duration_cast<std::chrono::nanoseconds>(
        EorProfileClock::now()-start).count();
    if(elapsed>0)cost.ns.fetch_add(static_cast<uint64_t>(elapsed),std::memory_order_relaxed);
  }
};
EorProfileClock::time_point g_profile_last_present{},g_profile_last_report{}; // guarded by g_mutex
// Only full-source-hash-verified pixel policies are retained across draw
// calls. Failed guest reads must be retried when streaming finishes.
aot::OriginalPixelSamplerCache g_pixel_sampling;
aot::OriginalVertexSamplerCache g_vertex_sampling;
XdkCallsiteEvidence g_callsite_evidence;
CompletedFrameMailbox g_frames_for_native{&gpu::g_original_segment_authority};
void RecordObservedOriginalAotPairDemand(const Frame& snapshot) noexcept;
void RecordObservedOriginalAotPairDemand(uint64_t sequence,std::span<const RawDraw> calls,
    uint32_t first_ordinal) noexcept;
#ifdef _WIN32
// Protected by g_mutex. Posts at most one deferred UI task; GPU operations
// run after releasing the PPC capture lock.
std::function<void()> g_notify_exclusive_frame;
CapturedNativePrefixQueue g_native_prefixes; // guarded by g_mutex; never overwrites accepted chunks
#endif
std::shared_ptr<const VerifiedWorkerEorFrame> g_verified_worker_frame;
std::shared_ptr<const VerifiedWorkerEorOwnerCatalog> g_worker_owner_catalog;
// This callback belongs to the actual source-verified EoR material/mesh
// loader and executes ONLY on NativeX's shared Vulkan worker, never on
// the original PPC thread. An unavailable source owner returns nullptr.
// All state and generations below are protected by g_mutex.
std::shared_ptr<const VerifiedWorkerEorCatalogFactory> g_worker_catalog_factory;
uint64_t g_worker_catalog_factory_last_attempt=0;
struct OfflineShaderPack {
  std::shared_ptr<const aot::ShaderBank> shaders;
  std::shared_ptr<const aot::EffectCatalog> effects;
  std::shared_ptr<const aot::ReflectionBank> reflection;
  std::shared_ptr<const aot::OriginalXdkShaderSamplers> samplers;
  std::shared_ptr<const aot::OriginalVirtualShaderIdentity> virtual_ids;
};
std::optional<OfflineShaderPack> g_offline_shader_pack;
// An HEORVRT1-only owner enables read-only XDK ShaderObject evidence while
// visible gameplay still uses Xenos; neither SPIR-V nor a Vulkan worker
// needs to exist. Protected by g_mutex like the complete source pack.
std::shared_ptr<const aot::OriginalVirtualShaderIdentity>
    g_original_shader_capture_index;
std::shared_ptr<const aot::EffectCatalog>
    g_original_effect_capture_catalog;
OriginalGuestBufferSnapshots g_original_buffers{64u<<20,CompareGuestBytes}; // guarded by g_mutex
// Inline font batches are transient and have a separate, bounded budget.
// Large world VB/IB allocations must not consume the original menu/HUD
// glyph payload budget before EndVertices executes near the end of a frame.
OriginalGuestBufferSnapshots g_original_glyph_buffers{8u<<20,CompareGuestBytes}; // guarded by g_mutex
// The actual guest EoR shader method and its inner XDK Draw execute on
// the SAME generated PPC thread. A fixed TLS stack retains the source
// method scope without allocations, guest writes or global frame races.
// The genuine engine shader vtable identity is verified before push.
OriginalTextureOwnerCache g_original_texture_owners; // guarded by g_mutex
OriginalRetainedTextureHistory g_retained_texture_bindings; // guarded by g_mutex
}

// Real EoR method dispatcher. The original UI's StorageOption is an
// already allocated MenuItemTxt with a working selector and a text child.
// On Windows the obsolete console storage action becomes the PC menu.
REX_EXTERN(sub_825B8270);
REX_EXTERN(sub_825BDEE0);
REX_EXTERN(sub_825B9528);
REX_EXTERN(sub_825B9D98);
REX_EXTERN(sub_8271D340);
REX_EXTERN(sub_8271AA60);
REX_EXTERN(sub_8234B108);
REX_EXTERN(sub_8234B200);
REX_EXTERN(sub_8234B310);
REX_EXTERN(sub_8234B350);
REX_EXTERN(sub_8234B048);
REX_EXTERN(sub_8234B400);
REX_EXTERN(sub_8234B2B8);
namespace {
#ifdef _WIN32
struct PcMenuGuestScratch {
  PPCContext& original;
  uint8_t* base;
  uint32_t stack=0;
  uint8_t* text=nullptr;
  explicit PcMenuGuestScratch(PPCContext& ctx,uint8_t* b):original(ctx),base(b) {
    const auto sp=ctx.r1.u32;
    // Reserve below the original guest SP; require a real committed stack
    // range for the nested PPC calls and their ABI home/save areas.
    if(!b || sp<0x10000u || sp>=0xe0000000u || (sp&15u) ||
       uint64_t(sp)>UINTPTR_MAX-uintptr_t(b))return;
    const auto begin=uintptr_t(b)+sp-0x8000u;
    MEMORY_BASIC_INFORMATION info{};
    if(VirtualQuery(reinterpret_cast<void*>(begin),&info,sizeof(info))!=sizeof(info) ||
       info.State!=MEM_COMMIT || (info.Protect&PAGE_GUARD))return;
    const auto protection=info.Protect&0xffu;
    if(protection!=PAGE_READWRITE && protection!=PAGE_WRITECOPY &&
       protection!=PAGE_EXECUTE_READWRITE && protection!=PAGE_EXECUTE_WRITECOPY)return;
    const auto first=uintptr_t(info.BaseAddress);
    if(begin<first || begin-first>info.RegionSize ||
       info.RegionSize-(begin-first)<0x8000u)return;
    stack=sp;text=reinterpret_cast<uint8_t*>(uintptr_t(b)+sp-640u);
  }
  std::optional<uint32_t> Invoke(uint32_t address,std::span<const uint32_t> args) {
    if(!stack || args.size()>6u)return {};
    PPCFunc* fn=nullptr;
    switch(address) {
      case 0x825B8270u:fn=&sub_825B8270;break;
      case 0x825BDEE0u:fn=&sub_825BDEE0;break;
      case 0x825B9528u:fn=&sub_825B9528;break;
      case 0x825B9D98u:fn=&sub_825B9D98;break;
      case 0x8271D340u:fn=&sub_8271D340;break;
      case 0x8271AA60u:fn=&sub_8271AA60;break;
      case ui::kNotificationCreate:fn=&sub_8234B108;break;
      case ui::kNotificationInitialize:fn=&sub_8234B200;break;
      case ui::kNotificationAccept:fn=&sub_8234B310;break;
      case ui::kNotificationDecline:fn=&sub_8234B350;break;
      case ui::kNotificationCommitResponse:fn=&sub_8234B048;break;
      case ui::kNotificationUpdate:fn=&sub_8234B400;break;
      case ui::kNotificationDestroy:fn=&sub_8234B2B8;break;
      default:return {};
    }
    PPCContext child=original;
    child.r1.u64=stack-1024u;
    std::array<PPCRegister*,6> regs{&child.r3,&child.r4,&child.r5,&child.r6,&child.r7,&child.r8};
    for(size_t i=0;i<args.size();++i)regs[i]->u64=args[i];
    const auto saved=original.fpscr.getcsr();
    struct RestoreFp {PPCContext& ctx;uint32_t csr;~RestoreFp(){ctx.fpscr.setcsr(csr);}} restore{original,saved};
    (*fn)(child,base);
    return child.r3.u32;
  }
  template<class Read>
  uint32_t FrontendTitleOrientation(uint32_t owner,Read& read) {
    if(!stack || !ui::VerifyOriginalWidgetAbi(read))return 0;
    const auto root=ui::ReadUiMatrix(owner,32,read);
    if(!root || !ui::AffineUiMatrix(*root))return 0;
    const auto matrix=ui::MultiplyUiMatrices(ui::ExitTitleLocalMatrix(),*root);
    if(!ui::AffineUiMatrix(matrix))return 0;
    // 8264CB80 multiplies local orientation by owner+32 before the
    // direct constructor. Scratch lies above the nested guest call stack.
    for(size_t i=0;i<matrix.size();++i) {
      const auto word=std::bit_cast<uint32_t>(matrix[i]);
      for(unsigned j=0;j<4;++j)text[4*i+j]=uint8_t(word>>(24u-8u*j));
    }
    return stack-640u;
  }
  template<class Read>
  std::optional<bool> Hidden(uint32_t object,Read& read) {
    if(!stack)return {};
    // The original property symbol is initialized by the native engine.
    const auto symbol=ui::WidgetWord(0x82ED42F8u,0,read);
    if(symbol!=ui::WidgetSymbol("Hidden"))return {};
    text[0]=0xff;
    const std::array<uint32_t,3> args{object,*symbol,stack-640u};
    if(Invoke(0x825B9D98u,args)!=1u || text[0]>1u)return {};
    return text[0]!=0;
  }
  // Original dispatcher writes context+20 before VM invocation.
  // Do the same only for an already authenticated, live PC event.
  bool BindOwner(uint32_t context,uint32_t owner) {
    if(!context || (context&3u) || context>0xdfffffe8u || !owner || (owner&3u) ||
       uint64_t(context)+24u>UINTPTR_MAX-uintptr_t(base))return false;
    auto* dst=reinterpret_cast<uint8_t*>(uintptr_t(base)+context+20u);
    MEMORY_BASIC_INFORMATION info{};
    if(VirtualQuery(dst,&info,sizeof(info))!=sizeof(info) || info.State!=MEM_COMMIT ||
       (info.Protect&PAGE_GUARD))return false;
    const auto protection=info.Protect&0xffu;
    if(protection!=PAGE_READWRITE && protection!=PAGE_WRITECOPY &&
       protection!=PAGE_EXECUTE_READWRITE && protection!=PAGE_EXECUTE_WRITECOPY)return false;
    const auto begin=uintptr_t(info.BaseAddress),at=uintptr_t(dst);
    if(at<begin || at-begin>info.RegionSize || info.RegionSize-(at-begin)<4u)return false;
    for(unsigned i=0;i<4;++i)dst[i]=uint8_t(owner>>(24u-8u*i));
    return true;
  }
  template<class Read>
  bool PaintWide(uint32_t object,std::span<const uint16_t> label,Read& read) {
    if(!stack || label.size()>255u || ui::WidgetWord(object,0,read)!=ui::kOriginalPcTextVtable)return false;
    if(std::find(label.begin(),label.end(),0u)!=label.end())return false;
    for(size_t i=0;i<label.size();++i){text[2*i]=uint8_t(label[i]>>8);text[2*i+1]=uint8_t(label[i]);}
    text[2*label.size()]=text[2*label.size()+1]=0;
    const std::array<uint32_t,2> args{object,stack-640u};
    if(!Invoke(0x8271D340u,args))return false;
    const auto actual=ui::ReadOriginalPcText(object,read);
    return actual && std::equal(label.begin(),label.end(),actual->begin(),actual->end());
  }
  uint32_t WriteNotificationRequest(const ui::OriginalNotificationRequest& request) {
    if(!stack)return 0;
    const uint32_t address=stack-768u;
    auto* dst=reinterpret_cast<uint8_t*>(uintptr_t(base)+address);
    for(size_t i=0;i<request.words.size();++i)
      for(unsigned j=0;j<4u;++j)dst[i*4u+j]=uint8_t(request.words[i]>>(24u-j*8u));
    return address;
  }
  template<class Read>
  bool PaintNotificationBrief(uint32_t object,std::span<const uint16_t> label,Read& read) {
    if(!stack || label.size()>255u || !ui::ReadOriginalNotificationBrief(object,read) ||
       std::find(label.begin(),label.end(),0u)!=label.end())return false;
    for(size_t i=0;i<label.size();++i){text[2*i]=uint8_t(label[i]>>8);text[2*i+1]=uint8_t(label[i]);}
    text[2*label.size()]=text[2*label.size()+1]=0;
    const std::array<uint32_t,2> args{object,stack-640u};
    if(!Invoke(0x8271D340u,args))return false;
    const auto actual=ui::ReadOriginalNotificationBrief(object,read);
    return actual && std::equal(label.begin(),label.end(),actual->begin(),actual->end());
  }
  template<class Read>
  bool SetTextHidden(uint32_t object,bool hidden,Read& read) {
    const auto id=ui::ReadOriginalWidget(object,read);
    const auto table=ui::WidgetWord(object,0,read);
    if(!id || !table || !ui::IsOriginalPcTextType(id->definition,*table))return false;
    const auto before=ui::ReadOriginalPcTextHidden(object,read);
    if(!before)return false;
    if(*before==hidden)return true;
    const std::array<uint32_t,3> args{object,uint32_t(hidden),1u};
    return Invoke(0x8271AA60u,args).has_value() && ui::ReadOriginalPcTextHidden(object,read)==hidden;
  }
  template<class Api>
  bool Paint(Api& api,uint32_t row,std::string_view label) {
    if(!stack || label.empty() || label.size()>255u)return false;
    for(char c:label)if(static_cast<unsigned char>(c)<32u ||
                        static_cast<unsigned char>(c)>126u)return false;
    const auto read=[&](uint32_t address,uint8_t* bytes,size_t count){
      return ReadGuest(base,address,reinterpret_cast<std::byte*>(bytes),count);
    };
    // The expanded original settings page repaints the same header on
    // every arrow press. Do not invalidate EFont geometry when the actual
    // authenticated child already contains that exact text.
    if(const auto before=api.Find(row,ui::kTextChild);before && before->parent==row) {
      const auto current=ui::ReadOriginalPcText(before->object,read);
      if(current && current->size()==label.size() &&
         std::equal(current->begin(),current->end(),label.begin(),label.end()))return true;
    }
    for(size_t i=0;i<label.size();++i){text[2*i]=0;text[2*i+1]=uint8_t(label[i]);}
    text[2*label.size()]=text[2*label.size()+1]=0;
    if(!api.SetRowText(row,stack-640u,label.size()))return false;
    const auto child=api.Find(row,ui::kTextChild);
    if(!child || child->parent!=row)return false;
    const auto actual=ui::ReadOriginalPcText(child->object,read);
    return actual && actual->size()==label.size() &&
        std::equal(actual->begin(),actual->end(),label.begin(),label.end());
  }
};
thread_local ui::OriginalPcStorageMenu g_original_pc_storage_menu;
thread_local ui::OriginalPcNativePageView g_original_pc_page_view;
struct OriginalPcSettingsShortcutOwner {
  uint8_t* base=nullptr;
  ui::OriginalPcOwnerWitness root{},row{};
};
thread_local OriginalPcSettingsShortcutOwner g_pc_settings_shortcut;
thread_local ui::PcSettingsEscapeEdges g_pc_settings_escape_edges;
thread_local ui::FrontendExitEdges g_pc_settings_key_edges;
thread_local bool g_pc_settings_key_release=false;
thread_local ui::FrontendPointerNavigation g_pc_settings_pointer;
thread_local std::optional<ui::UiPoint> g_pc_settings_pointer_last;
thread_local std::optional<size_t> g_pc_settings_pointer_hit;
thread_local uint64_t g_pc_settings_pointer_next=0;
thread_local bool g_pc_settings_pointer_keyboard=true;
void ResetPcSettingsPointer(bool keyboard=true) noexcept {
  g_pc_settings_pointer.Reset();g_pc_settings_pointer_last.reset();
  g_pc_settings_pointer_hit.reset();g_pc_settings_pointer_next=0;
  g_pc_settings_pointer_keyboard=keyboard;
  hulk::NativeInputSetMenuPointerActive(false);
}
template<class Read,class Paint>
bool InstallOriginalPcSettingsShortcut(uint8_t* base,uint32_t root,
    const ui::OriginalWidgetIdentity& row,Read& read,Paint& paint) {
  g_pc_settings_shortcut={};
  g_pc_settings_escape_edges.Reset();
  g_pc_settings_key_edges.Reset();
  g_pc_settings_key_release=false;
  ResetPcSettingsPointer(true);
  g_original_pc_storage_menu.Leave();
  const auto id=ui::ReadOriginalWidget(root,read);
  if(!base || !id || row.parent!=root || row.definition!=ui::kMenuItemTemplate ||
     row.symbol!=ui::WidgetSymbol("StorageOption") ||
     (id->definition!=ui::kSettingsDefinition && id->definition!=ui::kFrontendSettingsDefinition))return false;
  const auto a=ui::CaptureOriginalPcOwner(*id,read);
  const auto b=ui::CaptureOriginalPcOwner(row,read);
  if(!a || !b)return false;
  const auto owned=[&] {
    return ui::OriginalPcOwnerStillOwned(*a,read) &&
           ui::OriginalPcOwnerStillOwned(*b,read);
  };
  if(!g_original_pc_storage_menu.EnterOwned(root,row.object,paint,owned))return false;
  g_pc_settings_shortcut={base,*a,*b};
  return true;
}
struct PendingOriginalPcSettings {
  uint8_t* base=nullptr;
  ui::OriginalPcOwnerWitness owner{};
  uint64_t expires=0,next=0;
  std::optional<uint32_t> required_state;
};
thread_local PendingOriginalPcSettings g_pending_pc_settings;
thread_local bool g_pc_menu_dispatching=false;
thread_local ui::OriginalFrontendExitView g_frontend_exit_view;
thread_local ui::FrontendExitState g_frontend_exit_state;
thread_local ui::OriginalNotificationOwner g_frontend_notification;
thread_local ui::FrontendExitEdges g_frontend_exit_edges;
thread_local uint8_t* g_frontend_exit_base=nullptr;
struct PendingFrontendExit {
  uint8_t* base=nullptr;
  ui::OriginalPcOwnerWitness owner{};
  uint64_t expires=0,next=0;
  std::optional<uint32_t> required_state;
};
thread_local PendingFrontendExit g_pending_frontend_exit;
// An original StateEnter can finish before its authored title widgets
// exist. Retain only a verified live owner, not a guest context pointer
// or a fabricated menu event. Retry on the real input/VM thread.
template<class Read>
void QueueOriginalFrontendExit(uint8_t* base,uint32_t root,Read& read,
    std::optional<uint32_t> required_state=std::nullopt) {
  if(!base || !ui::IsOriginalFrontendMenu(root,read,false))return;
  const auto id=ui::ReadOriginalWidget(root,read);
  if(!id)return;
  const auto owner=ui::CaptureOriginalPcOwner(*id,read);
  if(!owner)return;
  const auto now=GetTickCount64();
  auto& pending=g_pending_frontend_exit;
  if(pending.base==base && pending.owner.id.object==root &&
     ui::OriginalPcOwnerStillOwned(pending.owner,read)) {
    hulk::eor::source_fields::MergeOriginalStateRecoveryRequirement(pending.required_state,required_state);
    return;
  }
  g_pending_frontend_exit={base,*owner,now+5000u,now+50u,required_state};
}
thread_local uint64_t g_frontend_title_retry_until=0,g_frontend_title_retry_next=0;
thread_local bool g_frontend_exit_release=false;
thread_local ui::FrontendPointerNavigation g_frontend_pointer;
thread_local std::optional<ui::UiPoint> g_frontend_pointer_last;
thread_local std::optional<size_t> g_frontend_pointer_hit;
thread_local uint64_t g_frontend_pointer_next=0;
thread_local bool g_frontend_pointer_click=false;
thread_local uint32_t g_frontend_pointer_keys=0;
thread_local bool g_frontend_pointer_owns=false;
thread_local bool g_frontend_pointer_keyboard=false;
void ResetFrontendPointer() noexcept {
  g_frontend_pointer.Reset();g_frontend_pointer_last.reset();
  g_frontend_pointer_hit.reset();g_frontend_pointer_next=0;g_frontend_pointer_click=false;
  g_frontend_pointer_keys=0;g_frontend_pointer_owns=false;g_frontend_pointer_keyboard=false;
  hulk::NativeInputSetMenuPointerActive(false);
}
struct PcDispatchScope {
  const bool previous=g_pc_menu_dispatching;
  PcDispatchScope(){g_pc_menu_dispatching=true;}
  ~PcDispatchScope(){g_pc_menu_dispatching=previous;}
  PcDispatchScope(const PcDispatchScope&)=delete;
  PcDispatchScope& operator=(const PcDispatchScope&)=delete;
};
// The original manager owns allocation, instance creation, committed
// state, input callbacks and release. Never write its globals or invent
// a guest callback pointer to host code.
template<class Read>
void DiscardFrontendNotification(PcMenuGuestScratch& scratch,Read& read) {
  if(scratch.stack && g_frontend_notification.MayDestroy(read))
    (void)scratch.Invoke(ui::kNotificationDestroy,std::span<const uint32_t>{});
  g_frontend_notification={};
}
template<class Read>
bool PaintFrontendNotification(PcMenuGuestScratch& scratch,Read& read) {
  if(!g_frontend_notification.Owned(read)) {
    if(!g_frontend_notification.RequestOwned(read))return false;
    auto invoke=[&](uint32_t a,std::span<const uint32_t> args){return scratch.Invoke(a,args);};
    ui::OriginalWidgetApi api(read,invoke,true);
    if(!api.Verified())return false;
    const auto brief=api.Find(g_frontend_notification.Object(),ui::kNotificationBrief);
    const auto witness=brief?ui::CaptureOriginalPcOwner(*brief,read):std::nullopt;
    if(!witness)return false;
    g_frontend_notification.brief=*witness;
    if(!g_frontend_notification.Owned(read))return false;
  }
  // The exact PC text key is absent in USA. Translate the owner's PC
  // prompt to English while retaining its original UI_Notify markup;
  // brackets indicate the existing host keyboard selection.
  const std::string_view text=g_frontend_exit_state.Yes()?
    "Are you sure you want to exit? <br><br><cmd group=UI_Notify command=NotifyAccept_z > [YES]<br><cmd group=UI_Notify command=NotifyDecline_z > NO":
    "Are you sure you want to exit? <br><br><cmd group=UI_Notify command=NotifyAccept_z > YES<br><cmd group=UI_Notify command=NotifyDecline_z > [NO]";
  const std::vector<uint16_t> wide(text.begin(),text.end());
  return scratch.PaintNotificationBrief(g_frontend_notification.brief.id.object,wide,read) &&
      g_frontend_notification.Owned(read);
}
template<class Read>
bool OpenFrontendNotification(PcMenuGuestScratch& scratch,Read& read) {
  if(!scratch.stack || g_frontend_notification.Object() ||
     !ui::VerifyOriginalNotificationAbi(read) ||
     ui::WidgetWord(ui::kNotificationActive,0,read)!=0u ||
     ui::WidgetWord(ui::kNotificationQueue,0,read)!=0u)return false;
  const auto manager=ui::WidgetWord(ui::kNotificationUiManager,0,read);
  if(!manager || !*manager)return false;
  const auto request=ui::OriginalNotificationRequest::DesktopExit();
  const uint32_t address=scratch.WriteNotificationRequest(request);
  if(!address)return false;
  // Original 8234B400 calls Create then Initialize for the head request.
  // With an empty original queue we take that same synchronous path;
  // paint the PC-only text between them so StateEnter sizes the background.
  const std::array<uint32_t,1> create{address};
  if(scratch.Invoke(ui::kNotificationCreate,create)!=1u)return false;
  const auto active=ui::WidgetWord(ui::kNotificationActive,0,read);
  const auto id=active?ui::ReadOriginalWidget(*active,read):std::nullopt;
  if(!id || id->definition!=ui::kNotificationDefinition ||
     id->symbol!=ui::WidgetSymbol("Notification_Box") ||
     ui::WidgetWord(id->object,0,read)!=ui::kNotificationVtable)return false;
  const auto owner=ui::CaptureOriginalPcOwner(*id,read);
  if(!owner)return false;
  g_frontend_notification.root=*owner;
  const auto fail=[&](){DiscardFrontendNotification(scratch,read);return false;};
  auto invoke=[&](uint32_t a,std::span<const uint32_t> args){return scratch.Invoke(a,args);};
  ui::OriginalWidgetApi api(read,invoke,true);
  if(!api.Verified())return fail();
  const auto brief=api.Find(id->object,ui::kNotificationBrief);
  const auto witness=brief?ui::CaptureOriginalPcOwner(*brief,read):std::nullopt;
  if(!witness)return fail();
  g_frontend_notification.brief=*witness;
  if(!PaintFrontendNotification(scratch,read))return fail();
  // Restore request bytes independently of any native text scratch use.
  if(scratch.WriteNotificationRequest(request)!=address)return fail();
  const std::array<uint32_t,2> initialize{id->object,address};
  if(!scratch.Invoke(ui::kNotificationInitialize,initialize))return fail();
  g_frontend_notification.initialized=true;
  if(!g_frontend_notification.RequestOwned(read))return fail();
  // Initialization can rebuild Brief; the request is already real.
  if(!g_frontend_notification.Owned(read) && !PaintFrontendNotification(scratch,read))
    REXLOG_WARN("[HULK/FRONTEND-EXIT] initialized request retained; Brief repaint deferred");
  const auto reply=ui::ReadOriginalNotificationReply(id->object,read);
  if(!reply || reply->responded || reply->closing || reply->callback_called)return fail();
  REXLOG_INFO("[HULK/FRONTEND-EXIT] original EIUINotification initialized owner=0x{:08X}",id->object);
  if(std::getenv("HULK_QA_CAPTURE_DIR"))
    REXLOG_INFO("[HULK/QA-FRONTEND] mode=confirm yes={}",g_frontend_exit_state.Yes());
  return true;
}
template<class Read>
bool CompleteFrontendNotification(PcMenuGuestScratch& scratch,Read& read,
    std::optional<bool> explicit_accept,bool update_now=true) {
  const auto fail=[&](const char* stage) {
    if(explicit_accept)
      REXLOG_WARN("[HULK/FRONTEND-EXIT] response rejected stage={} yes={}",stage,*explicit_accept);
    return false;
  };
  if(!g_frontend_notification.RequestOwned(read))return fail("request-owner");
  const uint32_t object=g_frontend_notification.Object();
  auto reply=ui::ReadOriginalNotificationReply(object,read);
  if(!reply)return fail("read-response");
  std::optional<bool> issued;
  if(explicit_accept && !reply->responded) {
    issued=explicit_accept;
    if(!scratch.Invoke(*issued?ui::kNotificationAccept:ui::kNotificationDecline,
        std::span<const uint32_t>{}) || !g_frontend_notification.RequestOwned(read))return fail("native-response");
    reply=ui::ReadOriginalNotificationReply(object,read);
  }
  if(!reply || !ui::OriginalNotificationMayDeliver(*reply))return fail("response-not-ready");
  if(!ui::OriginalNotificationResponseMatches(*reply,issued))return fail("response-mismatch");
  // Commit using the original one-shot callback guard before dispatching
  // the PC-only host response. The guest callback is deliberately null.
  const uint32_t result=reply->result;
  const std::array<uint32_t,1> args{object};
  if(!scratch.Invoke(ui::kNotificationCommitResponse,args) ||
      !g_frontend_notification.RequestOwned(read))return fail("commit-owner");
  reply=ui::ReadOriginalNotificationReply(object,read);
  if(!reply || !ui::OriginalNotificationCommitted(*reply,result))return fail("commit-flags");
  REXLOG_INFO("[HULK/FRONTEND-EXIT] original response committed result={}",result);
  // Original update owns cleanup after the committed response.
  if(result==0u) {
    if(hulk::GameWindowRequestClose())
      REXLOG_INFO("[HULK/FRONTEND-EXIT] confirmed Windows close");
    else REXLOG_WARN("[HULK/FRONTEND-EXIT] window close unavailable");
  }
  if(update_now)(void)scratch.Invoke(ui::kNotificationUpdate,std::span<const uint32_t>{});
  g_frontend_notification={};
  g_frontend_exit_state.Reset();
  return true;
}
void ForgetFrontendExit() noexcept {
  g_pending_frontend_exit={};
  g_frontend_title_retry_until=g_frontend_title_retry_next=0;
  g_frontend_exit_view.Discard();g_frontend_exit_state.Reset();
  g_frontend_notification={};
  g_frontend_exit_edges.Reset();g_frontend_exit_base=nullptr;g_frontend_exit_release=false;
  ResetFrontendPointer();
}
template<class Read>
void RestoreFrontendExit(PcMenuGuestScratch& scratch,Read& read) {
  if(g_frontend_notification.Object())
    DiscardFrontendNotification(scratch,read);
  auto paint=[&](uint32_t object,std::span<const uint16_t> v){return scratch.PaintWide(object,v,read);};
  auto hide=[&](uint32_t object,bool value){return scratch.SetTextHidden(object,value,read);};
  if(scratch.stack)try{(void)g_frontend_exit_view.Restore(read,paint,hide);}catch(...){}
  ForgetFrontendExit();
}
template<class Read>
bool PaintFrontendExit(PcMenuGuestScratch& scratch,Read& read) {
  auto paint=[&](uint32_t object,std::span<const uint16_t> v){return scratch.PaintWide(object,v,read);};
  auto hide=[&](uint32_t object,bool value){return scratch.SetTextHidden(object,value,read);};
  if(scratch.stack && g_frontend_exit_view.Show(g_frontend_exit_state,read,paint,hide)) {
    // Record only a successful original widget mutation, not an expected
    // event or a synthetic QA menu. GPU readback remains a separate gate.
    if(std::getenv("HULK_QA_CAPTURE_DIR"))
      REXLOG_INFO("[HULK/QA-FRONTEND] mode={} yes={}",
          g_frontend_exit_state.Mode()==ui::FrontendExitMode::Confirm?"confirm":"title",
          g_frontend_exit_state.Yes());
    return true;
  }
  RestoreFrontendExit(scratch,read);return false;
}
template<class Read>
bool ApplyFrontendExitDecision(const ui::FrontendExitDecision& decision,
    PcMenuGuestScratch& scratch,Read& read) {
  if(g_frontend_notification.Object()) {
    if(g_frontend_exit_state.Mode()==ui::FrontendExitMode::Confirm) {
      if(decision.repaint && !PaintFrontendNotification(scratch,read)) {
        if(g_frontend_notification.RequestOwned(read)) {
          REXLOG_WARN("[HULK/FRONTEND-EXIT] Brief repaint deferred; request retained");
        } else {
          DiscardFrontendNotification(scratch,read);g_frontend_exit_state.Reset();
          (void)PaintFrontendExit(scratch,read);
        }
      }
      return decision.consume;
    }
    if(!CompleteFrontendNotification(scratch,read,decision.close)) {
      DiscardFrontendNotification(scratch,read);g_frontend_exit_state.Reset();
    }
    (void)PaintFrontendExit(scratch,read);
    return true;
  }
  if(g_frontend_exit_state.Mode()==ui::FrontendExitMode::Confirm) {
    if(!OpenFrontendNotification(scratch,read)) {
      REXLOG_WARN("[HULK/FRONTEND-EXIT] original Notification unavailable; no footer fallback");
      g_frontend_exit_state.Reset();(void)PaintFrontendExit(scratch,read);
    }
    return decision.consume;
  }
  if(decision.repaint && !PaintFrontendExit(scratch,read))return true;
  return decision.consume;
}
template<class Read>
bool TryAttachOriginalFrontendTitle(PcMenuGuestScratch& scratch,uint32_t root,Read& read) {
  if(!scratch.stack || g_frontend_exit_view.Owner()!=root ||
     !g_frontend_exit_view.Owned(read))return false;
  if(g_frontend_exit_view.HasTitleRow())return true;
  auto invoke=[&](uint32_t a,std::span<const uint32_t> args){return scratch.Invoke(a,args);};
  ui::OriginalWidgetApi api(read,invoke,true);
  if(!api.Verified())return false;
  auto find=[&](uint32_t p,uint32_t sym){return api.Find(p,sym);};
  auto hidden=[&](uint32_t object){return scratch.Hidden(object,read);};
  // A previous creation can have returned before its authored children
  // became readable. Reuse the exact attached row before creating one.
  auto row=find(root,ui::WidgetSymbol("NativePC_ExitChoice"));
  if(!row) {
    ui::OriginalWidgetApi creator(read,invoke,false);
    if(!creator.Verified())return false;
    row=creator.CreateFrontendExitRow(root,scratch.FrontendTitleOrientation(root,read));
  }
  if(!row || !g_frontend_exit_view.AttachTitle(*row,read,find,hidden))return false;
  g_frontend_title_retry_until=g_frontend_title_retry_next=0;
  REXLOG_INFO("[HULK/FRONTEND-EXIT] independent EoR title widget attached root=0x{:08X} row=0x{:08X}",root,row->object);
  return true;
}

template<class Read,class Api>
bool PaintOriginalPcSettingsVisual(PcMenuGuestScratch& scratch,Api& api,
    uint32_t root,uint32_t row,const ui::PcMenuVisual& frame,Read& read) {
  auto find=[&](uint32_t p,uint32_t sym){return api.Find(p,sym);};
  auto paint_text=[&](uint32_t obj,std::span<const uint16_t> v){return scratch.PaintWide(obj,v,read);};
  auto hide=[&](uint32_t obj,bool v){return scratch.SetTextHidden(obj,v,read);};
  // Original setters can synchronously replace a page or its header.
  // Pin the root, StorageOption row and text child before any mutation.
  const auto root_id=ui::ReadOriginalWidget(root,read);
  const auto row_id=ui::ReadOriginalWidget(row,read);
  if(!root_id || !row_id || row_id->parent!=root ||
     row_id->symbol!=ui::WidgetSymbol("StorageOption") ||
     row_id->definition!=ui::kMenuItemTemplate ||
     (root_id->definition!=ui::kSettingsDefinition &&
      root_id->definition!=ui::kFrontendSettingsDefinition))return false;
  const auto root_owner=ui::CaptureOriginalPcOwner(*root_id,read);
  const auto row_owner=ui::CaptureOriginalPcOwner(*row_id,read);
  const auto text_id=api.Find(row,ui::kTextChild);
  if(!root_owner || !row_owner || !text_id || text_id->parent!=row ||
     text_id->definition!=ui::kTextTemplate)return false;
  const auto text_owner=ui::CaptureOriginalPcOwner(*text_id,read);
  if(!text_owner)return false;
  const auto owned=[&] {
    return ui::OriginalPcOwnerStillOwned(*root_owner,read) &&
        ui::OriginalPcOwnerStillOwned(*row_owner,read) &&
        ui::OriginalPcOwnerStillOwned(*text_owner,read);
  };
  const auto paint_header=[&](std::string_view label) {
    const auto desired=ui::NativePcMenuAscii(label);
    return desired && ui::WriteStillOwnedPcWidget(owned,[&] {
      return ui::PaintOriginalPcTextIfChanged(text_owner->id.object,*desired,read,paint_text);
    });
  };
  if(!owned())return false;
  if(!frame.count) {
    if(g_original_pc_page_view.Active()) {
      if(!g_original_pc_page_view.OwnerStillLive(read))
        g_original_pc_page_view.Discard();
      else if(!g_original_pc_page_view.RestoreOwned(read,paint_text,hide))
        return false;
    }
    return paint_header(frame.title);
  }
  // Retire a prior root before switching to the next expanded
  // page. A destroyed old root cannot block current settings.
  if(g_original_pc_page_view.Active() && !g_original_pc_page_view.OwnerStillLive(read))
    g_original_pc_page_view.Discard();
  // Report the exact rejected witness once per distinct failure, rather
  // than silently treating the compact row as a full native page.
  static thread_local uint32_t last_failed_root=0;
  static thread_local const char* last_failure=nullptr;
  static thread_local size_t last_failed_slot=ui::kNativePcPageRows;
  if(g_original_pc_page_view.Show(root,frame,read,find,paint_text,hide)) {
    last_failed_root=0;last_failure=nullptr;last_failed_slot=ui::kNativePcPageRows;
    if(!paint_header(frame.title)) {
      // The expanded rows and header are one logical menu publication.
      // Restore still-authenticated rows if the header setter fails.
      if(g_original_pc_page_view.OwnerStillLive(read))
        (void)g_original_pc_page_view.RestoreOwned(read,paint_text,hide);
      else g_original_pc_page_view.Discard();
      return false;
    }
    if(std::getenv("HULK_QA_CAPTURE_DIR"))
      REXLOG_INFO("[HULK/QA-PC-PAGE] title={} rows={}",frame.title,frame.count);
    return true;
  }
  const auto reason=g_original_pc_page_view.LastFailure();
  const auto slot=g_original_pc_page_view.LastFailureSlot();
  if(last_failed_root!=root || last_failure!=reason || last_failed_slot!=slot) {
    REXLOG_WARN("[HULK/ORIGINAL-PC-MENU] expanded view rejected root=0x{:08X} reason={} slot={} (7 means page-level)",
                root,reason,slot);
    last_failed_root=root;last_failure=reason;last_failed_slot=slot;
  }
  // A complete native row census is required for the expanded view.
  // Keep the existing single-row PC interface when the live layout differs.
  if(g_original_pc_page_view.Active() &&
     !g_original_pc_page_view.RestoreOwned(read,paint_text,hide))return false;
  return paint_header(frame.compact);
}
template<class Read>
bool TickOriginalPcSettingsEscape(PPCContext& ctx,uint8_t* base,bool keyboard_allowed,Read& read,
    hulk::input::MenuPollSnapshot& snapshot) {
  auto& shortcut=g_pc_settings_shortcut;
  const auto down=[](int vk){return (GetAsyncKeyState(vk)&0x8000)!=0;};
  const bool focused=keyboard_allowed && !down(VK_MENU) && !down(VK_CONTROL);
  const bool held=down(VK_ESCAPE);
  bool active=g_original_pc_storage_menu.HasOpenPage() && shortcut.base==base &&
      g_original_pc_storage_menu.Owns(shortcut.root.id.object,shortcut.row.id.object);
  if(active) {
    const auto flags=ui::WidgetWord(shortcut.root.id.object,16,read);
    active=flags && !(*flags&0x20000000u) &&
        ui::OriginalPcOwnerStillOwned(shortcut.root,read) &&
        ui::OriginalPcOwnerStillOwned(shortcut.row,read);
    if(!active) {shortcut={};g_original_pc_storage_menu.Leave();}
  }
  // Only query the original VM when a press may require a PC action.
  // A neutral sample still arms the edge detector.
  if(!active || !focused || (!held && !snapshot.pause))
    return g_pc_settings_escape_edges.PollMessages(active,focused,held,false).consume;
  const auto unowned_press=[&](bool restore_failed=false) {
    // Preserve suppression of a previously consumed held key, but never
    // steal a fresh retail Escape when ownership cannot be established.
    const auto previous=g_pc_settings_escape_edges.PollMessages(false,focused,held,false);
    if(restore_failed || previous.consume) {
      (void)snapshot.TakePause();return true;
    }
    return false;
  };
  try {
    PcDispatchScope scope;PcMenuGuestScratch scratch(ctx,base);
    if(!scratch.stack || !ui::VerifySettingsEventAbi(read))return unowned_press();
    auto invoke=[&](uint32_t a,std::span<const uint32_t> args){return scratch.Invoke(a,args);};
    ui::OriginalWidgetApi api(read,invoke,true);
    if(!api.Verified())return unowned_press();
    const auto root=shortcut.root.id.object,row=shortcut.row.id.object;
    const auto entry=api.Find(root,ui::WidgetSymbol("StorageOption"));
    if(!entry || entry->object!=row || entry->definition!=ui::kMenuItemTemplate)
      return unowned_press();
    const auto selector=api.Find(row,ui::kSelectorChild);
    // The root and exact StorageOption owner were independently verified
    // above. Match the ordinary VM event path: the row's optional Hidden
    // field is not required, but its actual Selector must be readable.
    const auto row_visible_sample=scratch.Hidden(row,read);
    const auto selector_hidden=selector && selector->parent==row?
        scratch.Hidden(selector->object,read):std::nullopt;
    // FindChild/Hidden are original VM calls. Revalidate the root and
    // row after them before consuming the host's queued Escape.
    if(!ui::OriginalPcOwnerStillOwned(shortcut.root,read) ||
       !ui::OriginalPcOwnerStillOwned(shortcut.row,read))return unowned_press();
    const auto visibility=ui::ClassifyPcSettingsFocus(row_visible_sample,selector_hidden,true);
    auto paint=[&](const ui::PcMenuVisual& frame) {
      return PaintOriginalPcSettingsVisual(scratch,api,root,row,frame,read);
    };
    if(visibility==ui::PcSettingsFocus::Lost)
      return unowned_press(g_original_pc_storage_menu.ReleaseFocus(root,row,paint));
    if(visibility!=ui::PcSettingsFocus::Owned)return unowned_press();
    // Focus and ownership were established in this same game-thread VM
    // call. Do not query the selector twice or dequeue before the proof.
    const bool queued=snapshot.TakePause();
    const auto decision=g_pc_settings_escape_edges.PollMessages(true,focused,held,queued);
    if(decision.back) {
      ResetPcSettingsPointer(true);
      // Settings navigation has no desktop-exit permission, including
      // the Escape shortcut's category repaint.
      (void)g_original_pc_storage_menu.Escape(root,row,paint);
    }
    return decision.consume;
  } catch(...) {
    return unowned_press();
  }
}
// A retail method may be called through an inline/direct VM route which
// never visits the bool event wrapper. On a verified visible PC row,
// consume the actual Win32 action before serializing legacy controller
// bits; the same settings model and persistence code execute here.
template<class Read>
bool TickOriginalPcSettingsKeys(PPCContext& ctx,uint8_t* base,bool keyboard_allowed,Read& read,
    const hulk::input::MenuPollSnapshot& snapshot) {
  using namespace hulk::input;
  constexpr uint32_t actions=Space|Enter|Up|Down|Left|Right|E|MouseRight|MouseLeft;
  const bool focused=keyboard_allowed && !(GetAsyncKeyState(VK_MENU)&0x8000) &&
      !(GetAsyncKeyState(VK_CONTROL)&0x8000);
  const uint32_t held=focused?hulk::NativeInputPcMenuHeld()&actions:0u;
  const uint32_t queued=focused?snapshot.actions&actions:0u;
  const uint32_t mouse_held=focused?hulk::NativeInputPcMenuMouseHeld()&actions:0u;
  const auto edges=g_pc_settings_key_edges.PollMenu(mouse_held,focused,queued);
  if(!focused){g_pc_settings_key_release=false;ResetPcSettingsPointer(true);return false;}
  if(g_pc_settings_key_release) {
    if(held){ResetPcSettingsPointer(true);return true;}
    g_pc_settings_key_release=false;
  }
  const auto& shortcut=g_pc_settings_shortcut;
  if(shortcut.base!=base || !g_original_pc_storage_menu.Owns(shortcut.root.id.object,shortcut.row.id.object)) {
    ResetPcSettingsPointer(true);return false;
  }
  const bool expanded=g_original_pc_storage_menu.HasOpenPage();
  const bool confirm_held=(held&(Space|Enter))!=0u;
  // Keep the compact original StorageOption row pointer-accessible even
  // before the first click. Refresh only while its exact owner is still live.
  if(!expanded) {
    const auto flags=ui::WidgetWord(shortcut.root.id.object,16,read);
    if(!flags || (*flags&0x20000000u) ||
       !ui::OriginalPcOwnerStillOwned(shortcut.root,read) ||
       !ui::OriginalPcOwnerStillOwned(shortcut.row,read)) {
      ResetPcSettingsPointer(true);return false;
    }
    const auto now=static_cast<uint64_t>(GetTickCount64());
    if(now>=g_pc_settings_pointer_next) {
      hulk::NativeInputSetMenuPointerActive(true);
      g_pc_settings_pointer_next=now+100u;
    }
  }
  if(!ui::PcSettingsNeedsKeyInspection(expanded,(edges&(Space|Enter))!=0u,confirm_held) && !(edges&MouseLeft))return false;
  try {
    const auto root=shortcut.root.id.object,row=shortcut.row.id.object;
    const auto flags=ui::WidgetWord(root,16,read);
    if(!flags || (*flags&0x20000000u) ||
       !ui::OriginalPcOwnerStillOwned(shortcut.root,read) ||
       !ui::OriginalPcOwnerStillOwned(shortcut.row,read) ||
       ui::WidgetWord(ui::kNotificationActive,0,read)!=0u)return false;
    PcDispatchScope scope;PcMenuGuestScratch scratch(ctx,base);
    if(!scratch.stack || !ui::VerifySettingsEventAbi(read))return false;
    auto invoke=[&](uint32_t a,std::span<const uint32_t> args){return scratch.Invoke(a,args);};
    ui::OriginalWidgetApi api(read,invoke,true);
    if(!api.Verified())return false;
    const auto entry=api.Find(root,ui::WidgetSymbol("StorageOption"));
    if(!entry || entry->object!=row || entry->parent!=root || entry->definition!=ui::kMenuItemTemplate)return false;
    const auto selector=api.Find(row,ui::kSelectorChild);
    const auto row_hidden=scratch.Hidden(row,read);
    const auto selector_hidden=selector && selector->parent==row?scratch.Hidden(selector->object,read):std::nullopt;
    if(!ui::OriginalPcOwnerStillOwned(shortcut.root,read) ||
       !ui::OriginalPcOwnerStillOwned(shortcut.row,read))return false;
    const auto visibility=ui::ClassifyPcSettingsFocus(row_hidden,selector_hidden,true);
    if(expanded && visibility==ui::PcSettingsFocus::Lost) {
      auto restore=[&](const ui::PcMenuVisual& frame) {
        return PaintOriginalPcSettingsVisual(scratch,api,root,row,frame,read);
      };
      ResetPcSettingsPointer(true);
      return g_original_pc_storage_menu.ReleaseFocus(root,row,restore);
    }
    if(visibility!=ui::PcSettingsFocus::Owned)return false;
    // A simultaneous direction edge cannot authorize the legacy confirm.
    if(!expanded && !(edges&(Space|Enter)) && !(edges&MouseLeft))
      return ui::PcSettingsConsumeIdleKeys(expanded,confirm_held,visibility);
    ui::PcEvent event=ui::PcEvent::None;
    const uint32_t keyboard_edges=edges&(Space|Enter|Up|Down|Left|Right|E|MouseRight);
    if(keyboard_edges)ResetPcSettingsPointer(true);
    else if(expanded && g_original_pc_page_view.Active()) {
      float x=0,y=0;
      if(hulk::GameWindowNativeMenuPointer(x,y)) {
        const ui::UiPoint point{x,y};
        const uint64_t now=static_cast<uint64_t>(GetTickCount64());
        const bool moved=g_pc_settings_pointer_last &&
            (std::abs(point.x-g_pc_settings_pointer_last->x)>0.0004f ||
             std::abs(point.y-g_pc_settings_pointer_last->y)>0.0004f);
        const bool clicked=(edges&MouseLeft)!=0u;
        const bool sample_due=now>=g_pc_settings_pointer_next || moved || clicked;
        g_pc_settings_pointer_last=point;
        if(sample_due) {
          g_pc_settings_pointer_next=now+24u;
          const size_t visible_rows=g_original_pc_storage_menu.VisibleRowCount();
          const auto regions=g_original_pc_page_view.NativeHitRegions(visible_rows,read);
          if(regions && visible_rows>0u && visible_rows<=ui::kNativePcPageRows) {
            const auto hit=ui::HitNativeUiRows(*regions,point);
            const bool changed=hit!=g_pc_settings_pointer_hit;
            if(moved || clicked)g_pc_settings_pointer_keyboard=false;
            hulk::NativeInputSetMenuPointerActive(true);
            if(!g_pc_settings_pointer_keyboard && (moved || changed || clicked)) {
              if(hit && *hit<visible_rows)
                g_pc_settings_pointer.Request(*hit,visible_rows,clicked,now);
              else g_pc_settings_pointer.Reset();
            }
            g_pc_settings_pointer_hit=hit;
            const auto nav=g_pc_settings_pointer.Poll(
                g_original_pc_storage_menu.VisibleCursor(),now);
            switch(nav.pulse) {
              case ui::PointerPulse::Previous:event=ui::PcEvent::Up;break;
              case ui::PointerPulse::Next:event=ui::PcEvent::Down;break;
              case ui::PointerPulse::Select:event=ui::PcEvent::Select;break;
              default:break;
            }
            if(event==ui::PcEvent::Select) {
              g_pc_settings_pointer.Reset();
              g_pc_settings_pointer_hit.reset();
            }
          } else ResetPcSettingsPointer(true);
        }
      } else ResetPcSettingsPointer(true);
    } else ResetPcSettingsPointer(true);
    // The compact StorageOption entry is a single original EoR text widget.
    // Only a click inside its live projected quad can open the PC categories.
    if(event==ui::PcEvent::None && !expanded && (edges&MouseLeft) && !keyboard_edges) {
      float x=0,y=0;
      const auto label=api.Find(row,ui::kTextChild);
      if(label && label->parent==row && label->definition==ui::kTextTemplate &&
         ui::VerifyNativeUiProjectionAbi(read) &&
         ui::ReadOriginalPcTextHidden(label->object,read)==std::optional<bool>{false}) {
        const auto camera=ui::ReadOriginalUiCamera(root,read);
        if(camera && hulk::GameWindowNativeMenuPointer(x,y)) {
          const auto box=ui::ReadOriginalUiTextBox(label->object,*camera,read);
          if(box && box->Contains({x,y}))event=ui::PcEvent::Select;
        }
      }
      if(event==ui::PcEvent::Select) {
        ResetPcSettingsPointer(false);
        hulk::NativeInputSetMenuPointerActive(true);
      }
    }
    // A click outside StorageOption belongs to this menu owner, not combat.
    if(event==ui::PcEvent::None && !expanded && (edges&MouseLeft) && !keyboard_edges)
      return true;
    if(event==ui::PcEvent::None) {
      if(expanded && (edges&(E|MouseRight)))event=ui::PcEvent::Back;
      else if(edges&(Space|Enter))event=ui::PcEvent::Select;
      else if(edges&Up)event=ui::PcEvent::Up;
      else if(edges&Down)event=ui::PcEvent::Down;
      else if(edges&Left)event=ui::PcEvent::Decrease;
      else if(edges&Right)event=ui::PcEvent::Increase;
    }
    if(event==ui::PcEvent::None)
      return ui::PcSettingsConsumeIdleKeys(expanded,confirm_held,visibility);
    auto paint=[&](const ui::PcMenuVisual& frame){
      return PaintOriginalPcSettingsVisual(scratch,api,root,row,frame,read);
    };
    const bool consumed=g_original_pc_storage_menu.Handle(root,row,event,true,paint,
      [](std::string_view key){
        if(key=="display_mode")return std::string(display::HostDisplayModeName(
            rex::cvar::GetValueByName("fullscreen"),rex::cvar::GetValueByName("fullscreen_exclusive")));
        if(key=="window_size"){
          const auto w=rex::cvar::Query<int32_t>("window_width"),h=rex::cvar::Query<int32_t>("window_height");
          return w>0 && h>0?std::to_string(w)+"x"+std::to_string(h):std::string{"0x0"};
        }
        return rex::cvar::GetValueByName(std::string(key));
      },
      [](std::string_view key,std::string_view value){
        const auto result=options::CommitOriginalPcMenuValue(key,value,[](std::string_view k,std::string_view v){
          if(k=="display_mode")return hulk::xexrecomp::ApplyNativePcOption(k,v);
          const bool stored=rex::cvar::SetFlagByName(k,v);
          return stored&&hulk::xexrecomp::ApplyNativePcOption(k,v);});
        if(result.persisted && key=="window_size")(void)hulk::GameWindowQueueResolution(value);
        return result;
      },[](std::string_view current,bool forward){return hulk::GameWindowNextResolution(current,forward);},
      [](std::string_view value){return hulk::GameWindowResolutionPending(value);});
    if(consumed && event==ui::PcEvent::Back)ResetPcSettingsPointer(true);
    if(consumed) {
      // A held confirmation/back must not leak into StorageOption after
      // the PC page changes or fails to repaint.
      g_pc_settings_key_release=held!=0u && !g_original_pc_storage_menu.HasOpenPage();
      REXLOG_INFO("[HULK/ORIGINAL-PC-MENU] native host action={} expanded={}",
          static_cast<unsigned>(event),g_original_pc_storage_menu.HasOpenPage());
    }
    return consumed || expanded;
  } catch(...) {return false;}
}
template<class Read>
void RetryOriginalPcSettingsEntry(PPCContext& ctx,uint8_t* base,Read& read) {
  auto& candidate=g_pending_pc_settings;
  if(!candidate.base)return;
  const auto now=GetTickCount64();
  const auto root=candidate.owner.id.object;
  if(now>candidate.expires) {
    REXLOG_WARN("[HULK/ORIGINAL-PC-MENU] native settings recovery expired root=0x{:08X} required_state=0x{:08X}",
                root,candidate.required_state.value_or(0u));
    candidate={};return;
  }
  if(candidate.base!=base) {candidate={};return;}
  if(now<candidate.next)return;
  candidate.next=now+100u;
  if(!ui::OriginalPcOwnerStillOwned(candidate.owner,read)) {
    candidate={};return;
  }
  // StateEnter/state_r may precede the original page's enable animation.
  // A verified but disabled owner is not a destroyed owner. Preserve
  // the original deadline and retry only after the genuine flag clears.
  const auto flags=ui::WidgetWord(root,16,read);
  if(!flags || (*flags&0x20000000u))return;
  if(g_original_pc_page_view.Active() && !g_original_pc_page_view.OwnerStillLive(read))
    g_original_pc_page_view.Discard();
  if(!source_fields::OriginalSettingsRecoveryStateAllowed(candidate.required_state,
      source_fields::ReadOriginalCommittedState(root,[&](uint32_t a){return ui::WidgetWord(a,0,read);})))return;
  PcDispatchScope scope;
  PcMenuGuestScratch scratch(ctx,base);
  if(!scratch.stack || !ui::VerifySettingsEventAbi(read))return;
  auto invoke=[&](uint32_t a,std::span<const uint32_t> args){return scratch.Invoke(a,args);};
  ui::OriginalWidgetApi api(read,invoke,true);
  if(!api.Verified())return;
  const auto row=api.Find(root,ui::WidgetSymbol("StorageOption"));
  if(!row || row->definition!=ui::kMenuItemTemplate ||
     scratch.Hidden(row->object,read)==std::optional<bool>{true})return;
  // A deferred retry of an already installed entry must not restore and
  // hide the page the player is currently navigating.
  const auto& installed=g_pc_settings_shortcut;
  if(g_original_pc_storage_menu.Owns(root,row->object) && installed.base==base &&
     installed.root.id.object==root && installed.row.id.object==row->object &&
     ui::OriginalPcOwnerStillOwned(installed.root,read) &&
     ui::OriginalPcOwnerStillOwned(installed.row,read)) {candidate={};return;}
  if(g_original_pc_page_view.Active()) {
    auto paint=[&](uint32_t obj,std::span<const uint16_t> v){return scratch.PaintWide(obj,v,read);};
    auto hide=[&](uint32_t obj,bool v){return scratch.SetTextHidden(obj,v,read);};
    if(!g_original_pc_page_view.RestoreOwned(read,paint,hide))return;
  }
  auto paint=[&](const ui::PcMenuVisual& frame){
    return PaintOriginalPcSettingsVisual(scratch,api,root,row->object,frame,read);
  };
  if(InstallOriginalPcSettingsShortcut(base,root,*row,read,paint)) {
    candidate={};
    REXLOG_INFO("[HULK/ORIGINAL-PC-MENU] native PC settings entry recovered root=0x{:08X} row=0x{:08X}",root,row->object);
  }
}
template<class Read>
bool InstallOriginalFrontendExit(PPCContext& ctx,uint8_t* base,uint32_t root,Read& read,bool recovering) {
  PcMenuGuestScratch scratch(ctx,base);
  if(!scratch.stack || !source_fields::OriginalFrontendExitStateAllowed(
      source_fields::ReadOriginalCommittedState(root,[&](uint32_t a){return ui::WidgetWord(a,0,read);})))return false;
      auto invoke=[&](uint32_t a,std::span<const uint32_t> args){return scratch.Invoke(a,args);};
      ui::OriginalWidgetApi api(read,invoke,true);
      auto find=[&](uint32_t p,uint32_t sym){return api.Find(p,sym);};
      if(!api.Verified())return false;
      if(recovering) {
        // The three visible authored rows distinguish the active title
        // layout from the other states of the same FrontendMenu class.
        for(const char* name:{"AnimTextTitle","ExtrasChoice","SettingsChoice"}) {
          const auto choice=find(root,ui::WidgetSymbol(name));
          if(!choice || choice->definition!=ui::kFrontendChoiceDefinition)return false;
          const auto text=find(choice->object,ui::WidgetSymbol("MenuTextTitle"));
          if(!text || ui::ReadOriginalPcTextHidden(text->object,read)!=std::optional<bool>{false})return false;
        }
      }
      if(!g_frontend_exit_view.Capture(root,read,find))return false;
      g_pending_frontend_exit={};
      g_frontend_exit_base=base;g_frontend_exit_state.Reset();g_frontend_exit_edges.Reset();
      // While the real title row is pending, leave the authored footer
      // and original input untouched. The retry below owns this session.
      if(!TryAttachOriginalFrontendTitle(scratch,root,read)) {
        const auto now=GetTickCount64();
        g_frontend_title_retry_until=now+3000u;
        g_frontend_title_retry_next=now+100u;
        return true;
      }
      if(!PaintFrontendExit(scratch,read))return false;
      REXLOG_INFO("[HULK/FRONTEND-EXIT] original SinglePlayer title text installed root=0x{:08X} recovered={}",root,recovering);
      return true;
}
template<class Read>
bool DispatchFrontendExit(PPCContext& ctx,uint8_t* base,PPCFunc* original,bool direct_method,Read& read) {
  const uint32_t root=ctx.r3.u32,context=ctx.r4.u32;
  const auto event=ui::CaptureOriginalFrontendEvent(root,context,read);
  if(event==ui::FrontendEvent::None)return false;
  if(direct_method && !ui::VerifyDirectSettingsMethodAbi(read))return false;
  if(event==ui::FrontendEvent::Enter) {
    if(g_frontend_exit_base==base && g_frontend_notification.RequestOwned(read)) {
      // A real pending modal owns its response even during re-entry of
      // the title page. Let the original StateEnter run, but never
      // cancel the active request merely to recreate the title text.
      PcDispatchScope scope;(*original)(ctx,base);return true;
    }
    if(g_frontend_exit_view.Owner()) {
      PcDispatchScope scope;
      PcMenuGuestScratch scratch(ctx,base);
      if(g_frontend_exit_base==base)RestoreFrontendExit(scratch,read);else ForgetFrontendExit();
    }
    {PcDispatchScope scope;(*original)(ctx,base);}
    if(!ui::OriginalSettingsEntrySucceeded(direct_method,ctx.r3.u32))return true;
    // The original frontend entry and the added PC Exit widget are two
    // independent milestones. Keep the real owner visible to private QA
    // even if the additional widget cannot be installed.
    if(std::getenv("HULK_QA_CAPTURE_DIR"))
      REXLOG_INFO("[HULK/QA-FRONTEND-OWNER] state=entered");
    try {
      PcDispatchScope scope;
      if(!InstallOriginalFrontendExit(ctx,base,root,read,false))
        QueueOriginalFrontendExit(base,root,read);
    } catch(...) {
      PcDispatchScope scope;PcMenuGuestScratch scratch(ctx,base);RestoreFrontendExit(scratch,read);
      // Re-acquire the original live object, not the failed widget view.
      try {QueueOriginalFrontendExit(base,root,read);}catch(...){}
    }
    return true;
  }
  if(event==ui::FrontendEvent::Leave) {
    if(g_pending_frontend_exit.base==base && g_pending_frontend_exit.owner.id.object==root)
      g_pending_frontend_exit={};
    if(std::getenv("HULK_QA_CAPTURE_DIR"))
      REXLOG_INFO("[HULK/QA-FRONTEND-OWNER] state=left");
  }
  if(g_frontend_exit_base!=base || g_frontend_exit_view.Owner()!=root)return false;
  if(event==ui::FrontendEvent::Leave) {
    // A modal owns its input independently of the title page. Preserve
    // the active, authenticated request through the original StateExit;
    // it is retired by its own response/manager, not the hidden title.
    if(g_frontend_notification.RequestOwned(read))return false;
    PcDispatchScope scope;PcMenuGuestScratch scratch(ctx,base);RestoreFrontendExit(scratch,read);
    return false; // preserve the original return object and state transition
  }
  if(direct_method || !g_frontend_exit_view.HasTitleRow())return false;
  // Never synthesize a reference-counted VM result or select an invisible row.
  try {
    PcDispatchScope scope;PcMenuGuestScratch scratch(ctx,base);
    const bool owned_modal=g_frontend_exit_state.Mode()==ui::FrontendExitMode::Confirm &&
        g_frontend_notification.RequestOwned(read);
    if(!scratch.stack || (!owned_modal && (!g_frontend_exit_view.Owned(read) ||
       !source_fields::OriginalFrontendExitStateAllowed(source_fields::ReadOriginalCommittedState(
           root,[&](uint32_t a){return ui::WidgetWord(a,0,read);})))) ) {
      if(scratch.stack && g_frontend_notification.Object())DiscardFrontendNotification(scratch,read);
      ForgetFrontendExit();return false;
    }
    const std::array<uint32_t,2> lookup{root,context};
    const auto method=scratch.Invoke(0x825B9528u,lookup);
    if(!method || !*method || !scratch.BindOwner(context,root))return false;
    auto invoke=[&](uint32_t a,std::span<const uint32_t> args){return scratch.Invoke(a,args);};
    ui::OriginalWidgetApi api(read,invoke,true);
    if(!api.Verified())return false;
    auto find=[&](uint32_t p,uint32_t sym){return api.Find(p,sym);};
    auto hidden=[&](uint32_t obj){return scratch.Hidden(obj,read);};
    const auto boundary=g_frontend_exit_state.Mode()==ui::FrontendExitMode::Idle?
      ui::OriginalFrontendBoundary(root,find,hidden):ui::FrontendBoundary::None;
    const auto decision=g_frontend_exit_state.Handle(event,boundary);
    if(ApplyFrontendExitDecision(decision,scratch,read)){ctx.r3.u64=1;return true;}
    // The stock Select may initiate an animation/state transition before
    // StateExit executes. Remove the host exit entry before that action.
    if(event==ui::FrontendEvent::Select)RestoreFrontendExit(scratch,read);
    return false;
  } catch(...) {
    PcDispatchScope scope;PcMenuGuestScratch scratch(ctx,base);
    const bool owned_action=g_frontend_exit_state.Mode()!=ui::FrontendExitMode::Idle;
    RestoreFrontendExit(scratch,read);
    if(owned_action){ctx.r3.u64=1;return true;}
    return false;
  }
}
#endif
} // namespace

// The real notification manager can consume a mouse/VM reply between
// two Win32 input polls. Its callback is null for our desktop request,
// so the host must observe the proven response BEFORE retail Update
// commits and destroys it. The original Update still executes once with
// its original PPC context. Nested host-initiated updates are not hooked.
void DispatchOriginalNotificationUpdate(PPCContext& ctx,uint8_t* base,PPCFunc* original) {
#ifdef _WIN32
  bool completed=false;
  if(!g_pc_menu_dispatching && base && g_frontend_exit_base==base &&
     g_frontend_exit_state.Mode()==ui::FrontendExitMode::Confirm &&
     g_frontend_notification.initialized) {
    const auto read=[&](uint32_t a,uint8_t* b,size_t n) {
      return ReadGuest(base,a,reinterpret_cast<std::byte*>(b),n);
    };
    try {
      if(g_frontend_notification.RequestOwned(read)) {
        const auto reply=ui::ReadOriginalNotificationReply(g_frontend_notification.Object(),read);
        if(reply && ui::OriginalNotificationMayDeliver(*reply)) {
          PcDispatchScope scope;PcMenuGuestScratch scratch(ctx,base);
          if(scratch.stack)completed=CompleteFrontendNotification(scratch,read,std::nullopt,false);
        }
      }
    } catch(...) {} // Never suppress the real notification manager.
  }
#endif
  (*original)(ctx,base);
#ifdef _WIN32
  // Restore the real title only AFTER the original cleanup/enable path.
  // It may already have changed owners or initiated a state transition.
  if(completed) {
    const auto read=[&](uint32_t a,uint8_t* b,size_t n) {
      return ReadGuest(base,a,reinterpret_cast<std::byte*>(b),n);
    };
    try {
      if(g_frontend_exit_base==base && g_frontend_exit_view.Owner()) {
        PcDispatchScope scope;PcMenuGuestScratch scratch(ctx,base);
        if(scratch.stack)(void)PaintFrontendExit(scratch,read);
      }
    } catch(...) {}
    g_frontend_exit_release=true;
  }
#endif
}
// Real PC shortcut processing on the SAME thread as the authenticated
// title UI session. No virtual controller event is generated for Escape.
// Called after the retail XInput poll, while a real guest stack is live.
bool TickOriginalFrontendExit(PPCContext& ctx,uint8_t* base,bool keyboard_allowed,uint32_t& menu_keys,
    hulk::input::MenuPollSnapshot& snapshot) {
  menu_keys=0;
#ifdef _WIN32
  if(g_pc_menu_dispatching || !base)return false;
  // The wrapper has already atomically drained this poll's events.
  // All UI consumers must use that same snapshot, not live Win32 queues.
  const uint32_t physical_keys=snapshot.frontend;
  const auto read=[&](uint32_t a,uint8_t* b,size_t n){
    return ReadGuest(base,a,reinterpret_cast<std::byte*>(b),n);
  };
  if(g_pending_pc_settings.base) {
    try {RetryOriginalPcSettingsEntry(ctx,base,read);}
    catch(...) {g_pending_pc_settings={};}
  }
  // A live notification is an independent modal owner. A stale settings
  // release latch must not steal its Accept/Decline or Escape event.
  const bool notification_owns=g_frontend_exit_base==base &&
      g_frontend_exit_state.Mode()==ui::FrontendExitMode::Confirm &&
      g_frontend_notification.RequestOwned(read);
  if(!notification_owns) {
    if(TickOriginalPcSettingsEscape(ctx,base,keyboard_allowed,read,snapshot))return true;
    if(TickOriginalPcSettingsKeys(ctx,base,keyboard_allowed,read,snapshot))return true;
  }
  if(!g_frontend_exit_view.Owner() && g_pending_frontend_exit.base) {
    const auto now=GetTickCount64();
    auto& candidate=g_pending_frontend_exit;
    if(candidate.base!=base || now>candidate.expires ||
       !ui::OriginalPcOwnerStillOwned(candidate.owner,read))candidate={};
    else if(now>=candidate.next) {
      candidate.next=now+50u;
      // The source transition reports 1 even on a veto. A speculative
      // state_r request must wait for the actual committed resource state.
      if(candidate.required_state &&
         hulk::eor::source_fields::ReadOriginalCommittedState(candidate.owner.id.object,
             [&](uint32_t a){return ui::WidgetWord(a,0,read);})!=candidate.required_state)
        return false;
      const auto retry=candidate;
      try {
        PcDispatchScope scope;
        if(!InstallOriginalFrontendExit(ctx,base,retry.owner.id.object,read,true) &&
           !g_frontend_exit_view.Owner() &&
           ui::OriginalPcOwnerStillOwned(retry.owner,read))
          g_pending_frontend_exit=retry;
      } catch(...) {
        PcDispatchScope scope;PcMenuGuestScratch scratch(ctx,base);
        RestoreFrontendExit(scratch,read);
        // Restore may clear the queue. Keep the original deadline, and
        // never requeue an owner that has actually been destroyed.
        if(ui::OriginalPcOwnerStillOwned(retry.owner,read))
          g_pending_frontend_exit=retry;
      }
    }
  }
  if(g_frontend_exit_base!=base || !g_frontend_exit_view.Owner())return false;
  const bool title_state=source_fields::OriginalFrontendExitStateAllowed(
      source_fields::ReadOriginalCommittedState(g_frontend_exit_view.Owner(),
          [&](uint32_t a){return ui::WidgetWord(a,0,read);}));
  // The original modal disables the title page and may hide its footer.
  // An authenticated notification has independent ownership of input.
  const bool owned_modal=g_frontend_exit_state.Mode()==ui::FrontendExitMode::Confirm &&
      g_frontend_notification.RequestOwned(read);
  if(!owned_modal && (!g_frontend_exit_view.Owned(read,false) || !title_state)) {
    const auto root=g_frontend_exit_view.Owner();
    const bool recover=title_state && g_frontend_exit_view.RootStillOwned(read,false);
    // Only our own title and notification may be retired across a state
    // transition. Never restore the old footer into the new retail state.
    {
      PcDispatchScope scope;PcMenuGuestScratch scratch(ctx,base);
      if(g_frontend_notification.Object())DiscardFrontendNotification(scratch,read);
      if(scratch.stack) {
        auto hide=[&](uint32_t object,bool hidden){return scratch.SetTextHidden(object,hidden,read);};
        try {(void)g_frontend_exit_view.RetireTitle(read,hide);}catch(...){}
      }
    }
    ForgetFrontendExit();
    if(recover)QueueOriginalFrontendExit(base,root,read);
    return false;
  }
  // A retail enable/disable animation is not a destroyed owner. Do not
  // discard the attached Exit row or capture input while it is disabled.
  if(!owned_modal && !g_frontend_exit_view.Owned(read)) {
    ResetFrontendPointer();g_frontend_exit_edges.Reset();return false;
  }
  // The title layout can finish its authored animation after StateEnter.
  // Retry only within this live owner,
  // at a bounded cadence, and never while the confirmation is active.
  if(g_frontend_title_retry_until && !g_frontend_exit_view.HasTitleRow()) {
    const auto now=GetTickCount64();
    if(now>g_frontend_title_retry_until)
      g_frontend_title_retry_until=g_frontend_title_retry_next=0;
    else if(keyboard_allowed && now>=g_frontend_title_retry_next &&
            g_frontend_exit_state.Mode()==ui::FrontendExitMode::Idle) {
      g_frontend_title_retry_next=now+100u;
      try {
        PcDispatchScope scope;PcMenuGuestScratch scratch(ctx,base);
        if(TryAttachOriginalFrontendTitle(scratch,g_frontend_exit_view.Owner(),read) &&
           !PaintFrontendExit(scratch,read))return false;
      } catch(...) {
        PcDispatchScope scope;PcMenuGuestScratch scratch(ctx,base);
        RestoreFrontendExit(scratch,read);
        return false;
      }
    }
  }
  // Observe only the owned original modal, before processing another
  // input edge. Never infer an acceptance from a vanished widget.
  if(g_frontend_notification.Object()) {
    PcDispatchScope scope;PcMenuGuestScratch scratch(ctx,base);
    try {
      if(!g_frontend_notification.RequestOwned(read)) {
        REXLOG_WARN("[HULK/FRONTEND-EXIT] active request lost");
        g_frontend_notification={};g_frontend_exit_state.Reset();
        (void)PaintFrontendExit(scratch,read);
      } else if(scratch.stack && CompleteFrontendNotification(scratch,read,std::nullopt)) {
        (void)PaintFrontendExit(scratch,read);g_frontend_exit_release=true;return true;
      }
    } catch(...) {RestoreFrontendExit(scratch,read);return true;}
  }
  // No keyboard or mouse ownership before a visible title row exists.
  if(!g_frontend_exit_view.HasTitleRow() && !owned_modal)return false;
  if(!owned_modal && !g_frontend_exit_view.TitleStillOwned(read)) {
    const auto root=g_frontend_exit_view.Owner();
    if(g_frontend_notification.Object()) {
      PcDispatchScope scope;PcMenuGuestScratch scratch(ctx,base);
      try {DiscardFrontendNotification(scratch,read);}catch(...){}
    }
    ForgetFrontendExit();QueueOriginalFrontendExit(base,root,read);return false;
  }
  const auto down=[](int vk){return (GetAsyncKeyState(vk)&0x8000)!=0;};
  const bool modal=g_frontend_exit_state.Mode()==ui::FrontendExitMode::Confirm;
  uint32_t keys=0;
  if(down(VK_ESCAPE))keys|=1u;
  if(down('Y'))keys|=2u;
  if(down('N') || down(VK_RBUTTON))keys|=4u;
  if(down(VK_RETURN) || down(VK_SPACE))keys|=8u;
  if(down(VK_LBUTTON))keys|=64u;
  if(down(VK_LEFT) || down(VK_UP))keys|=16u;
  if(down(VK_RIGHT) || down(VK_DOWN))keys|=32u;
  const bool focused=keyboard_allowed && !down(VK_MENU) && !down(VK_CONTROL);
  // The title owns Escape just as the expanded PC settings page does.
  // Consume its real queued Win32 tap before NativeInputApply can turn
  // it into the retail controller Start bit.
  const bool queued_escape=focused && snapshot.TakePause();
  uint32_t queued_keys=queued_escape?1u:0u;
  uint32_t mouse_keys=(down(VK_RBUTTON)?4u:0u)|(down(VK_LBUTTON)?64u:0u);
  if(focused) {
    queued_keys|=physical_keys&(modal?63u:9u);
    const auto native_held=hulk::NativeInputPcMenuHeld();
    const auto native_queued=snapshot.actions;
    const auto map=[modal](uint32_t v) {
      using namespace hulk::input;
      // The displayed UI_Notify Accept glyph is hulk_bind_confirm (Space
      // by default), and Decline is hulk_bind_back (F by default).
      // Enter remains the explicitly selected-row command.
      return ((v&Space)?(modal?2u:8u):0u) | ((v&Enter)?8u:0u) | ((v&(E|MouseRight))?4u:0u) |
             ((v&(Up|Left))?16u:0u) | ((v&(Down|Right))?32u:0u);
    };
    // Outside a modal, preserve retail directional/back input. The
    // authenticated title alone translates Return/confirm to Select.
    const uint32_t mask=modal?63u:8u;
    keys|=map(native_held)&mask;
    queued_keys|=map(native_queued)&mask;
    mouse_keys|=map(hulk::NativeInputPcMenuMouseHeld())&mask;
  }
  // Held keyboard bits are used only for suppression/release. The
  // actual keyboard actions come from Win32's first-down messages.
  const auto edges=g_frontend_exit_edges.PollMenu(mouse_keys,focused,queued_keys);
  keys|=queued_keys;
  if(!focused) {
    ResetFrontendPointer();
    // Focus restoration must not turn the first physical cursor sample
    // into a synthetic hover/navigation action. Keep keyboard ownership
    // until actual movement or a new click in the original menu.
    g_frontend_pointer_keyboard=true;
    // Losing foreground focus is not a Decline command. The original
    // manager remains the owner; reject input until focus is restored.
    // The next poll revalidates RequestOwned before accepting a response.
    return modal;
  }
  if(g_frontend_exit_release) {
    if(ui::FrontendReleaseBlocks(keys,edges))return true;
    g_frontend_exit_release=false;
  }
  ui::FrontendExitKey key=ui::FrontendExitKey::None;
  if(edges&1u)key=ui::FrontendExitKey::Escape;
  else if(modal) {
    key=ui::RouteFrontendNotificationKey(edges);
    if(key!=ui::FrontendExitKey::None)
      REXLOG_INFO("[HULK/FRONTEND-EXIT] host key={} edges=0x{:X} selected_yes={}",
          static_cast<unsigned>(key),edges,g_frontend_exit_state.Yes());
  } else {
    switch(ui::RouteFrontendTitleSelect(g_frontend_exit_state.Mode(),keys,edges)) {
      case ui::FrontendTitleSelect::NativeExitSelect:key=ui::FrontendExitKey::Select;break;
      case ui::FrontendTitleSelect::RetailSelect:
        ResetFrontendPointer();g_frontend_pointer_keyboard=true;
        menu_keys=hulk::input::Space;return true;
      case ui::FrontendTitleSelect::Neutral:return true;
      default:break;
    }
  }
  // Mouse coordinates come from the actual client viewport and the
  // original scene camera. Fail closed during transitions or unknown layout.
  if(keys&63u) {
    g_frontend_pointer.Reset();g_frontend_pointer_click=false;
    g_frontend_pointer_keys=0;g_frontend_pointer_owns=false;
    g_frontend_pointer_keyboard=true;
    float kx=0,ky=0;
    if(hulk::GameWindowNativeMenuPointer(kx,ky))
      g_frontend_pointer_last=ui::UiPoint{kx,ky};
  }
  // The actual Notification uses inline UI_Notify commands, not the
  // title footer hit boxes. Do not treat unrelated footer clicks as Yes.
  if(key==ui::FrontendExitKey::None && modal) {
    ResetFrontendPointer();return true;
  }
  if(key==ui::FrontendExitKey::None && !(keys&63u) &&
      g_frontend_exit_view.HasTitleRow()) {
    float x=0,y=0;
    if(hulk::GameWindowNativeMenuPointer(x,y)) {
      const auto now=static_cast<uint64_t>(GetTickCount64());
      const ui::UiPoint p{x,y};
      const bool moved=g_frontend_pointer_last &&
        (std::abs(p.x-g_frontend_pointer_last->x)>0.0004f ||
         std::abs(p.y-g_frontend_pointer_last->y)>0.0004f);
      const bool clicked=(edges&64u)!=0;
      if(moved || clicked)g_frontend_pointer_keyboard=false;
      g_frontend_pointer_click=g_frontend_pointer_click||clicked;
      if(now>=g_frontend_pointer_next || clicked) {
        g_frontend_pointer_next=now+24;
        PcDispatchScope scope;PcMenuGuestScratch scratch(ctx,base);
        if(!scratch.stack){ResetFrontendPointer();return modal;}
        try {
          auto invoke=[&](uint32_t a,std::span<const uint32_t> args){return scratch.Invoke(a,args);};
          ui::OriginalWidgetApi api(read,invoke,true);
          auto find=[&](uint32_t a,uint32_t sym){return api.Find(a,sym);};
          auto hidden=[&](uint32_t a){return scratch.Hidden(a,read);};
          if(api.Verified() && g_frontend_exit_view.TitleStillOwned(read)) {
              const auto rows=ui::OriginalFrontendHitRegions(g_frontend_exit_view,read,find);
              const auto selected=ui::OriginalFrontendSelection(g_frontend_exit_view.Owner(),find,hidden);
              if(rows && selected) {
                hulk::NativeInputSetMenuPointerActive(true);
                const auto hit=ui::HitNativeUiRows(*rows,p);
                const bool changed=hit!=g_frontend_pointer_hit;
                if(!g_frontend_pointer_keyboard && (moved || changed || g_frontend_pointer_click)) {
                  if(!hit || *hit==4) {
                    g_frontend_pointer.Reset();
                    if(g_frontend_exit_state.HoverExit(hit.has_value()))
                      (void)PaintFrontendExit(scratch,read);
                    if(hit && g_frontend_pointer_click && g_frontend_exit_view.Owner())
                      (void)ApplyFrontendExitDecision(g_frontend_exit_state.Key(ui::FrontendExitKey::Select),scratch,read);
                  } else {
                    if(g_frontend_exit_state.HoverExit(false))
                      (void)PaintFrontendExit(scratch,read);
                    if(g_frontend_exit_view.Owner())
                      g_frontend_pointer.Request(*hit,g_frontend_pointer_click,now);
                  }
                }
                g_frontend_pointer_hit=hit;g_frontend_pointer_last=p;g_frontend_pointer_click=false;
                const auto nav=g_frontend_pointer.Poll(*selected,now);
                switch(nav.pulse){
                  case ui::PointerPulse::Previous:menu_keys=input::Up;break;
                  case ui::PointerPulse::Next:menu_keys=input::Down;break;
                  case ui::PointerPulse::Select:menu_keys=input::Space;break;
                  default:break;
                }
                g_frontend_pointer_keys=menu_keys;g_frontend_pointer_owns=nav.owns;
                return nav.owns || (keys&64u) || g_frontend_exit_state.Mode()==ui::FrontendExitMode::Confirm;
              }
          }
          ResetFrontendPointer();
        } catch(...) {ResetFrontendPointer();}
      } else if(g_frontend_pointer_last) {
        // Preserve held/released pulses between geometry samples. Never
        // reuse a stale selection to start a fresh pulse.
        hulk::NativeInputSetMenuPointerActive(true);
        menu_keys=g_frontend_pointer_keys;
        return modal || g_frontend_pointer_owns || (keys&64u);
      }
    } else ResetFrontendPointer();
  }
  if(key==ui::FrontendExitKey::None)return modal || (keys&1u)!=0;
  PcDispatchScope scope;PcMenuGuestScratch scratch(ctx,base);
  if(!scratch.stack)return modal || (keys&1u)!=0;
  try {
    const auto decision=g_frontend_exit_state.Key(key);
    const bool consumed=ApplyFrontendExitDecision(decision,scratch,read);
    if(consumed && g_frontend_exit_view.Owner() &&
       g_frontend_exit_state.Mode()!=ui::FrontendExitMode::Confirm)g_frontend_exit_release=true;
    return consumed || modal;
  } catch(...) {RestoreFrontendExit(scratch,read);return true;}
#else
  (void)ctx;(void)base;(void)keyboard_allowed;(void)snapshot;return false;
#endif
}

void DispatchOriginalPcMenu(PPCContext& ctx,uint8_t* base,PPCFunc* original,[[maybe_unused]] bool direct_method) {
#ifdef _WIN32
  // Nested source calls and unrelated script events must run normally.
  if(!g_pc_menu_dispatching && base) {
    const auto read=[&](uint32_t a,uint8_t* bytes,size_t n){
      return ReadGuest(base,a,reinterpret_cast<std::byte*>(bytes),n);
    };
    if(DispatchFrontendExit(ctx,base,original,direct_method,read))return;
    std::optional<ui::PcSettingsEvent> event;
    try {event=ui::CapturePcSettingsEvent(ctx.r3.u32,ctx.r4.u32,read);}catch(...){}
    if(event && direct_method) {
      // Unlike the event wrapper, the original direct method route returns
      // a VM object with ownership. Never synthesize or swallow that result.
      if(event->event!=ui::PcEvent::Enter || !ui::VerifyDirectSettingsMethodAbi(read))
        event.reset();
    }
    if(event) {
      // A new authenticated settings event supersedes a queued retry.
      // In particular, do not repaint a page after its original Back.
      if(event->event==ui::PcEvent::Enter || event->event==ui::PcEvent::Back ||
         (g_pending_pc_settings.base && g_pending_pc_settings.owner.id.object!=event->root))
        g_pending_pc_settings={};
      const auto apply=[&](bool entering)->bool {
        struct Scope {Scope(){g_pc_menu_dispatching=true;}~Scope(){g_pc_menu_dispatching=false;}} scope;
        PcMenuGuestScratch scratch(ctx,base);
        const auto reject=[&](const char* reason) {
          REXLOG_WARN("[HULK/ORIGINAL-PC-MENU] root=0x{:08X} event={} rejected: {}",
                      event->root,static_cast<unsigned>(event->event),reason);
          return false;
        };
        if(!scratch.stack)return reject("guest scratch unavailable");
        auto invoke=[&](uint32_t a,std::span<const uint32_t> args){return scratch.Invoke(a,args);};
        ui::OriginalWidgetApi api(read,invoke,true);
        if(!api.Verified())return reject("original FindChild/SetText code mismatch");
        const auto row=api.Find(event->root,ui::WidgetSymbol("StorageOption"));
        // StorageOption has no required Hidden field in either retail page.
        // Missing field is not hidden; exact Selector.Hidden gates activation.
        if(!row || row->definition!=ui::kMenuItemTemplate)
          return reject("original StorageOption row not found");
        const auto row_hidden=scratch.Hidden(row->object,read);
        if(row_hidden==std::optional<bool>{true})
          return reject("original StorageOption row hidden");
        auto paint_text=[&](uint32_t obj,std::span<const uint16_t> v){return scratch.PaintWide(obj,v,read);};
        auto hide=[&](uint32_t obj,bool v){return scratch.SetTextHidden(obj,v,read);};
        auto paint=[&](const ui::PcMenuVisual& frame){
          return PaintOriginalPcSettingsVisual(scratch,api,event->root,row->object,frame,read);
        };
        if(entering) {
          if(!InstallOriginalPcSettingsShortcut(base,event->root,*row,read,paint))
            return reject("original text setter or owner rejected PC entry");
          g_pending_pc_settings={};
          REXLOG_INFO("[HULK/ORIGINAL-PC-MENU] native PC settings entry installed root=0x{:08X} row=0x{:08X}",
                      event->root,row->object);
          return true;
        }
        const std::array<uint32_t,2> lookup{event->root,event->context};
        const auto method=scratch.Invoke(0x825B9528u,lookup);
        if(!method || !*method || !scratch.BindOwner(event->context,event->root))
          return reject("original event owner/method unavailable");
        // Some retail StateEnter paths are already executing before the
        // host session exists. Recover on the next authenticated UI event,
        // without stealing focus or consuming the original Back action.
        const auto& installed=g_pc_settings_shortcut;
        const bool session_live=g_original_pc_storage_menu.Owns(event->root,row->object) &&
            installed.base==base && installed.root.id.object==event->root &&
            installed.row.id.object==row->object &&
            ui::OriginalPcOwnerStillOwned(installed.root,read) &&
            ui::OriginalPcOwnerStillOwned(installed.row,read);
        if(!session_live) {
          if(event->event==ui::PcEvent::Back) {
            // Back belongs to the real page, never to a recycled PC
            // session. Drop the logical cursor and let the retail VM run.
            g_original_pc_storage_menu.Leave();
            g_pc_settings_shortcut={};g_pc_settings_escape_edges.Reset();
            return false;
          }
          // A retail root can be destroyed/replaced without delivering its
          // StateEnter through our wrapper. A stale expanded-page flag
          // must not permanently block the first real PC settings event.
          // Restore still-live rows through their original witnesses;
          // never write to a recycled/destroyed owner.
          if(g_original_pc_page_view.Active()) {
            if(!g_original_pc_page_view.OwnerStillLive(read))
              g_original_pc_page_view.Discard();
            else if(!g_original_pc_page_view.RestoreOwned(read,paint_text,hide))
              return false;
          }
          if(!InstallOriginalPcSettingsShortcut(base,event->root,*row,read,paint))
            return false;
        }
        // The preceding authenticated setter may synchronously replace
        // the row. Never consume another UI action using only its address.
        if(g_pc_settings_shortcut.base!=base ||
           g_pc_settings_shortcut.root.id.object!=event->root ||
           g_pc_settings_shortcut.row.id.object!=row->object ||
           !ui::OriginalPcOwnerStillOwned(g_pc_settings_shortcut.root,read) ||
           !ui::OriginalPcOwnerStillOwned(g_pc_settings_shortcut.row,read)) {
          g_original_pc_storage_menu.Leave();
          g_pc_settings_shortcut={};g_pc_settings_escape_edges.Reset();
          return reject("PC settings owner changed during entry");
        }
        const auto selector=api.Find(row->object,ui::kSelectorChild);
        // The earlier row_hidden sample predates Enter/recovery and
        // original method lookup. Read the live widget after these calls.
        const auto current_row_hidden=scratch.Hidden(row->object,read);
        const auto selector_hidden=selector && selector->parent==row->object?
            scratch.Hidden(selector->object,read):std::nullopt;
        if(!ui::OriginalPcOwnerStillOwned(g_pc_settings_shortcut.root,read) ||
           !ui::OriginalPcOwnerStillOwned(g_pc_settings_shortcut.row,read)) {
          g_original_pc_storage_menu.Leave();
          g_pc_settings_shortcut={};g_pc_settings_escape_edges.Reset();
          return reject("PC settings owner changed during focus lookup");
        }
        const bool focused=ui::ClassifyPcSettingsFocus(current_row_hidden,
            selector_hidden,true)==ui::PcSettingsFocus::Owned;
        return g_original_pc_storage_menu.Handle(event->root,row->object,event->event,focused,
          paint,[](std::string_view key){
            if(key=="display_mode")return std::string(display::HostDisplayModeName(
                rex::cvar::GetValueByName("fullscreen"),rex::cvar::GetValueByName("fullscreen_exclusive")));
            if(key=="window_size") {
              const auto w=rex::cvar::Query<int32_t>("window_width");
              const auto h=rex::cvar::Query<int32_t>("window_height");
              return w>0 && h>0?std::to_string(w)+"x"+std::to_string(h):std::string{"0x0"};
            }
            return rex::cvar::GetValueByName(std::string(key));
          },
          [](std::string_view key,std::string_view value){
            const auto result=options::CommitOriginalPcMenuValue(key,value,[](std::string_view k,std::string_view v){
              if(k=="display_mode")return hulk::xexrecomp::ApplyNativePcOption(k,v);
              const bool stored=rex::cvar::SetFlagByName(k,v);
              return stored&&hulk::xexrecomp::ApplyNativePcOption(k,v);});
            // Persist first; queued window work is NOT live-applied until
            // the UI thread verifies its actual client dimensions.
            if(result.persisted && key=="window_size")
              (void)hulk::GameWindowQueueResolution(value);
            return result;
          }, // Exit belongs exclusively to the original SinglePlayer title state.
          [](std::string_view current,bool forward) {
            return hulk::GameWindowNextResolution(current,forward);
          },[](std::string_view value) {
            return hulk::GameWindowResolutionPending(value);
          });
      };
      if(event->event==ui::PcEvent::Enter) {
        g_pc_settings_shortcut={};g_pc_settings_escape_edges.Reset();
        g_original_pc_storage_menu.Leave();
        // The original StateEnter reconstructs page state; restore any
        // still-owned text before it executes, never write to a new owner.
        if(g_original_pc_page_view.Active()) {
          PcMenuGuestScratch scratch(ctx,base);
          if(scratch.stack && ui::VerifyOriginalPcPageTextAbi(read)) {
            auto paint=[&](uint32_t obj,std::span<const uint16_t> v){return scratch.PaintWide(obj,v,read);};
            auto hide=[&](uint32_t obj,bool v){return scratch.SetTextHidden(obj,v,read);};
            try {
              (void)g_original_pc_page_view.RestoreOwned(read,paint,hide);
            } catch(...) {}
          }
          // If the previous page is still alive but restoration failed,
          // retain its witness for a later retry instead of losing its
          // original strings. An expired owner must never receive writes.
          if(g_original_pc_page_view.Active() &&
             !g_original_pc_page_view.OwnerStillLive(read))
            g_original_pc_page_view.Discard();
        }
        // Suppress only nested PC-menu interception during the original
        // entry routine. Preserve all of the real VM register/return state.
        struct EnterScope {
          EnterScope(){g_pc_menu_dispatching=true;}
          ~EnterScope(){g_pc_menu_dispatching=false;}
        };
        { EnterScope guard; (*original)(ctx,base); }
        if(ui::OriginalSettingsEntrySucceeded(direct_method,ctx.r3.u32)) {
          try {
            if(!apply(true)) {
              // StateEnter really succeeded, but the original widgets may
              // be initialized on a later input tick. Retry the text entry
              // only with the same authenticated owner; never fake a VM event.
              const auto id=ui::ReadOriginalWidget(event->root,read);
              if(id)if(const auto owner=ui::CaptureOriginalPcOwner(*id,read)) {
                const auto now=GetTickCount64();
                g_pending_pc_settings={base,*owner,now+3000u,now+100u};
              }
            }
          }catch(...){g_pending_pc_settings={};}
        } else
          REXLOG_WARN("[HULK/ORIGINAL-PC-MENU] original StateEnter did not succeed: direct={} result=0x{:08X}",
                      direct_method,ctx.r3.u32);
        return;
      }
      try {
        if(apply(false)){ctx.r3.u64=1;return;}
      } catch (...) {g_original_pc_storage_menu.Leave();}
      if(event->event==ui::PcEvent::Back)g_original_pc_storage_menu.Leave();
      (*original)(ctx,base);return;
    }
  }
#endif
  (*original)(ctx,base);
}

std::optional<vm::OriginalCameraMenuChange> CaptureOriginalCameraMenuOption(
    uint32_t method,const PPCContext& ctx,uint8_t* base) noexcept {
  if(!base)return {};
  return vm::CaptureCameraMenuChange(method,static_cast<uint32_t>(ctx.lr),
      ctx.r3.u32,ctx.r31.u32,ctx.r27.u32,ctx.r28.u32,
      [&](uint32_t address,uint8_t* data,size_t size) {
        return ReadGuest(base,address,reinterpret_cast<std::byte*>(data),size);
      });
}
void FinishOriginalCameraMenuOption(
    std::optional<vm::OriginalCameraMenuChange> change,uint8_t* base) noexcept {
  if(!change)return;
  if(!change->subtitles) {
    hulk::CommitOriginalCameraMenuOption(change->yaw,change->value,base);
    return;
  }
  try {
    std::lock_guard lock(g_subtitle_mutex);
    std::byte value{};
    if(!ReadGuest(base,0x82E53B3Eu,&value,1) ||
       std::to_integer<unsigned>(value)!=unsigned(change->value))return;
    REXCVAR_SET(hulk_original_subtitles,change->value?1:0);
    if(!options::SaveOriginalSubtitles(change->value))
      REXLOG_WARN("[HULK/UI] Original subtitle preference applied; PC TOML save failed");
  } catch (...) {}
}

std::optional<vm::AudioMenuChange> CaptureOriginalAudioMenuOption(
    uint32_t method,const PPCContext& ctx,uint8_t* base) noexcept {
  if(!base)return {};
  return vm::CaptureAudioMenuChange(method,static_cast<uint32_t>(ctx.lr),
      ctx.r3.u32,ctx.r31.u32,ctx.r27.u32,ctx.r28.u32,
      [&](uint32_t address,uint8_t* data,size_t size) {
        return ReadGuest(base,address,reinterpret_cast<std::byte*>(data),size);
      });
}
void FinishOriginalAudioMenuOption(std::optional<vm::AudioMenuChange> change,
    uint8_t* base) noexcept {
#ifdef _WIN32
  if(!base || !change)return;
  try {
    std::lock_guard lock(g_original_audio_menu_mutex);
    const auto read=[&](uint32_t address,uint8_t* data,size_t size) {
      return ReadGuest(base,address,reinterpret_cast<std::byte*>(data),size);
    };
    if(change->channel==vm::AudioChannel::Lock) {
      // The VM may recreate its audio page or reset active volumes while
      // retaining the same guest address space. Restore user preferences
      // at every authenticated lock transition, not just the first one.
      const std::array<int32_t,3> prefs{
          REXCVAR_GET(hulk_original_music_volume),REXCVAR_GET(hulk_original_sfx_volume),
          REXCVAR_GET(hulk_original_dialog_volume)};
      const auto plan=vm::PlanDeferredVolumeRestore(*change,prefs,read);
      if(!plan)return;
      if(plan->after!=plan->before) {
        constexpr auto address=vm::kOriginalDeferredVolume;
        if(address>UINTPTR_MAX-uintptr_t(base))return;
        auto* dst=reinterpret_cast<uint8_t*>(uintptr_t(base)+address);
        MEMORY_BASIC_INFORMATION info{};
        if(VirtualQuery(dst,&info,sizeof(info))!=sizeof(info) ||
           info.State!=MEM_COMMIT || (info.Protect&PAGE_GUARD))return;
        const auto protection=info.Protect&0xffu;
        if(protection!=PAGE_READWRITE && protection!=PAGE_WRITECOPY &&
           protection!=PAGE_EXECUTE_READWRITE && protection!=PAGE_EXECUTE_WRITECOPY)return;
        const auto start=uintptr_t(info.BaseAddress),at=uintptr_t(dst);
        if(at<start || at-start>info.RegionSize || info.RegionSize-(at-start)<12u ||
           std::memcmp(dst,plan->before.data(),12)!=0 ||
           vm::ReadVolumeLock(read)!=std::optional<bool>{true})return;
        std::memcpy(dst,plan->after.data(),12);
      }
      return;
    }
    if(!vm::OriginalVolumeApplied(*change,read))return;
    const auto value=static_cast<int32_t>(change->value);
    const char* key=nullptr;
    int32_t previous=-1;
    switch(change->channel) {
      case vm::AudioChannel::Music:
        key="hulk_original_music_volume";previous=REXCVAR_GET(hulk_original_music_volume);
        REXCVAR_SET(hulk_original_music_volume,value);break;
      case vm::AudioChannel::Sfx:
        key="hulk_original_sfx_volume";previous=REXCVAR_GET(hulk_original_sfx_volume);
        REXCVAR_SET(hulk_original_sfx_volume,value);break;
      case vm::AudioChannel::Dialog:
        key="hulk_original_dialog_volume";previous=REXCVAR_GET(hulk_original_dialog_volume);
        REXCVAR_SET(hulk_original_dialog_volume,value);break;
      default:return;
    }
    // Source slider callbacks may repeat without any change; no disk I/O
    // for the unchanged original value. Original mixer remains authoritative.
    if(previous!=value && !options::SaveOriginalAudioVolume(key,change->value))
      REXLOG_WARN("[HULK/UI] Original EoR volume changed; PC TOML save failed");
  } catch (...) {}
#else
  (void)change;(void)base;
#endif
}
std::optional<vm::CameraSpeedEvent> CaptureOriginalCameraSpeed(uint32_t method,const PPCContext& ctx,uint8_t* base) noexcept {
  if(!base)return {};
  return vm::CaptureCameraSpeed(method,static_cast<uint32_t>(ctx.lr),ctx.r3.u32,
      ctx.r31.u32,ctx.r27.u32,ctx.r28.u32,
      [&](uint32_t a,uint8_t* b,size_t n){return ReadGuest(base,a,reinterpret_cast<std::byte*>(b),n);});
}
void FinishOriginalCameraSpeed(std::optional<vm::CameraSpeedEvent> event,uint8_t* base) noexcept {
#ifdef _WIN32
  if(!event || !base)return;
  try {
    const auto& e=*event;
    const auto read=[&](uint32_t a,uint8_t* b,size_t n){return ReadGuest(base,a,reinterpret_cast<std::byte*>(b),n);};
    const std::string key=e.method->horizontal?"hulk_mouse_horizontal_multiplier":"hulk_mouse_vertical_multiplier";
    const auto current=rex::cvar::GetValueByName(key);
    if(e.method->setter) {
      if(!vm::CameraSpeedApplied(e,read))return;
      const auto value=std::to_string(vm::CameraSpeedMultiplier(e.value));
      if(current==value)return;
      const auto result=options::CommitLivePcMenuValue(key,value,
          [](std::string_view k,std::string_view v){return rex::cvar::SetFlagByName(std::string(k),std::string(v));});
      if(!result.persisted || !result.live_applied)
        REXLOG_WARN("[HULK/UI] Original camera speed applied; PC setting update failed");
      return;
    }
    // Original getter has already written its own VM return object.
    // Replace only that verified output; do not multiply guest camera globals.
    const auto previous=vm::CameraSpeedWord(e.output,0,read);
    if(!previous || *previous>300)return;
    const auto desired=vm::CameraSpeedSlider(std::stod(current));
    if(*previous==desired)return;
    if(e.output>UINTPTR_MAX-uintptr_t(base))return;
    auto* dst=reinterpret_cast<uint8_t*>(uintptr_t(base)+e.output);
    MEMORY_BASIC_INFORMATION info{};
    if(VirtualQuery(dst,&info,sizeof(info))!=sizeof(info) || info.State!=MEM_COMMIT ||
       (info.Protect&PAGE_GUARD))return;
    const auto protection=info.Protect&0xffu;
    if(protection!=PAGE_READWRITE && protection!=PAGE_WRITECOPY &&
       protection!=PAGE_EXECUTE_READWRITE && protection!=PAGE_EXECUTE_WRITECOPY)return;
    const auto start=uintptr_t(info.BaseAddress),at=uintptr_t(dst);
    if(at<start || at-start>info.RegionSize || info.RegionSize-(at-start)<4u)return;
    if(vm::CameraSpeedWord(e.output,0,read)!=previous)return;
    std::array<uint8_t,4> bytes{};
    for(unsigned i=0;i<4;++i)bytes[i]=uint8_t(desired>>(24-8*i));
    std::memcpy(dst,bytes.data(),4);
  }catch(...){}
#else
  (void)event;(void)base;
#endif
}
void RestoreOriginalCameraGetter(uint32_t method,const PPCContext& ctx,uint8_t* base) noexcept {
  if(!base)return;
  if(vm::VerifyCameraGetter(method,static_cast<uint32_t>(ctx.lr),ctx.r3.u32,
      ctx.r31.u32,ctx.r27.u32,ctx.r28.u32,
      [&](uint32_t address,uint8_t* data,size_t size) {
        return ReadGuest(base,address,reinterpret_cast<std::byte*>(data),size);
      }))
    hulk::RestoreOriginalCameraMenuOptions(base);
}

void RestoreOriginalSubtitleOption(const PPCContext& ctx,uint8_t* base) noexcept {
#ifdef _WIN32
  if(!base)return;
  try {
    std::lock_guard lock(g_subtitle_mutex);
    const auto desired=REXCVAR_GET(hulk_original_subtitles);
    if(desired<0 || desired>1)return;
    if(!vm::VerifySubtitleGetter(static_cast<uint32_t>(ctx.lr),ctx.r3.u32,
        ctx.r31.u32,ctx.r27.u32,ctx.r28.u32,
        [&](uint32_t address,uint8_t* data,size_t size) {
          return ReadGuest(base,address,reinterpret_cast<std::byte*>(data),size);
        }))return;
    constexpr uint32_t address=0x82E53B3Eu;
    if(address>UINTPTR_MAX-uintptr_t(base))return;
    auto* dst=reinterpret_cast<uint8_t*>(uintptr_t(base)+address);
    MEMORY_BASIC_INFORMATION info{};
    if(VirtualQuery(dst,&info,sizeof(info))!=sizeof(info) ||
       info.State!=MEM_COMMIT || (info.Protect&PAGE_GUARD))return;
    const auto protection=info.Protect&0xffu;
    if(protection!=PAGE_READWRITE && protection!=PAGE_WRITECOPY &&
       protection!=PAGE_EXECUTE_READWRITE && protection!=PAGE_EXECUTE_WRITECOPY)return;
    std::byte previous{};
    if(!ReadGuest(base,address,&previous,1) || std::to_integer<unsigned>(previous)>1u ||
       *dst!=std::to_integer<uint8_t>(previous))return;
    // Reopening the original page after a game reset must still reflect
    // the host preference. Avoid a write when the original value agrees.
    if(*dst!=static_cast<uint8_t>(desired))
      *dst=static_cast<uint8_t>(desired);
  } catch (...) {}
#else
  (void)ctx;(void)base;
#endif
}

// Preserve successful original property reads, including legacy archive LOD
// overrides. Correct only the independently verified missing-property path.
void ApplyOriginalCityLodFallback(uint32_t output,uint32_t stack,uint32_t property,
    uint32_t lr,uint32_t getter_result,uint8_t* base) noexcept {
#ifdef _WIN32
  using namespace hulk::eor::world;
  if(!base || getter_result || !CityLodFallbackCall(lr,stack,property,output))return;
  try {
    const double scale=rex::cvar::Query<double>("hulk_city_lod_multiplier");
    if(!std::isfinite(scale) || scale<=1.0 || scale>5.0)return;
    const auto read=[&](uint32_t a,std::byte* p,size_t n) noexcept {
      return ReadGuest(base,a,p,n);
    };
    static thread_local uint8_t* verified_base=nullptr;
    static thread_local bool verified=false;
    if(verified_base!=base) {
      verified=VerifyCityLodFallbackSource(read);
      verified_base=base;
    }
    if(!verified)return;
    std::array<std::byte,4> before{},replacement{};
    if(!read(output,before.data(),before.size()))return;
    uint32_t bits=0;
    for(auto byte:before)bits=(bits<<8)|std::to_integer<uint8_t>(byte);
    const auto scaled=ScaleCityLodFallback(getter_result,bits,scale);
    if(!scaled)return;
    for(unsigned i=0;i<4;++i)replacement[i]=std::byte(*scaled>>(24u-8u*i));
    const uint64_t offset=uint64_t(output)+(output>=0xe0000000u?4096u:0u);
    if(offset>UINTPTR_MAX-uintptr_t(base))return;
    const auto start=uintptr_t(base)+uintptr_t(offset);
    if(before.size()>UINTPTR_MAX-start)return;
    MEMORY_BASIC_INFORMATION info{};
    if(VirtualQuery(reinterpret_cast<void*>(start),&info,sizeof(info))!=sizeof(info)||
       info.State!=MEM_COMMIT||(info.Protect&PAGE_GUARD))return;
    const auto protection=info.Protect&0xffu;
    if(protection!=PAGE_READWRITE&&protection!=PAGE_WRITECOPY&&
       protection!=PAGE_EXECUTE_READWRITE&&protection!=PAGE_EXECUTE_WRITECOPY)return;
    const auto region=uintptr_t(info.BaseAddress);
    if(start<region||start-region>info.RegionSize||info.RegionSize-(start-region)<before.size())return;
    auto* dst=reinterpret_cast<std::byte*>(start);
    if(std::memcmp(dst,before.data(),before.size()))return;
    std::memcpy(dst,replacement.data(),replacement.size());
    static std::atomic<bool> logged{false};
    if(!logged.exchange(true,std::memory_order_relaxed))
      REXLOG_INFO("[HULK/CITY-LOD] original city-block missing property fallback 50 -> {}",std::bit_cast<float>(*scaled));
  } catch(...) { /* The original getter and its local value remain authoritative on failure. */ }
#else
  (void)output;(void)stack;(void)property;(void)lr;(void)getter_result;(void)base;
#endif
}

void ApplyOriginalFogRenderDistance(uint32_t owner,uint32_t stack,uint32_t lr,uint8_t* base) noexcept {
#ifdef _WIN32
  const int scale=REXCVAR_GET(hulk_original_fog_distance_multiplier);
  if(!base||scale<=1||scale>4)return;
  using namespace hulk::eor::world;
  const auto read=[&](uint32_t a,std::byte* p,size_t n){return ReadGuest(base,a,p,n);};
  if(!VerifyFogRenderCall(lr,stack,owner,read))return;
  const auto decode=[](const std::array<std::byte,8>& v){
    FogRange f;
    for(unsigned i=0;i<4;++i){
      f.near_bits=(f.near_bits<<8)|std::to_integer<uint32_t>(v[i]);
      f.far_bits=(f.far_bits<<8)|std::to_integer<uint32_t>(v[i+4]);
    }
    return f;
  };
  const uint32_t a=owner+kFogRenderCopyA, c=owner+kFogRenderCopyB;
  std::array<std::byte,8> source{},first{},second{},replacement{};
  if(!read(kOriginalFogState+76u,source.data(),8)||!read(a,first.data(),8)||!read(c,second.data(),8))return;
  const auto scaled=ScaleOriginalFogCopies(decode(source),decode(first),decode(second),scale);
  if(!scaled)return;
  for(unsigned i=0;i<4;++i){
    replacement[i]=std::byte(scaled->near_bits>>(24-8*i));
    replacement[i+4]=std::byte(scaled->far_bits>>(24-8*i));
  }
  // Both copies must reside in one writable committed host region. Do
  // not partially update one copy if the other cannot be written.
  if((a<0xe0000000u)!=(c<0xe0000000u))return;
  const uint64_t offset=uint64_t(a)+(a>=0xe0000000u?4096u:0u);
  if(offset>UINTPTR_MAX-uintptr_t(base))return;
  const auto start=uintptr_t(base)+uintptr_t(offset);
  const size_t span=size_t(c-a)+8;
  if(span>UINTPTR_MAX-start)return;
  MEMORY_BASIC_INFORMATION info{};
  if(VirtualQuery(reinterpret_cast<void*>(start),&info,sizeof(info))!=sizeof(info)||
     info.State!=MEM_COMMIT||(info.Protect&PAGE_GUARD))return;
  const auto protection=info.Protect&0xffu;
  if(protection!=PAGE_READWRITE&&protection!=PAGE_WRITECOPY&&
     protection!=PAGE_EXECUTE_READWRITE&&protection!=PAGE_EXECUTE_WRITECOPY)return;
  const auto region=uintptr_t(info.BaseAddress);
  if(start<region||start-region>info.RegionSize||info.RegionSize-(start-region)<span)return;
  auto* dst=reinterpret_cast<std::byte*>(start);
  if(std::memcmp(dst,first.data(),8)||std::memcmp(dst+(c-a),second.data(),8))return;
  std::memcpy(dst,replacement.data(),8);
  std::memcpy(dst+(c-a),replacement.data(),8);
#else
  (void)owner;(void)stack;(void)lr;(void)base;
#endif
}
void ApplyOriginalHavokCatchup(const PPCContext& ctx,uint8_t* base) noexcept {
#ifdef _WIN32
  // The retail floor helper has many callers unrelated to Havok.
  // Reject them before accessing TLS debt or the runtime configuration.
  // The native scheduler retains its own independent ABI guard.
  const auto lr=static_cast<uint32_t>(ctx.lr);
  if(lr!=havok::kOriginalSchedulerFloorReturn)return;
  static thread_local havok::OriginalCatchupDebt debt;
  havok::ApplyOriginalCatchup(debt,reinterpret_cast<uintptr_t>(base),
      REXCVAR_GET(hulk_original_havok_catchup),lr,
      ctx.r31.u32,ctx.f1.f64,
      [&](uint32_t address,uint8_t* data,size_t size) {
        return ReadGuest(base,address,reinterpret_cast<std::byte*>(data),size);
      },
      [&](uint32_t address,uint32_t expected,uint32_t replacement) noexcept {
        const auto range=memory::PlanGuestMemoryRange(
            reinterpret_cast<uintptr_t>(base),address,4);
        if(!range || range->count!=1u)return false;
        const auto at=range->parts[0].address;
        MEMORY_BASIC_INFORMATION info{};
        if(VirtualQuery(reinterpret_cast<void*>(at),&info,sizeof(info))!=sizeof(info) ||
           info.State!=MEM_COMMIT || (info.Protect&PAGE_GUARD))return false;
        const auto protection=info.Protect&0xffu;
        if(protection!=PAGE_READWRITE && protection!=PAGE_WRITECOPY &&
           protection!=PAGE_EXECUTE_READWRITE && protection!=PAGE_EXECUTE_WRITECOPY)
          return false;
        const auto start=uintptr_t(info.BaseAddress);
        if(at<start || at-start>info.RegionSize || info.RegionSize-(at-start)<4u)
          return false;
        // Compare original BE bits, never cast the source word to a host
        // float pointer or overwrite a concurrently changed accumulator.
        return CompareExchangeGuestWord(at,expected,replacement);
      });
#else
  (void)ctx;(void)base;
#endif
}

void ObserveOriginalHavokStep(uint32_t method,const PPCContext& ctx,uint8_t* base) noexcept {
  if(!base || !REXCVAR_GET(hulk_original_havok_step_probe))return;
  try {
    const auto step=havok::CaptureStep(method,static_cast<uint32_t>(ctx.lr),
        ctx.r3.u32,ctx.r31.u32,ctx.f1.f64,
        [&](uint32_t address,uint8_t* data,size_t size) {
          return ReadGuest(base,address,reinterpret_cast<std::byte*>(data),size);
        });
    static std::atomic<uint64_t> verified{0},rejected{0};
    if(!step) {
      const auto n=rejected.fetch_add(1,std::memory_order_relaxed)+1;
      if(n<=8 || n%600==0)
        REXLOG_WARN("[HULK/HAVOK] rejected source step ABI method=0x{:08X} lr=0x{:08X} count={}",
                    method,static_cast<uint32_t>(ctx.lr),n);
      return;
    }
    const auto n=verified.fetch_add(1,std::memory_order_relaxed)+1;
    if(n<=16 || n%300==0)
      REXLOG_INFO("[HULK/HAVOK] verified step={} split={} simulation={} delta={} current={} psi={} previous_delta={}",
          n,step->split,static_cast<unsigned>(step->kind),step->seconds,
          step->current_time,step->psi_time,step->previous_delta);
  } catch (...) {}
}

namespace {
struct NativeVmDispatchEntry {uint8_t* base=nullptr;uint32_t vm=0,descriptor=0,context=0;};
thread_local NativeVmDispatchEntry g_native_vm_dispatch;
}
void DispatchOriginalEorVmNative(PPCContext& ctx,uint8_t* base,PPCFunc* original) {
  struct Restore {NativeVmDispatchEntry previous;~Restore(){g_native_vm_dispatch=previous;}} restore{g_native_vm_dispatch};
  g_native_vm_dispatch={base,ctx.r3.u32,ctx.r4.u32,ctx.r5.u32};
  (*original)(ctx,base);
}
bool TryNativeEorVmScalar(uint32_t method,PPCContext& ctx,uint8_t* base) noexcept {
#if defined(_WIN32) && defined(HULK_EOR_ONLY)
  if(!base || !REXCVAR_GET(hulk_native_vm_scalar) ||
     g_native_vm_dispatch.base!=base ||
     g_native_vm_dispatch.vm!=ctx.r3.u32 ||
     !g_native_vm_dispatch.descriptor || !g_native_vm_dispatch.context)
    return false;
  // Preserve the original dispatcher, allocations, reference counts and
  // error handler. Only the authenticated leaf result store is replaced.
  return vm::TryOriginalScalarFrame(method,static_cast<uint32_t>(ctx.lr),
      g_native_vm_dispatch.vm,g_native_vm_dispatch.descriptor,
      g_native_vm_dispatch.context,
      [base](uint32_t address,uint8_t* data,size_t size) noexcept {
        return ReadGuest(base,address,reinterpret_cast<std::byte*>(data),size);
      },
      [base](uint32_t address,uint32_t expected,uint32_t replacement) noexcept {
        const auto range=memory::PlanGuestMemoryRange(
            reinterpret_cast<uintptr_t>(base),address,4);
        if(!range || range->count!=1u)return false;
        const auto at=range->parts[0].address;
        MEMORY_BASIC_INFORMATION info{};
        if(VirtualQuery(reinterpret_cast<void*>(at),&info,sizeof(info))!=sizeof(info) ||
           info.State!=MEM_COMMIT || (info.Protect&PAGE_GUARD))return false;
        const auto protection=info.Protect&0xffu;
        if(protection!=PAGE_READWRITE && protection!=PAGE_WRITECOPY &&
           protection!=PAGE_EXECUTE_READWRITE && protection!=PAGE_EXECUTE_WRITECOPY)
          return false;
        const auto start=uintptr_t(info.BaseAddress);
        if(at<start || at-start>info.RegionSize || info.RegionSize-(at-start)<4u)
          return false;
        return CompareExchangeGuestWord(at,expected,replacement);
      });
#else
  (void)method;(void)ctx;(void)base;
  return false;
#endif
}
void ObserveOriginalEorVmState_r(
    uint32_t original_method_guest,const PPCContext& original_ctx,
    uint8_t* original_guest_base) noexcept {
  if(!CaptureEnabled() || original_method_guest!=0x8264C798u ||
     !original_guest_base || !original_ctx.r3.u32)
    return;
  const uint32_t call_lr=static_cast<uint32_t>(original_ctx.lr);
  if(call_lr<0x82000000u || call_lr>=0x84000000u ||
     (call_lr&3u))
    return;
  // USA original native state_r is registered in .rdata as
  // 0x82E2EB8C -> (state_r,0x8264C798). PPC method r3 is an
  // original VM call context, not a UIPage_Pause_Settings pointer.
  // The first two levels are SOURCE OBSERVATIONS only; no VM type
  // offsets or page identities are invented.
  const auto read32=[&](uint32_t guest)->std::optional<uint32_t> {
    if(!guest || guest>UINT32_MAX-4u)return std::nullopt;
    std::array<std::byte,4> raw{};
    if(!ReadGuest(original_guest_base,guest,raw.data(),raw.size()))
      return std::nullopt;
    return uint32_t(std::to_integer<uint8_t>(raw[0]))<<24 |
           uint32_t(std::to_integer<uint8_t>(raw[1]))<<16 |
           uint32_t(std::to_integer<uint8_t>(raw[2]))<<8 |
           uint32_t(std::to_integer<uint8_t>(raw[3]));
  };
  // Exact original USA state_r PPC source:
  //   0x8264C7AC: frame=BE32(r3+0)
  //   0x8264C7B0: inputOwner=BE32(frame+0)
  //   0x8264C7B4: returnObject=BE32(frame+4)
  //   0x8264C7B8: nested=BE32(inputOwner+8)
  //   0x8264C7BC: stateOwner=BE32(nested+0)
  //   0x8264C7C0: requestedState=BE32(stateOwner+12)
  //   0x8264C7C4: BE32(returnObject+12)=requestedState.
  // These pointers are ORIGINAL guest VM objects, not the original page
  // NAME/ID. Never invoke PC settings on this shared global callback.
  const auto vm_frame=read32(original_ctx.r3.u32);
  const auto input=vm_frame ? read32(*vm_frame):std::nullopt;
  const auto output=vm_frame && *vm_frame<=UINT32_MAX-4u
      ? read32(*vm_frame+4u) : std::nullopt;
  const auto nested=input && *input<=UINT32_MAX-8u
      ? read32(*input+8u) : std::nullopt;
  const auto owner=nested ? read32(*nested) : std::nullopt;
  const auto requested=owner && *owner<=UINT32_MAX-12u
      ? read32(*owner+12u) : std::nullopt;
  const auto previous=output && *output<=UINT32_MAX-12u
      ? read32(*output+12u) : std::nullopt;
  // The original dispatcher entry arguments are authoritative even when
  // its generated body never writes r31/r27/r28 into PPCContext.
  const bool scoped=g_native_vm_dispatch.base==original_guest_base &&
      g_native_vm_dispatch.vm==original_ctx.r3.u32 &&
      g_native_vm_dispatch.descriptor && g_native_vm_dispatch.context;
  const auto page=vm::ResolveNativeOwner(
      call_lr,original_ctx.r3.u32,scoped?g_native_vm_dispatch.vm:original_ctx.r31.u32,
      scoped?g_native_vm_dispatch.descriptor:original_ctx.r27.u32,
      scoped?g_native_vm_dispatch.context:original_ctx.r28.u32,
      [&](uint32_t address,uint8_t* bytes,size_t length) {
        return ReadGuest(original_guest_base,address,
            reinterpret_cast<std::byte*>(bytes),length);
      });
  // Only the interpreter's live owner can name a Pause page. Do not
  // mutate the shared state_r return or confuse it with a menu action.
  const char* page_name=page.page==vm::PausePage::Settings?"UIPage_Pause_Settings":
      page.page==vm::PausePage::GameSettings?"UIPage_Pause_GameSettings":
      page.page==vm::PausePage::AudioSettings?"UIPage_Pause_AudioSettings":
      page.page==vm::PausePage::CameraSettings?"UIPage_Pause_CameraSettings":
      page.page==vm::PausePage::FrontendSettings?"UIWidget_Frontend_Settings":
      page.page==vm::PausePage::FrontendMenu?"UIWidget_FrontendMenu":
      "PAGE-OWNER UNKNOWN";
#ifdef _WIN32
  // state_r requests a transition on frame->input+20, which need not
  // be the interpreter context owner. Never attach title UI based only
  // on a matching context. This pre-call observation does not prove that
  // 825BB3A8 accepted the transition; live widgets are verified separately.
  // The owner's 361 log reaches the actual FrontendSettings state_r,
  // without a corresponding intercepted StateEnter. Use the same live
  // owner and committed-resource proof as the title recovery path.
  if(!g_pc_menu_dispatching && vm::IsOriginalSettingsRoot(page.page) && requested && *requested) {
    const auto request=source_fields::ReadOriginalStateRequest(original_ctx.r3.u32,read32);
    if(request && request->requested==*requested &&
       source_fields::StateRequestTargetsOwner(*request,page.object)) {
      const auto read=[&](uint32_t a,uint8_t* bytes,size_t n) {
        return ReadGuest(original_guest_base,a,reinterpret_cast<std::byte*>(bytes),n);
      };
      const auto id=ui::ReadOriginalWidget(page.object,read);
      const auto owner=id?ui::CaptureOriginalPcOwner(*id,read):std::nullopt;
      // Retail can reenter Settings using the same root address after Back,
      // or recycle both the root and StorageOption. Address equality is not
      // an installed page: require the live session and both ownership pins.
      const auto& installed=g_pc_settings_shortcut;
      const bool installed_live=installed.base==original_guest_base &&
          installed.root.id.object==page.object &&
          g_original_pc_storage_menu.Owns(page.object,installed.row.id.object) &&
          ui::OriginalPcOwnerStillOwned(installed.root,read) &&
          ui::OriginalPcOwnerStillOwned(installed.row,read);
      const auto& pending=g_pending_pc_settings;
      const bool same_live_pending=pending.base==original_guest_base &&
          pending.owner.id.object==page.object &&
          ui::OriginalPcOwnerStillOwned(pending.owner,read);
      if(owner && source_fields::OriginalSettingsRequestMayBeQueued(
          true,requested,installed_live,same_live_pending,pending.required_state)) {
        const auto now=GetTickCount64();
        g_pending_pc_settings={original_guest_base,*owner,now+5000u,now+50u,*requested};
      }
    }
  }
  if(!g_pc_menu_dispatching && page.page==vm::PausePage::FrontendMenu && requested) {
    const auto request=hulk::eor::source_fields::ReadOriginalStateRequest(original_ctx.r3.u32,read32);
    if(request && request->requested==*requested &&
       hulk::eor::source_fields::StateRequestTargetsOwner(*request,page.object)) {
      if(*requested==source_fields::kOriginalSinglePlayerFrontendState && !g_frontend_exit_view.Owner()) {
        const auto read=[&](uint32_t a,uint8_t* bytes,size_t n) {
          return ReadGuest(original_guest_base,a,reinterpret_cast<std::byte*>(bytes),n);
        };
        QueueOriginalFrontendExit(original_guest_base,page.object,read,*requested);
      } else if(g_pending_frontend_exit.base==original_guest_base &&
                g_pending_frontend_exit.owner.id.object==page.object &&
                *requested!=source_fields::kOriginalSinglePlayerFrontendState)g_pending_frontend_exit={};
    }
  }
#endif
  static std::atomic<uint64_t> calls{0};
  const auto n=calls.fetch_add(1,std::memory_order_relaxed)+1u;
  // Bound log cost and preserve only original PPC virtual addresses.
  // This common VM getter/setter must NEVER be promoted to a native
  // Windows menu event merely because ChangeState_r calls it.
  if(n<=8u || (n%8192u)==0u || page.page!=vm::PausePage::Unknown)
    REXLOG_INFO("[HULK/EOR-VM-STATE-R] calls={} original_native=0x{:08X} "
                "guest_LR=0x{:08X} VM_r3=0x{:08X} frame=0x{:08X} "
                "input_owner=0x{:08X} output_owner=0x{:08X} "
                "vm_state_before=0x{:08X} vm_state_requested=0x{:08X} "
                "complete_ppc_source_chain={}; "
                "owner_page={} owner_object=0x{:08X} owner_definition=0x{:08X} "
                "owner_key=0x{:08X}; not native Pause Settings event",
                n,original_method_guest,call_lr,original_ctx.r3.u32,
                vm_frame.value_or(0u),input.value_or(0u),
                output.value_or(0u),previous.value_or(0u),
                requested.value_or(0u),
                static_cast<bool>(requested && previous),page_name,page.object,page.definition,page.key);
}

static void ReadOriginalPassAtSource(
    OriginalEorShaderMethodAtDraw& scope,uint32_t material_argument,
    uint32_t state_index,uint8_t* original_guest_base) noexcept {
  // Every source 0x825F84C0 pass resets the existing stage evidence.
  // If a new pass fails to materialize, the previous pass CANNOT be
  // carried over to a Draw from a different material/state slot.
  ClearOriginalShaderPassObservation(scope);
  if(!scope.original_shader_method_vtable_verified ||
     !ProvenUsaEorShaderMethodVtablePair(
         scope.original_shader_method_guest,
         scope.original_shader_vtable_guest) ||
     !scope.original_shader_instance_guest ||
     scope.original_shader_instance_guest>UINT32_MAX-48u ||
     state_index==0u || state_index>512u ||
     material_argument==0u ||
     material_argument>UINT32_MAX-196u)
    return;
  const auto read32=[&](uint32_t guest)->std::optional<uint32_t> {
    if(!guest || guest>UINT32_MAX-4u)return std::nullopt;
    std::array<std::byte,4> bytes{};
    if(!ReadGuest(original_guest_base,guest,bytes.data(),bytes.size()))
      return std::nullopt;
    return uint32_t(std::to_integer<uint8_t>(bytes[0]))<<24 |
           uint32_t(std::to_integer<uint8_t>(bytes[1]))<<16 |
           uint32_t(std::to_integer<uint8_t>(bytes[2]))<<8 |
           uint32_t(std::to_integer<uint8_t>(bytes[3]));
  };
  // USA EoR class methods e.g. 0x826432F0 load shader+48 as the
  // material context passed to 0x825F84C0. It is not XDK device.
  const auto material_ctx=read32(scope.original_shader_instance_guest+48u);
  if(!material_ctx || *material_ctx!=material_argument)return;
  const auto pass=native::ReadEngineMaterialPass(*material_ctx,state_index,
      [&](uint32_t address,std::byte* data,size_t size){
        return ReadGuest(original_guest_base,address,data,size);
      });
  if(!pass)return;
  scope.original_pass_material_context_guest=pass->context;
  scope.original_pass_state_one_based=pass->state;
  scope.original_pass_vertex_handle_entry_guest=pass->vertex_entry;
  scope.original_pass_pixel_handle_entry_guest=pass->pixel_entry;
  scope.original_pass_vs_xdk_guest_object=pass->vertex_object;
  scope.original_pass_ps_xdk_guest_object=pass->pixel_object;
  scope.original_pass_state_record=pass->record;
  scope.original_pass_state_record_captured=true;
  if(pass->sampler_write_mask) {
    scope.original_pass_sampler_slot_mask=*pass->sampler_write_mask;
    scope.original_pass_sampler_slots_verified=true;
  }
  // Only the later real XDK Draw's captured device shadow, not the
  // EoR setter itself, may prove stage GPU objects and sampler-bound
  // original texture object IDs are live.
}

void ObserveOriginalEorShaderPass(
    uint32_t original_method_guest,const PPCContext& original_ctx,
    uint8_t* original_guest_base) noexcept {
  if(!CaptureEnabled() || original_method_guest!=0x825F84C0u ||
     !original_guest_base)return;
  g_last_source_pass={original_guest_base,original_ctx.r3.u32,original_ctx.r4.u32};
  g_source_pass_history.Remember(original_guest_base,original_ctx.r3.u32,
                                 original_ctx.r4.u32,ReadGuest);
  g_source_material_history.Invalidate(original_guest_base,original_ctx.r3.u32);
  if(!g_source_shader_method_depth || g_source_shader_rejected_nesting)return;
  g_applied_item_material={};
  // The setter can execute inside a different nested shader method.
  // Refresh every active scope whose live material context actually owns
  // this setter, including EFont ancestors recovered at EndVertices.
  // Leave unrelated scopes unchanged. ReadOriginalPassAtSource clears
  // stale evidence first; the subsequent Draw still authenticates VS/PS.
  for(size_t i=g_source_shader_method_depth;i>0;--i) {
    auto& scope=g_source_shader_method_stack[i-1u];
    const auto live_context=ReadUsaLiveShaderMaterialContext(
        scope.original_shader_instance_guest,scope.original_shader_vtable_guest,
        ReadGuest,original_guest_base);
    if(live_context && *live_context==original_ctx.r3.u32)
      ReadOriginalPassAtSource(scope,original_ctx.r3.u32,original_ctx.r4.u32,
                               original_guest_base);
  }
}

// Original ERTexture load, active-mip changes and streaming commit publish
// the actual wrapper at +20. Observe AFTER call-through, using entry r3;
// the original method may overwrite r3 with a status.
void ObserveOriginalEorTextureLifecycle(uint32_t method,uint32_t asset,
    uint8_t* base) noexcept {
  if(!CaptureEnabled() || !base ||
     (method!=0x82688E98u && method!=0x82688980u && method!=0x82688B00u && method!=0x82688038u))return;
  std::lock_guard lock(g_mutex);
  RememberOriginalTextureAsset(asset,g_original_texture_owners,ReadGuest,base);
}

OriginalTextureRelocation CaptureOriginalEorTextureRelocation(uint32_t handle,
    uint8_t* base) noexcept {
  if(!CaptureEnabled() || !base)return {};
  return CaptureOriginalTextureRelocation(handle,ReadGuest,base);
}
void FinishOriginalEorTextureRelocation(OriginalTextureRelocation witness,
    uint8_t* base) noexcept {
  if(!CaptureEnabled() || !base || !witness.asset)return;
  std::lock_guard lock(g_mutex);
  RememberOriginalTextureRelocation(witness,g_original_texture_owners,ReadGuest,base);
}

// Exact original ERTexture destructor body 826896A8, called from
// 82689EB0 before the optional allocation release. Do not dereference
// a destroyed resource or retain its inactive observations.
void ForgetOriginalEorTextureDestruction(uint32_t asset,uint8_t* base) noexcept {
  if(!base || !asset)return;
  std::lock_guard lock(g_mutex);
  g_original_texture_owners.ForgetDestroyedAsset(asset,base);
}

void ObserveOriginalParticleTextureOwners(uint32_t particle_data,uint8_t* base) noexcept {
  if(!CaptureEnabled() || !base || !particle_data)return;
  // Particle2 does not use the ordinary item material row. Its original
  // setter may publish or rebind ERTexture -> wrapper -> XDK during
  // call-through, so the generated hook invokes this at both boundaries.
  // The bounded owner cache deduplicates identical witnesses and every
  // later Draw revalidates the active wrapper/hash against its live slot.
  std::lock_guard lock(g_mutex);
  RememberOriginalParticleTextureOwners(particle_data,g_original_texture_owners,
                                        ReadGuest,base);
}

void ObserveOriginalEorMaterialDescriptor(
    uint32_t original_method_guest,const PPCContext& original_ctx,
    uint8_t* original_guest_base) noexcept {
  if(!CaptureEnabled() || !original_guest_base)return;
  if(original_method_guest==0x825F9D48u) {
    const auto lr=static_cast<uint32_t>(original_ctx.lr);
    if(!native::OriginalPixelGroupCaller(lr))return;
    const auto read=[&](uint32_t address,std::byte* data,size_t size) noexcept {
      return ReadGuest(original_guest_base,address,data,size);
    };
    static thread_local uint8_t* verified_base=nullptr;
    static thread_local bool verified=false;
    if(verified_base!=original_guest_base) {
      verified=native::VerifyOriginalPixelGroupSource(read);
      verified_base=original_guest_base;
    }
    if(!verified)return;
    const auto candidates=native::ReadOriginalPixelGroupAssets(
        original_ctx.r3.u32,original_ctx.r5.u32,original_ctx.r6.u32,original_ctx.r7.u32,read);
    if(!candidates)return;
    // Independent original material binding, including calls outside the
    // observed virtual shader scope. Cache validates the real asset,
    // active wrapper and XDK object; each Draw revalidates again.
    std::lock_guard lock(g_mutex);
    for(const auto asset:candidates->assets)
      if(asset)RememberOriginalTextureAsset(asset,g_original_texture_owners,ReadGuest,original_guest_base);
    return;
  }
  if(original_method_guest!=0x825F8A50u)return;
  g_source_material_history.Remember(original_guest_base,original_ctx.r3.u32,
                                     original_ctx.r4.u32,ReadGuest);
  if(!g_source_shader_method_depth || g_source_shader_rejected_nesting)return;
  auto& scope=g_source_shader_method_stack[g_source_shader_method_depth-1u];
  g_applied_item_material=ReadUsaAppliedMaterial(original_ctx.r3.u32,original_ctx.r4.u32,
                                                ReadGuest,original_guest_base);
  if(scope.original_shader_method_guest!=0x8265B420u ||
     scope.original_shader_vtable_guest!=0x82066504u ||
     !scope.original_shader_method_vtable_verified)
    return;
  const uint32_t source_lr=static_cast<uint32_t>(original_ctx.lr);
  // In the original source 0x82642C68, the first material call
  // 0x82642C90 installs the default. ALWAYS invalidate the preceding
  // per-item binding, otherwise a stale descriptor could be attached
  // to the next Draw when the real item virtual method fails to bind.
  if(source_lr==0x82642C94u) {
    scope.original_decal_material_descriptor_guest=0;
    scope.original_decal_material_context_guest=0;
    scope.original_decal_material_word0=0;
    scope.original_decal_material_word8=0;
    scope.original_decal_item_material_binding_verified=false;
    return;
  }
  // 0x82642C94 reads the item vtable, calls its slot+48 at +0xCA4,
  // then 0x82642CA8 passes the virtual return in PPC r4 to the
  // original native setter at 0x82642CB0, returning LR +4.
  if(source_lr!=0x82642CB4u || !original_ctx.r4.u32 ||
     scope.original_shader_instance_guest>UINT32_MAX-52u)
    return;
  const auto be32=[](const std::byte* p) noexcept {
    return uint32_t(std::to_integer<uint8_t>(p[0]))<<24 |
           uint32_t(std::to_integer<uint8_t>(p[1]))<<16 |
           uint32_t(std::to_integer<uint8_t>(p[2]))<<8 |
           uint32_t(std::to_integer<uint8_t>(p[3]));
  };
  // PPC source: Decal's r3 shader instance at virtual method entry
  // becomes r31 in 0x82642C68 and r3=BE32(shader+48) at 0x82642CAC.
  // Validate that this is genuinely the same game material context.
  std::array<std::byte,4> source_context{};
  if(!ReadGuest(original_guest_base,
                scope.original_shader_instance_guest+48u,
                source_context.data(),source_context.size()) ||
     be32(source_context.data())!=original_ctx.r3.u32)
    return;
  // Actual native material setter PPC loads r4[8] and r4[0].
  // Snapshot both words at the original call; these are opaque source
  // material IDENTIFIERS, not verified effect/PS/Vulkan resources.
  if(original_ctx.r4.u32>UINT32_MAX-12u)return;
  std::array<std::byte,12> material{};
  if(!ReadGuest(original_guest_base,original_ctx.r4.u32,
                material.data(),material.size()))
    return;
  scope.original_decal_material_descriptor_guest=original_ctx.r4.u32;
  scope.original_decal_material_context_guest=original_ctx.r3.u32;
  scope.original_decal_material_word0=be32(material.data());
  scope.original_decal_material_word8=be32(material.data()+8);
  scope.original_decal_item_material_binding_verified=true;
}

ScopedOriginalEorShaderMethod::ScopedOriginalEorShaderMethod(
    uint32_t original_method_guest,const PPCContext& original_ctx,
    uint8_t* original_guest_base) noexcept {
  // The same original method entry is used by 33 distinct shader classes.
  // Only the LIVE original this[0] vtable disambiguates its real owner.
  if(!ProvenUsaEorShaderMethodEntry(original_method_guest) ||
     !CaptureEnabled())return;
  // Nested original shader classes may temporarily replace the current
  // material binding. Remember the parent's exact descriptor so that its
  // later Draw can still be authenticated against CURRENT guest memory.
  prior_applied_material_=g_applied_item_material;
  prior_shader_depth_=g_source_shader_method_depth;
  prior_rejected_nesting_=g_source_shader_rejected_nesting;
  if(prior_shader_depth_)
    prior_shader_instance_=g_source_shader_method_stack[prior_shader_depth_-1].original_shader_instance_guest;
  touched_material_=true;
  g_applied_item_material={};
  const auto suppress_unverified=[&]() noexcept {
    ++g_source_shader_rejected_nesting;
    suppressed_=true;
  };
  if(g_source_shader_rejected_nesting || !original_guest_base ||
     !original_ctx.r3.u32 ||
     g_source_shader_method_depth>=g_source_shader_method_stack.size()) {
    suppress_unverified();
    return;
  }
  // Original PPC object layout: first BE32 is a real .rdata shader vtable.
  // The game memory is probed with checked VirtualQuery and never mutated.
  std::array<std::byte,4> guest_vtable{};
  if(!ReadGuest(original_guest_base,original_ctx.r3.u32,
                guest_vtable.data(),guest_vtable.size())) {
    suppress_unverified();
    return;
  }
  const uint32_t actual_vtable=
      uint32_t(std::to_integer<uint8_t>(guest_vtable[0]))<<24 |
      uint32_t(std::to_integer<uint8_t>(guest_vtable[1]))<<16 |
      uint32_t(std::to_integer<uint8_t>(guest_vtable[2]))<<8 |
      uint32_t(std::to_integer<uint8_t>(guest_vtable[3]));
  if(!ProvenUsaEorShaderMethodVtablePair(
         original_method_guest,actual_vtable)) {
    suppress_unverified();
    return;
  }
  OriginalEorShaderMethodAtDraw original{};
  original.original_shader_method_guest=original_method_guest;
  original.original_shader_instance_guest=original_ctx.r3.u32;
  original.original_shader_vtable_guest=actual_vtable;
  original.source_r4_through_r7={
      original_ctx.r4.u32,original_ctx.r5.u32,
      original_ctx.r6.u32,original_ctx.r7.u32};
  original.nesting_depth=
      static_cast<uint8_t>(g_source_shader_method_depth+1);
  original.original_shader_method_vtable_verified=true;
  g_source_shader_method_stack[g_source_shader_method_depth++]=original;
  active_=true;
}
ScopedOriginalEorShaderMethod::~ScopedOriginalEorShaderMethod() noexcept {
  if(!touched_material_)return;
  if(suppressed_ && g_source_shader_rejected_nesting)
    --g_source_shader_rejected_nesting;
  if(active_ && g_source_shader_method_depth)
    --g_source_shader_method_depth;
  // Do not restore a material into a different guest shader owner after
  // malformed or unbalanced hooks. The live Draw still compares the
  // restored descriptor to original guest bytes and current XDK slots.
  const bool same_parent= !prior_shader_depth_ ||
      (g_source_shader_method_depth==prior_shader_depth_ &&
       g_source_shader_method_stack[prior_shader_depth_-1].original_shader_instance_guest==prior_shader_instance_);
  if(same_parent && g_source_shader_method_depth==prior_shader_depth_ &&
     g_source_shader_rejected_nesting==prior_rejected_nesting_)
    g_applied_item_material=prior_applied_material_;
  else g_applied_item_material={};
}

ScopedOriginalEorRenderItem::ScopedOriginalEorRenderItem(
    uint32_t original_method_guest,const PPCContext& original_ctx,
    uint8_t* original_guest_base) noexcept {
  const bool actual_draw=IsUsaItemDrawEntry(original_method_guest);
  // All three original entrypoints take geometry in r3 and engine in r4.
  // This is separate from parent-material observation and survives no parent.
  if(original_method_guest==0x82667648u || original_method_guest==0x826676c0u ||
     original_method_guest==0x8268bf98u) {
    geometry_entered_=true;
    previous_geometry_=g_engine_geometry_entry;
    previous_geometry_base_=g_engine_geometry_base;
    g_engine_geometry_entry.reset();
    g_engine_geometry_base=nullptr;
    if(original_guest_base && CaptureEnabled()) {
      const auto kind=original_method_guest==0x82667648u?
          native::EngineGeometryKind::IndexedTriangles:
          original_method_guest==0x826676c0u?native::EngineGeometryKind::Points:
          native::EngineGeometryKind::ScreenStrip;
      // Keep identity only. The original declaration setter can replace
      // the declaration object during the call (826623B8).
      if(original_ctx.r3.u32 && original_ctx.r4.u32) {
        g_engine_geometry_entry=native::EngineGeometryEntry{
            kind,original_ctx.r3.u32,original_ctx.r4.u32};
        g_engine_geometry_base=original_guest_base;
      }
    }
  }
  if(!CaptureEnabled() || !g_source_shader_method_depth ||
     g_source_shader_rejected_nesting ||
     (!actual_draw && !ProvenUsaEorRenderItemMethodEntry(original_method_guest)))
    return;
  shader_source_depth_=g_source_shader_method_depth;
  auto& parent=g_source_shader_method_stack[shader_source_depth_-1u];
  owning_shader_instance_=parent.original_shader_instance_guest;
  previous_method_=parent.original_engine_item_method_guest;
  previous_item_=parent.original_engine_render_item_guest;
  previous_context_=parent.original_engine_render_item_context_guest;
  previous_item_vtable_=parent.original_engine_render_item_vtable_guest;
  previous_material_=parent.original_engine_render_item_material_guest;
  previous_material_verified_=parent.original_engine_item_material_source_verified;
  previous_verified_=parent.original_engine_item_abi_verified;
  prior_applied_material_=g_applied_item_material;
  touched_=true;
  // Prevent one sibling item from inheriting a prior item's texture
  // descriptor before its own original source material setter executes.
  g_applied_item_material={};
  // Every sibling item re-enters via 0x82642BD4. NEVER reuse an old
  // item owner's source pointer if the next call is malformed, from
  // another engine renderer or missing a guest shader instance.
  parent.original_engine_item_method_guest=0u;
  parent.original_engine_render_item_guest=0u;
  parent.original_engine_render_item_context_guest=0u;
  parent.original_engine_render_item_vtable_guest=0u;
  parent.original_engine_render_item_material_guest=0u;
  parent.original_engine_item_material_source_verified=false;
  parent.original_engine_item_abi_verified=false;
  if(actual_draw) {
    if(!original_guest_base)return;
    auto read=[&](uint32_t address,uint8_t* data,size_t bytes){
      return ReadGuest(original_guest_base,address,reinterpret_cast<std::byte*>(data),bytes);
    };
    struct VerifiedCode {uint8_t* base=nullptr;bool valid=false;};
    static thread_local VerifiedCode code;
    if(code.base!=original_guest_base) {
      code={original_guest_base,VerifyUsaItemDrawCode(read)};
    }
    if(!code.valid)return;
    const UsaItemDrawRegisters regs{
      original_method_guest,static_cast<uint32_t>(original_ctx.lr),
      original_ctx.r3.u32,original_ctx.r4.u32,original_ctx.r31.u32,
      original_ctx.r28.u32,original_ctx.r23.u32,original_ctx.r27.u32,
      original_ctx.r30.u32,original_ctx.r24.u32,original_ctx.r19.u32};
    const auto owner=ReadUsaItemDrawOwner(regs,read);
    if(!owner || !parent.original_shader_method_vtable_verified ||
       regs.shader!=parent.original_shader_instance_guest ||
       owner->shader_vtable!=parent.original_shader_vtable_guest ||
       !ProvenUsaEorRenderItemMethodVtablePair(owner->method,owner->shader_vtable))return;
    parent.original_engine_item_method_guest=owner->method;
    parent.original_engine_render_item_guest=regs.item;
    parent.original_engine_render_item_context_guest=regs.context;
    parent.original_engine_render_item_vtable_guest=owner->item_vtable;
    parent.original_engine_render_item_material_guest=owner->material;
    parent.original_engine_item_material_source_verified=owner->material!=0u;
    parent.original_engine_item_abi_verified=true;
    // 82642C08 reapplies this item's descriptor immediately before
    // the real mesh draw. Keep that exact live binding, not an earlier
    // virtual callback's material. Actual XDK slots are rechecked at Draw.
    if(owner->material && prior_applied_material_.descriptor==owner->material)
      g_applied_item_material=prior_applied_material_;
    return;
  }
  if(!original_guest_base || !original_ctx.r3.u32 ||
     !original_ctx.r4.u32 ||
     static_cast<uint32_t>(original_ctx.lr)!=0x82642BD8u ||
     original_ctx.r3.u32!=parent.original_shader_instance_guest ||
     original_ctx.r31.u32!=original_ctx.r3.u32 ||
     original_ctx.r28.u32!=original_ctx.r4.u32 ||
     original_ctx.r23.u32!=original_ctx.r5.u32)
    return;
  std::array<std::byte,4> vtable_bytes{};
  if(!ReadGuest(original_guest_base,original_ctx.r3.u32,
                vtable_bytes.data(),vtable_bytes.size()))return;
  const uint32_t vtable=
      uint32_t(std::to_integer<uint8_t>(vtable_bytes[0]))<<24 |
      uint32_t(std::to_integer<uint8_t>(vtable_bytes[1]))<<16 |
      uint32_t(std::to_integer<uint8_t>(vtable_bytes[2]))<<8 |
      uint32_t(std::to_integer<uint8_t>(vtable_bytes[3]));
  if(vtable!=parent.original_shader_vtable_guest ||
     !ProvenUsaEorRenderItemMethodVtablePair(
         original_method_guest,vtable))return;
  // At source PPC 0x82642AF8 .. 0x82642B10, the original
  // EoR dispatcher called render_item->vtable+48 to obtain the
  // original source MATERIAL in r3 and saved it in callee-saved r27.
  // At bctrl 0x82642BD4, unchanged r27 therefore belongs to this
  // exact r28/r4 render item. Validate the original item's true
  // virtual table and material method before accepting the source owner.
  std::array<std::byte,4> item_vtable_bytes{};
  if(!ReadGuest(original_guest_base,original_ctx.r4.u32,
                item_vtable_bytes.data(),item_vtable_bytes.size()))
    return;
  const uint32_t item_vtable=
      uint32_t(std::to_integer<uint8_t>(item_vtable_bytes[0]))<<24 |
      uint32_t(std::to_integer<uint8_t>(item_vtable_bytes[1]))<<16 |
      uint32_t(std::to_integer<uint8_t>(item_vtable_bytes[2]))<<8 |
      uint32_t(std::to_integer<uint8_t>(item_vtable_bytes[3]));
  if(item_vtable<0x82000000u || item_vtable>0x821B1FCCu)
    return; // source .rdata, plus the real slot+48 pointer
  std::array<std::byte,4> material_method_bytes{};
  if(!ReadGuest(original_guest_base,item_vtable+48u,
                material_method_bytes.data(),material_method_bytes.size()))
    return;
  const uint32_t material_method=
      uint32_t(std::to_integer<uint8_t>(material_method_bytes[0]))<<24 |
      uint32_t(std::to_integer<uint8_t>(material_method_bytes[1]))<<16 |
      uint32_t(std::to_integer<uint8_t>(material_method_bytes[2]))<<8 |
      uint32_t(std::to_integer<uint8_t>(material_method_bytes[3]));
  if(material_method<0x821B2000u || material_method>=0x82D61523u ||
     (material_method&3u))
    return;
  parent.original_engine_item_method_guest=original_method_guest;
  parent.original_engine_render_item_guest=original_ctx.r4.u32;
  parent.original_engine_render_item_context_guest=original_ctx.r5.u32;
  parent.original_engine_render_item_vtable_guest=item_vtable;
  parent.original_engine_item_abi_verified=true;
  if(original_ctx.r27.u32) {
    std::array<std::byte,4> source_material{};
    if(ReadGuest(original_guest_base,original_ctx.r27.u32,
                 source_material.data(),source_material.size())) {
      parent.original_engine_render_item_material_guest=
          original_ctx.r27.u32;
      parent.original_engine_item_material_source_verified=true;
    }
  }
}
ScopedOriginalEorRenderItem::~ScopedOriginalEorRenderItem() noexcept {
  if(geometry_entered_) {
    g_engine_geometry_entry=previous_geometry_;
    g_engine_geometry_base=previous_geometry_base_;
  }
  if(!touched_)return;
  // Nested item invocations are permitted, but only restore into the
  // EXACT original source shader frame. Never revive stale pointers
  // after a different shader nested on top or capture was disabled.
  if(!shader_source_depth_ ||
     shader_source_depth_!=g_source_shader_method_depth) {
    g_applied_item_material={};
    return;
  }
  auto& parent=g_source_shader_method_stack[shader_source_depth_-1u];
  if(parent.original_shader_instance_guest!=owning_shader_instance_) {
    g_applied_item_material={};
    return; // the original owning shader changed; never revive stale material
  }
  // The outer item may resume after a nested render-item call. Retain its
  // source-authenticated descriptor; ReadUsaItemPixelTextures validates
  // both the actual descriptor and CURRENT hardware slot objects at Draw.
  g_applied_item_material=prior_applied_material_;
  parent.original_engine_item_method_guest=previous_method_;
  parent.original_engine_render_item_guest=previous_item_;
  parent.original_engine_render_item_context_guest=previous_context_;
  parent.original_engine_render_item_vtable_guest=previous_item_vtable_;
  parent.original_engine_render_item_material_guest=previous_material_;
  parent.original_engine_item_material_source_verified=
      previous_material_verified_;
  parent.original_engine_item_abi_verified=previous_verified_;
}

// Original USA XDK 6534 index buffer: GPU address at +24,
// allocation byte length at +28 (both PPC big endian). This capture NEVER
// trusts the address without the checked ReadGuest, nor logs game bytes.
std::shared_ptr<const OriginalGuestBufferBytes> SourceIndexBuffer(
    uint32_t object,void* guest_base,std::optional<UsaIndexBufferBinding>& binding,
    const IndexedXdkCall* requested=nullptr) {
  binding=ReadUsaIndexBufferBinding(object,ReadGuest,guest_base);
  if(!binding)return {};
  // Reject an impossible native source interval before allocating/copying
  // the resource. Explicit diagnostic capture remains unchanged.
  if(requested && !native::EngineIndexRangeFits(
      {binding->object,binding->address,binding->bytes,binding->element_bytes,binding->endian},
      requested->first_index,requested->index_count))return {};
  return g_original_buffers.Capture(object,binding->address,binding->bytes,ReadGuest,guest_base);
}

bool CaptureEnabled() noexcept {
  return xex_runtime::DirectEorSourceCallsActive() ||
         REXCVAR_GET(hulk_eor_xdk_capture);
}
bool EorReplayEnabled() noexcept {
  return xex_runtime::NativeEorReplayActive() ||
         REXCVAR_GET(hulk_eor_vulkan_replay);
}
bool SourceMeshCaptureEnabled() noexcept {
  return !xex_runtime::DirectEorSourceCallsActive() &&
         REXCVAR_GET(hulk_eor_xdk_source_mesh_capture);
}
bool SignalWitnessEnabled() noexcept {
  return !xex_runtime::DirectEorSourceCallsActive() &&
         REXCVAR_GET(hulk_eor_signal_witness);
}
bool CallsiteLedgerEnabled() noexcept {
  return !xex_runtime::DirectEorSourceCallsActive() &&
         REXCVAR_GET(hulk_eor_xdk_callsite_ledger);
}
bool PassLedgerEnabled() noexcept {
  return !xex_runtime::DirectEorSourceCallsActive() &&
         REXCVAR_GET(hulk_eor_pass_ledger);
}
namespace {
// Caller holds g_mutex. The completed call scope, not a packet cursor,
// authorizes copying the immutable source prefix. No GPU completion is
// implied by publication, including at a standalone ticket boundary.
void PublishNativePrefixLocked(bool force) noexcept {
#if defined(_WIN32) && defined(HULK_EOR_ONLY)
  if(!g_notify_exclusive_frame || !EorReplayEnabled())return;
  const auto frame=g_collector.NextFrameSequence();
  if(g_native_prefixes.Frame()!=frame && !g_native_prefixes.Begin(frame))return;
  if(!g_native_prefixes.Active(frame))return;
  // Transport loss is an owner-visible state change even if it enqueues
  // no new Draw. Wake the owner so it stops granting early admission.
  const auto invalidate=[&]() noexcept {
    if(!g_native_prefixes.Active(frame))return;
    g_native_prefixes.Invalidate(frame);
    try {g_notify_exclusive_frame();} catch(...) {}
  };
  if(!g_collector.HasCompletePrefix()) {invalidate();return;}
  const auto activity=g_source_scopes.Read();
  if(!activity.CanPublish(g_source_local_segments))return;
  const auto begin=g_native_prefixes.Position();
  if(!g_collector.NativePrefixReady(begin.command,force))return;
  try {
    auto payload=g_collector.SnapshotNativePrefix(begin);
    if(!payload) {invalidate();return;}
    if(!g_source_scopes.Matches(activity,g_source_local_segments))return;
    const gpu::NativePrefixRange range{frame,begin.command,begin.draw,
        static_cast<uint32_t>(payload->commands.size()),static_cast<uint32_t>(payload->calls.size())};
    // Push invalidates the epoch on Full or Invalid, without evicting
    // any accepted chunk. Wake the owner for all three outcomes.
    (void)g_native_prefixes.Push(range,std::move(*payload));
    g_notify_exclusive_frame();
  } catch(...) {invalidate();}
#else
  (void)force;
#endif
}
}
OriginalNativeSourceScope::OriginalNativeSourceScope(bool active,bool segment) noexcept
    :active_(active && CaptureEnabled()),segment_(segment),exception_count_(std::uncaught_exceptions()) {
  if(active_) {
    active_=g_source_scopes.Enter(segment_);
    if(active_ && segment_)++g_source_local_segments;
    if(!active_)gpu::g_original_segment_authority.Revoke();
  }
}
OriginalNativeSourceScope::~OriginalNativeSourceScope() noexcept {
  if(active_) {
    if(segment_)--g_source_local_segments;
    const bool balanced=g_source_scopes.Leave(segment_);
#if defined(_WIN32) && defined(HULK_EOR_ONLY)
    // A segment call can fail AFTER its nested issue has exported a label.
    // Do not retain source authority over an unwound original command path.
    const bool unwinding=std::uncaught_exceptions()!=exception_count_;
    if(unwinding || !balanced)gpu::g_original_segment_authority.Revoke();
    if(!unwinding && balanced && !g_source_scopes.Read().CanPublish(g_source_local_segments))return;
    try {
      std::lock_guard lock(g_mutex);
      if(unwinding || !balanced) {
        if(g_notify_exclusive_frame) {
          const auto frame=g_collector.NextFrameSequence();
          if(g_native_prefixes.Frame()!=frame)g_native_prefixes.Begin(frame);
          g_native_prefixes.Invalidate(frame);
        }
      } else
        PublishNativePrefixLocked(false);
    } catch(...) {}
#else
    (void)balanced;
#endif
  }
}
OriginalFenceIssueObservation BeginOriginalFenceIssue(uint32_t device,uint32_t packet,uint64_t source_lr,uint8_t* base) noexcept {
  if(!gpu::g_original_segment_authority.Valid() || !CaptureEnabled())return {};
  // The USA issue leaf has one proven direct caller (828863A8).
  // Recognition must precede all memory/prefix checks: an original issue
  // still executes when a native preflight fails. Otherwise the writer
  // could start after a silently lost source ticket and skip its effects.
  if(source_lr!=0x828863acull)return {};
  gpu::OriginalSegmentIssueGuard preflight_guard(gpu::g_original_segment_authority,true);
  if(!base || !device || (device&3u) ||
     uint64_t(device)+10912u>0x100000000ull ||
     !g_source_scopes.Read().CanPublish(g_source_local_segments))return {};
  try {
    std::lock_guard lock(g_mutex);
    const auto activity=g_source_scopes.Read();
    if(!activity.CanPublish(g_source_local_segments) || !g_collector.HasCompletePrefix())return {};
    const auto read=[base](uint32_t address,std::byte* out,size_t size) noexcept {
      return ReadGuest(base,address,out,size);
    };
    const auto words=ReadOriginalFenceIssueWords(device,read);
    // USA 82885A08..82885A30: the original can write both completion
    // words on CPU before submitting the packet. That is not GPU proof.
    if(words && OriginalFenceIssueCallMatches(source_lr,packet,*words)) {
      const auto external=ReadNativeEorFenceDeliveryMode(device,base);
      if(!external || !*external)return {}; // preflight guard revokes after unlocking
    }
    const auto prefix=g_collector.NextCommandPrefix();
    // The sole direct original issue call is in segment commit 828862A0,
    // not an arbitrary caller with a coincidentally equal counter.
    if(!words || !OriginalFenceIssueCallMatches(source_lr,packet,*words) ||
       !prefix || !g_source_scopes.Matches(activity,g_source_local_segments))return {};
    const OriginalFenceIssueObservation issue{g_collector.NextFrameSequence(),activity.value,
        {device,words->ticket,prefix,words->writeback},packet};
    if(!issue.frame)return {};
    // Transfer responsibility to the existing post-call issue guard.
    preflight_guard.Recorded();
    return issue;
  } catch(...) {return {};}
}
void EndOriginalFenceIssue(OriginalFenceIssueObservation issue,uint32_t returned,uint8_t* base) noexcept {
  // Once a recognized original issue ran, a missing post-call witness or
  // rejected insertion cannot be treated as an optional skipped checkpoint.
  gpu::OriginalSegmentIssueGuard issue_guard(gpu::g_original_segment_authority,issue.frame!=0u);
  if(!gpu::g_original_segment_authority.Valid() || !issue.frame || !base || !CaptureEnabled() ||
     !g_source_scopes.Matches({issue.activity},g_source_local_segments))return;
  try {
    std::lock_guard lock(g_mutex);
    if(g_collector.NextFrameSequence()!=issue.frame ||
       g_collector.NextCommandPrefix()!=issue.boundary.prefix ||
       !g_collector.HasCompletePrefix() ||
       !g_source_scopes.Matches({issue.activity},g_source_local_segments))return;
    const auto read=[base](uint32_t address,std::byte* out,size_t size) noexcept {
      return ReadGuest(base,address,out,size);
    };
    const auto issued=ReadOriginalFenceWord(issue.boundary.device+10908u,read);
    if(!issued || !gpu::MatchesOriginalTicketIssue(issue.boundary.ticket,*issued) ||
       !g_source_scopes.Matches({issue.activity},g_source_local_segments))return;
    // A mismatched/overwritten packet cannot authenticate even a label.
    // Missing marks do not change the captured graphics command stream.
    if(!issue.boundary.writeback)return;
    const auto external=ReadNativeEorFenceDeliveryMode(issue.boundary.device,base);
    if(!external || !*external)return; // issue_guard revokes authority
    const bool confirmed=ConfirmOriginalFenceIssueWords(issue.boundary.device,*issue.boundary.writeback,read) &&
        ConfirmOriginalFenceIssuePacket({issue.boundary.ticket,*issue.boundary.writeback},
            issue.packet_begin,returned,read);
    const auto after=ReadOriginalFenceWord(issue.boundary.device+10908u,read);
    if(!confirmed || !after || !gpu::MatchesOriginalTicketIssue(issue.boundary.ticket,*after) ||
       !g_source_scopes.Matches({issue.activity},g_source_local_segments))return;
    if(!gpu::g_original_segment_authority.Valid())return;
    g_collector.RecordNativeSegmentBoundary(issue.frame,issue.boundary);
    if(!g_collector.HasRecordedNativeSegmentBoundary(issue.boundary))return;
    issue_guard.Recorded();
    if(SignalWitnessEnabled()) {
      // Translate the actual issued packet through the pinned memory service.
      // Do not confuse its physical location with the two destination words.
      static uint32_t witness_count=0; // guarded by g_mutex
      if(witness_count<32768u)try {
        const auto* runtime=rex::Runtime::instance();
        const auto* memory=runtime?runtime->memory():nullptr;
        if(memory && memory->virtual_membase()==base) {
          const auto& w=*issue.boundary.writeback;
          const uint32_t cursor_packet=memory->GetPhysicalAddress(issue.packet_begin+8u);
          const uint32_t ticket_packet=memory->GetPhysicalAddress(issue.packet_begin+24u);
          const uint32_t cursor_destination=memory->GetPhysicalAddress(w.address+4u);
          const uint32_t ticket_destination=memory->GetPhysicalAddress(w.address);
          if(cursor_packet!=UINT32_MAX && ticket_packet!=UINT32_MAX &&
             cursor_destination!=UINT32_MAX && ticket_destination!=UINT32_MAX) {
            ++witness_count;
            REXLOG_INFO("[HULK/EOR-SIGNAL-ISSUE] frame={} device={:08X} ticket={:08X} prefix={} cursor_packet={:08X} ticket_packet={:08X} cursor_address={:08X} ticket_address={:08X} cursor_value={:08X} physical_cursor={:08X} physical_ticket={:08X}",
                issue.frame,issue.boundary.device,issue.boundary.ticket,issue.boundary.prefix,
                cursor_packet,ticket_packet,OriginalFencePacketAddress(w.address+4u),
                OriginalFencePacketAddress(w.address),w.EncodedCursor(),cursor_destination,ticket_destination);
          }
        }
      } catch(...) {} // Diagnostics never change original signal delivery.
    }
    PublishNativePrefixLocked(true);
#if defined(_WIN32) && defined(HULK_EOR_ONLY)
    // A standalone ticket can label commands already transferred by the
    // periodic producer. Publish the label even when no new Draw exists.
    // This event only proves original issue, not native GPU completion.
    if(g_notify_exclusive_frame && EorReplayEnabled() &&
       g_native_prefixes.Frame()==issue.frame && g_native_prefixes.Active(issue.frame)) {
      if(!g_collector.HasRecordedNativeSegmentBoundary(issue.boundary) ||
         !g_source_scopes.Matches({issue.activity},g_source_local_segments)) {
        g_native_prefixes.Invalidate(issue.frame);
      } else {
        (void)g_native_prefixes.PushCheckpoint(issue.frame,issue.boundary,{});
      }
      // A rejected checkpoint must wake the same owner as an accepted one.
      g_notify_exclusive_frame();
    }
#endif
  } catch(...) {}
}
std::optional<DeliveredFrame> TakeCompletedPpcFrame() {
  std::lock_guard lock(g_mutex);
  return g_frames_for_native.Take();
}
bool ReplayNextVerifiedPpcFrame(
    std::span<const native::VerifiedXdkResourceWitness> witnesses,
    const native::FrameGeometry& output,
    std::span<const model::UploadedOriginalModel* const> residents,
    const aot::ShaderBank& shaders,const aot::EffectCatalog& effects,
    const aot::ReflectionBank& reflection,aot::ShaderBindingBackend& gpu,
    uint64_t expected_original_frame_sequence,
    bool* reached_gpu) {
  // Preserve a truthful outcome for the caller: some failures happen
  // before ANY Vulkan work and must retain the existing NativeX image.
  if(reached_gpu)*reached_gpu=false;
  // Refuse incomplete engine/host provenance BEFORE consuming the only
  // immutable guest Present snapshot. No guest memory, GPU render targets,
  // or Vulkan swapchain may be touched by a rejected candidate.
  if (!CaptureEnabled() || !EorReplayEnabled() ||
      !output.direct_engine_path_ready ||
      !native::HasFullNativeCompositePixels(
          output.world,output.composite,output.backbuffer) ||
      witnesses.empty() || residents.empty() || !shaders.size() ||
      !effects.EffectCount() ||
      effects.ShaderCount()!=shaders.expected() ||
      reflection.size()!=shaders.expected())
    return false;
  // The caller MUST already be the exclusive render-thread presenter.
  // Inspect the immutable guest Present snapshot without holding g_mutex
  // across timeline checks. An ineligible frame remains available for replay.
  std::shared_ptr<const Frame> preview;
  uint64_t missed=0;
  {
    std::lock_guard lock(g_mutex);
    preview=g_frames_for_native.Peek();
    missed=g_frames_for_native.MissedSinceTake();
  }
  if(!preview)return false;
  const uint64_t sequence=preview->sequence;
  // A frame prepared from the genuine EoR engine must not be paired with
  // another XDK Present that arrived during material/PSO preparation.
  if(expected_original_frame_sequence &&
     sequence!=expected_original_frame_sequence)return false;
  // A worker stalled behind the PPC producer can lose one or more complete
  // mailbox frames. Reject the newest frame if any intervening Present was
  // overwritten, but DISCARD that stale epoch by exact sequence; otherwise
  // MissedSinceTake stays nonzero forever and native replay can never recover.
  // The next independent fully captured frame starts with zero missed loss.
  if(missed) {
    preview.reset(); // source snapshot no longer authorizes any GPU work
    std::lock_guard lock(g_mutex);
    if(g_frames_for_native.DiscardIfSequence(sequence))
      g_verified_worker_frame.reset(); // never reuse its stale owner
    return false;
  }
  if(!ValidateOriginalCommandTimeline(*preview))return false;
  try {
    // This eligibility check is read-only: no PSO, RT or GPU writes.
    if(!gpu.CanReplayOriginalXdkTimeline(*preview))return false;
  } catch (...) {return false;}
  if(!CaptureEnabled() || !EorReplayEnabled())
    return false;
  // A concurrent Present can replace the candidate while the GPU backend
  // checks the timeline. Reject stale sequence and any overwritten frames.
  preview.reset();
  std::optional<DeliveredFrame> delivered;
  {
    std::lock_guard lock(g_mutex);
    delivered=g_frames_for_native.TakeIfSequence(sequence);
  }
  if(!delivered || delivered->overwritten_since_take)return false;
  try {
    // All previous checks are read-only. This is the FIRST point at which
    // native GPU work may start. Never classify earlier rejections as
    // device-render failures that suppress the working NativeX Present.
    // Source-only ABI/material/PSO rejection is not a GPU failure.
    // The AOT forwarding backend marks this only at actual BeginScene,
    // BEFORE a possible partial Vulkan attachment bind or driver throw.
    native::ReplayDeliveredResourceScene(*delivered,witnesses,output,
                                          residents,shaders,effects,reflection,gpu,
                                          reached_gpu);
    return true;
  } catch (...) {
    // Keep the FIRST actual replay failure visible in NativeX's existing
    // log. Previously the original Draw/stage diagnostic was discarded
    // here, leaving only a generic "no Vulkan image" message.
    if(delivered->frame.sequence<=5 || delivered->frame.sequence%120==0) {
      try { throw; }
      catch(const std::exception& error) {
        REXLOG_WARN("[HULK/EOR-REPLAY] frame={} rejected native replay: {}; "
                    "no verified Vulkan image claimed",
                    delivered->frame.sequence,error.what());
      } catch (...) {
        REXLOG_WARN("[HULK/EOR-REPLAY] frame={} rejected native replay "
                    "(unknown exception); no verified Vulkan image claimed",
                    delivered->frame.sequence);
      }
    }
    return false;
  }
}
// Caller holds g_mutex, so the recorded header belongs to this exact
// Present and Draw ordinal in either the full or identity-only path.
static void ObserveBoundShaderIdentity(RawDraw& draw,uint32_t vertex,
                                      uint32_t pixel,uint8_t* guest_base) {
  if (!g_original_shader_capture_index ||
      g_collector.NextDrawOrdinal() >= FrameCapture::kMaxDraws)return;
  const auto& sources = *g_original_shader_capture_index;
  const uint64_t frame = g_collector.NextFrameSequence();
  const uint32_t ordinal = g_collector.NextDrawOrdinal();
  // Keep independently matched ambiguous candidates from the SAME read.
  // Retrying guest object reads for each pairing can observe a different
  // allocation, and repeats the expensive header and physical hashes.
  auto v=aot::ObserveOriginalBoundXdkShader(sources,vertex,aot::Stage::Vertex,
      ReadGuest,guest_base,frame,ordinal,nullptr,true);
  auto p=aot::ObserveOriginalBoundXdkShader(sources,pixel,aot::Stage::Pixel,
      ReadGuest,guest_base,frame,ordinal,nullptr,true);
  auto vs=v ? aot::ResolveOriginalLiveXdkShaderSource(sources,*v,vertex,
      aot::Stage::Vertex,frame,ordinal) : std::nullopt;
  auto ps=p ? aot::ResolveOriginalLiveXdkShaderSource(sources,*p,pixel,
      aot::Stage::Pixel,frame,ordinal) : std::nullopt;
  if(v && p && g_original_effect_capture_catalog) {
    const auto& effects=*g_original_effect_capture_catalog;
    if(vs && !ps && !p->alias_live_physical.empty()) {
      p->alias_paired_pixel_source=effects.UniquePixelForVertex(*vs);
      if(p->alias_paired_pixel_source)
        ps=aot::ResolveOriginalLiveXdkShaderSource(sources,*p,pixel,
            aot::Stage::Pixel,frame,ordinal);
    } else if(ps && !vs && !v->alias_live_physical.empty()) {
      v->alias_paired_vertex_source=effects.UniqueVertexForPixel(*ps);
      if(v->alias_paired_vertex_source)
        vs=aot::ResolveOriginalLiveXdkShaderSource(sources,*v,vertex,
            aot::Stage::Vertex,frame,ordinal);
    } else if(!vs && !ps && aot::SelectJointOriginalLiveAliasPair(
        sources,effects,*v,*p,vertex,pixel,frame,ordinal)) {
      vs=aot::ResolveOriginalLiveXdkShaderSource(sources,*v,vertex,
          aot::Stage::Vertex,frame,ordinal);
      ps=aot::ResolveOriginalLiveXdkShaderSource(sources,*p,pixel,
          aot::Stage::Pixel,frame,ordinal);
    }
    if(vs && ps)
      draw.observed_live_eor_effect_pass=aot::ResolveOriginalLiveEorEffectPass(
          sources,effects,*v,*p,vertex,pixel,frame,ordinal);
    // A paired alias is valid only with its independently authenticated
    // partner and exact original effect. Never publish an unresolved alias.
    if(!draw.observed_live_eor_effect_pass) {
      if(v->alias_paired_vertex_source)vs.reset();
      if(p->alias_paired_pixel_source)ps.reset();
    }
  }
  if(vs)draw.observed_live_vertex_shader_header=std::move(v);
  if(ps)draw.observed_live_pixel_shader_header=std::move(p);
}
namespace {
void RefreshObservedOriginalPassAtDraw(RawDraw& draw,uint8_t* base) noexcept {
  if(!draw.original_engine_shader_method || !draw.observed_vs_matrices)return;
  auto& owner=*draw.original_engine_shader_method;
  const auto& live=*draw.observed_vs_matrices;
  if(!owner.original_shader_method_vtable_verified ||
     !ProvenUsaEorShaderMethodVtablePair(owner.original_shader_method_guest,
          owner.original_shader_vtable_guest) ||
     live.original_guest_device!=draw.gpr[0] ||
     !live.original_vs_guest_object || !live.original_ps_guest_object) {
    ClearOriginalShaderPassObservation(owner);
    return;
  }
  const auto context=ReadUsaLiveShaderMaterialContext(
      owner.original_shader_instance_guest,owner.original_shader_vtable_guest,ReadGuest,base);
  const auto selected=context?g_source_pass_history.Find(base,*context,ReadGuest):std::nullopt;
  if(!context || !selected || !OriginalLivePassMatches(*context,*selected,ReadGuest,base)) {
    // A stale engine attribution must not block the independently
    // authenticated direct XDK runtime Draw or claim its old textures.
    ClearOriginalShaderPassObservation(owner);
    return;
  }
  // A newer invalid setter is not a license to fall back to an older
  // pass. Read the original material record again, and replace the
  // attribution only if both live XDK stages independently agree.
  // Identical stage handles and pass index do not prove that the
  // record or sampler table has remained immutable. Read it every Draw.
  auto recovered=owner;
  ReadOriginalPassAtSource(recovered,*context,*selected,base);
  if(recovered.original_pass_state_record_captured &&
     recovered.original_pass_sampler_slots_verified &&
     recovered.original_pass_vs_xdk_guest_object==live.original_vs_guest_object &&
     recovered.original_pass_ps_xdk_guest_object==live.original_ps_guest_object)
    owner=std::move(recovered);
  else {
    // A different material can bind the same two stages. A failed
    // current-state read is never evidence for the previous material.
    // Clear the obsolete pass; runtime admission still requires genuine
    // live shader/fetch/geometry evidence and exact texture ownership.
    ClearOriginalShaderPassObservation(owner);
  }
}
struct OriginalFontEndEntry {uint8_t* base=nullptr;uint32_t owner=0,stack=0,lr=0;};
thread_local OriginalFontEndEntry g_font_end_entry;
bool RecoverOriginalFontWrapperScope(RawDraw& draw,
    const std::optional<UsaInlineFontWitness>& witness,uint8_t* base) {
  if(draw.kind!=Kind::EndVertices || draw.function!=0x8288D8F8u ||
     draw.lr!=0x82676344u || !draw.observed_vs_matrices)return false;
  // A matching stage pair is not sufficient to identify the font
  // instance: different live EFont objects can share Font_Main.
  const auto& live=*draw.observed_vs_matrices;
  if(!witness)return false;
  const auto instance=witness->instance;
  // Even with a successful wrapper witness, the top of the TLS stack
  // may be an unrelated nested shader. Recover the exact active EFont
  // method before consulting its observed state index. Rejected nesting
  // cannot supply any additional scope. The live pass is re-read below.
  const auto active_scopes=g_source_shader_rejected_nesting?
      std::span<const OriginalEorShaderMethodAtDraw>{}:
      std::span<const OriginalEorShaderMethodAtDraw>{
          g_source_shader_method_stack.data(),g_source_shader_method_depth};
  if(const auto* scope=FindUsaInlineFontMethodScope(draw,instance,active_scopes);
     scope && (!draw.original_engine_shader_method ||
               scope!=&*draw.original_engine_shader_method))
    draw.original_engine_shader_method=*scope;
  // USA shader instances keep the active material context at +48, the
  // same source field checked by ReadOriginalPassAtSource. Revalidate it
  // even if the currently bound VS/PS and font instance are unchanged.
  uint32_t material_context=0;
  if(instance && instance<=UINT32_MAX-48u) {
    std::array<std::byte,4> bytes{};
    if(ReadGuest(base,instance+48u,bytes.data(),bytes.size()))
      for(const auto byte:bytes)
        material_context=(material_context<<8)|std::to_integer<uint8_t>(byte);
  }
  // A newer setter for this exact material is authoritative. Otherwise
  // the verified live method scope supplies the state index, NOT its old
  // captured state bytes. Read the current record for every inline batch:
  // identical shader objects and state index do not imply immutable state.
  const bool last_matches=g_last_source_pass.base==base &&
      g_last_source_pass.context==material_context;
  const auto older=last_matches?std::optional<uint32_t>{}:
      g_source_pass_history.Find(base,material_context,ReadGuest);
  const auto selected_state=SelectUsaInlineFontPassState(
      draw,instance,material_context,last_matches?g_last_source_pass.state:older.value_or(0u),
      last_matches || older.has_value());
  if(!selected_state || !OriginalLivePassMatches(material_context,*selected_state,ReadGuest,base)) {
    draw.original_engine_shader_method.reset();
    return false;
  }
  // The actual live wrapper has proved a DIFFERENT font instance. Do not
  // let stale TLS ownership authorize its declaration or glyph batch.
  if(draw.original_engine_shader_method &&
     draw.original_engine_shader_method->original_shader_instance_guest!=instance)
    draw.original_engine_shader_method.reset();
  // Preserve other genuine engine observations only when they belong
  // to the exact same recovered font instance and vtable.
  OriginalEorShaderMethodAtDraw owner{};
  if(draw.original_engine_shader_method) {
    const auto& prior=*draw.original_engine_shader_method;
    if(prior.original_shader_method_guest==0x8266A0C0u &&
       prior.original_shader_vtable_guest==0x8206ED6Cu &&
       prior.original_shader_instance_guest==instance &&
       prior.original_shader_method_vtable_verified &&
       prior.nesting_depth && prior.nesting_depth<=16u)owner=prior;
  }
  owner.original_shader_method_guest=0x8266A0C0u;
  owner.original_shader_instance_guest=instance;
  owner.original_shader_vtable_guest=0x8206ED6Cu;
  owner.original_shader_method_vtable_verified=true;
  if(!owner.nesting_depth)owner.nesting_depth=1; // exact observed wrapper call
  ReadOriginalPassAtSource(owner,material_context,*selected_state,base);
  if(!owner.original_pass_material_context_guest || !owner.original_pass_state_one_based ||
     !owner.original_pass_sampler_slots_verified || !(owner.original_pass_sampler_slot_mask&1u) ||
     !live.original_vs_guest_object || !live.original_ps_guest_object ||
     owner.original_pass_vs_xdk_guest_object!=live.original_vs_guest_object ||
     owner.original_pass_ps_xdk_guest_object!=live.original_ps_guest_object) {
    // A failed re-read must not leave the old pass attached to this Draw.
    draw.original_engine_shader_method.reset();
    return false;
  }
  // The ordinary Draw validation will independently authenticate stage
  // binding and the exact SPIR-V effect, and capture the actual bytes.
  draw.original_engine_shader_method=owner;
  return true;
}
}
void DispatchOriginalFontEndWrapper(PPCContext& ctx,uint8_t* base,PPCFunc* original) {
  struct Restore {
    OriginalFontEndEntry previous;
    ~Restore(){g_font_end_entry=previous;}
  } restore{g_font_end_entry};
  g_font_end_entry={base,ctx.r3.u32,ctx.r1.u32,static_cast<uint32_t>(ctx.lr)};
  (*original)(ctx,base);
}
void DispatchOriginalRetainedSetTexture(PPCContext& ctx,uint8_t* base,PPCFunc* original) {
  const auto device=ctx.r3.u32,slot=ctx.r4.u32,next=ctx.r5.u32;
  if(!base || !device || slot>=16u || !CaptureEnabled()) {
    (*original)(ctx,base);return;
  }
  const auto read=[&](uint32_t address,std::byte* out,size_t size) noexcept {
    return ReadGuest(base,address,out,size);
  };
  static thread_local uint8_t* verified_base=nullptr;
  static thread_local bool verified=false;
  if(verified_base!=base) {
    verified_base=base;
    verified=OriginalSetTextureBodyMatches(read);
  }
  if(!verified) {(*original)(ctx,base);return;}
  OriginalRetainedTextureHistory::Call call;
  {
    std::lock_guard lock(g_mutex);
    const auto before=!next?ReadRetainedTextureSlot(device,slot,read):std::nullopt;
    const auto header=before && before->object?
        ReadRetainedTextureHeader(before->object,read):std::nullopt;
    call=g_retained_texture_bindings.Begin(base,device,slot,next,before,header);
  }
  try {(*original)(ctx,base);}
  catch(...) {
    std::lock_guard lock(g_mutex);
    g_retained_texture_bindings.Finish(base,call,{});
    throw;
  }
  {
    std::lock_guard lock(g_mutex);
    const auto after=call.candidate?ReadRetainedTextureSlot(device,slot,read):std::nullopt;
    g_retained_texture_bindings.Finish(base,call,after);
  }
}
template <typename Context>
void CapturePpcDrawWithContext(Kind kind, uint32_t guest, const Context& ctx,
                               uint8_t* guest_base) {
  if (!CaptureEnabled()) return;
  const EorHookTimer profile{g_draw_hook_cost};
  EorDrawPhaseTimer phases;
  RawDraw draw{
      kind, guest, static_cast<uint32_t>(ctx.lr),
      {ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32,
       ctx.r7.u32, ctx.r8.u32, ctx.r9.u32, ctx.r10.u32}};
  draw.source_r11=ctx.r11.u32;
  // Direct rendering takes priority over the separate research-only full
  // buffer dump. A persisted diagnostic checkbox must not force megabytes
  // of copies for each Draw in a frame already rejected by the shader gate.
  const bool replay=EorReplayEnabled();
  const bool diagnostic_mesh=!replay &&
      SourceMeshCaptureEnabled();
  // A failed Present must not starve the genuine texture owner cache.
  // Original EoR material scopes can establish immutable archive ownership
  // even if another Draw made this frame ineligible for presentation.
  // One unknown VS/PS/effect makes a Present ineligible, but must not
  // suppress source authentication of later original Draws. Hulk can issue
  // thousands of world/UI draws after an early unsupported source shader:
  // skipping them hid their genuine XDK objects, engine-method ownership,
  // material texture keys and geometry from the source-to-native bridge.
  // Continue the normal lightweight per-Draw provenance capture so the
  // complete source sequence can be accounted for. The expensive shader
  // constant and mesh snapshots remain gated by g_frame_shader_complete
  // below, and a failed shader still prohibits native GPU submission.
  // The engine shader virtual method was entered with its actual PPC
  // this object, and its first word matched the original USA vtable.
  // Preserve the CALLER of this inner original XDK draw. No new witness
  // flags are inferred: the original mesh/material/effect remains separate.
  if(!g_source_shader_rejected_nesting && g_source_shader_method_depth)
    draw.original_engine_shader_method=
        g_source_shader_method_stack[g_source_shader_method_depth-1];
  // The original source-proven USA 6534 device holds actual VS constants
  // at +1920; capture the 3D World/ViewProj/Previous/Sky registers before
  // the original Draw executes. Do not infer original EoR model identity,
  // camera owner, or SPIR-V UBO layout from these register values.
  std::optional<OriginalShaderObjects> identity_only;
  std::optional<UsaInlineFontWitness> font_witness;
  if(kind==Kind::DrawIndexedVertices || kind==Kind::DrawVertices ||
     kind==Kind::DrawVerticesUP || kind==Kind::DrawIndexedVerticesUP ||
     kind==Kind::EndVertices) {
    // Rejected city frames contain hundreds of Draws. Preserve live
    // shader identities and ordinals while avoiding unused device snapshots.
    // Viable frames, engine scopes and explicit research retain full data.
    if(replay && !g_frame_shader_complete.load(std::memory_order_relaxed) &&
       !draw.original_engine_shader_method &&
       kind!=Kind::EndVertices &&
       draw.lr!=0x826676A8u && draw.lr!=0x8268BFE4u &&
       !SourceMeshCaptureEnabled()) {
      // The already-ineligible frame still retains authentic live VS/PS
      // objects and exact source identities. A parentless ordinary Draw
      // cannot acquire an EoR material/geometry owner by reading its
      // full device matrices, surfaces and textures a second time.
      // Preserve the independently pinned geometry wrappers and font path.
      const auto objects=CaptureUsaShaderObjects(ctx.r3.u32,ReadGuest,guest_base);
      if(objects && objects->vertex)identity_only=objects;
    }
    if(!identity_only)
      draw.observed_vs_matrices=CaptureUsaVsMatrices(
          ctx.r3.u32,ReadGuest,guest_base);
    if(draw.observed_vs_matrices) {
      if(kind==Kind::EndVertices) {
        try {
          const auto& entry=g_font_end_entry;
          font_witness=ResolveUsaInlineFontWitness(draw,
              entry.base==guest_base?entry.owner:0u,
              entry.base==guest_base?entry.stack:0u,entry.base==guest_base?entry.lr:0u,
              ctx.r31.u32,ctx.r1.u32,ReadGuest,guest_base);
          if(!font_witness && !g_source_shader_rejected_nesting) {
            // ResolveUsaInlineFontWitness already tried the raw r31 route.
            // A failed unproved AOT register must not veto an independently
            // authenticated ancestor. A real entry for this device still
            // vetoes fallback; the ancestor still proves the live declaration,
            // allocation, unique owner and exact call or glyph count.
            const auto ancestor=RecoverUsaInlineFontAncestorWithoutEntry(
                draw,ctx.r1.u32,entry.base==guest_base?entry.owner:0u,
                entry.base==guest_base?entry.lr:0u,
                std::span<const OriginalEorShaderMethodAtDraw>{
                    g_source_shader_method_stack.data(),g_source_shader_method_depth},
                ReadGuest,guest_base);
            if(ancestor) {
              font_witness=ancestor->geometry;
              draw.original_engine_shader_method=ancestor->owner;
            }
          }
          (void)RecoverOriginalFontWrapperScope(draw,font_witness,guest_base);
        } catch(const std::bad_alloc&) { /* Keep real Draw and reject unproved owner. */ }
      }
      if(draw.original_engine_shader_method) {
        // Inline EFont has its own verified wrapper recovery above.
        // World and buffered UI Draws need the same live-context repair.
        if(kind!=Kind::EndVertices || !font_witness)RefreshObservedOriginalPassAtDraw(draw,guest_base);
        auto& owner=*draw.original_engine_shader_method;
        const auto& actual=*draw.observed_vs_matrices;
        // The method stack may contain observations from an earlier pass.
        // Recompute per-Draw flags rather than retaining a stale true value
        // when an interleaved material changes the bound XDK objects.
        owner.original_pass_vs_ps_xdk_binding_verified=
           owner.original_pass_material_context_guest &&
           owner.original_pass_state_one_based &&
           owner.original_pass_vs_xdk_guest_object &&
           owner.original_pass_ps_xdk_guest_object &&
           actual.original_guest_device==ctx.r3.u32 &&
           actual.original_vs_guest_object==
               owner.original_pass_vs_xdk_guest_object &&
           actual.original_ps_guest_object==
               owner.original_pass_ps_xdk_guest_object;
        owner.original_pass_live_texture_objects_present=false;
        if(owner.original_pass_vs_ps_xdk_binding_verified &&
           owner.original_pass_sampler_slots_verified) {
          bool all_source_slots_have_real_guest_textures=true;
          for(uint32_t slot=0u;slot<16u;++slot) {
            if((owner.original_pass_sampler_slot_mask &
                (uint16_t(1u)<<slot)) &&
               !actual.original_texture_guest_objects[slot]) {
              all_source_slots_have_real_guest_textures=false;
              break;
            }
          }
          owner.original_pass_live_texture_objects_present=
              all_source_slots_have_real_guest_textures;
        }
      }

    }
  }
  // ORIGINAL USA Decal engine PPC (0x8265B420) directly calls XDK
  // DrawIndexedVertices from 0x8265B538 after loading its per-Draw
  // source render-item into r28. The decoded original instructions are:
  //   guest geometry = PPC BE32(r28+0x3C)
  //   SetStreamSource VB descriptor = geometry+0x18
  //   SetIndices      IB descriptor = geometry+0x38
  // Do not apply this ABI to any OTHER shader class/Draw. Verify the
  // live XDK device actually holds these same original guest identities
  // before tagging a real engine->GPU geometry ownership edge.
  if(kind==Kind::DrawIndexedVertices && draw.lr==0x8265B53Cu &&
     draw.original_engine_shader_method && draw.observed_vs_matrices) {
    auto& owner=*draw.original_engine_shader_method;
    const auto& gpu=*draw.observed_vs_matrices;
    if(owner.original_shader_method_guest==0x8265B420u &&
       owner.original_shader_vtable_guest==0x82066504u &&
       owner.original_shader_method_vtable_verified &&
       owner.original_shader_instance_guest==ctx.r31.u32 &&
       owner.source_r4_through_r7[3]==ctx.r27.u32 &&
       ctx.r28.u32 && ctx.r28.u32<=UINT32_MAX-0x3Cu-4u) {
      std::array<std::byte,4> original{};
      if(ReadGuest(guest_base,ctx.r28.u32+0x3Cu,
                   original.data(),original.size())) {
        const uint32_t geometry=
            uint32_t(std::to_integer<uint8_t>(original[0]))<<24 |
            uint32_t(std::to_integer<uint8_t>(original[1]))<<16 |
            uint32_t(std::to_integer<uint8_t>(original[2]))<<8 |
            uint32_t(std::to_integer<uint8_t>(original[3]));
        if(geometry && geometry<=UINT32_MAX-0x38u &&
           gpu.original_vertex_buffer_guest_objects[0]==geometry+0x18u &&
           gpu.original_index_buffer_guest_object==geometry+0x38u &&
           gpu.original_guest_device==draw.gpr[0]) {
          owner.original_decal_render_item_guest=ctx.r28.u32;
          owner.original_decal_geometry_guest=geometry;
          owner.original_decal_xdk_vb_ib_binding_verified=true;
        }
      }
    }
  }
  const auto read_material_textures=[&](const std::array<uint32_t,16>& bound,
      OriginalTextureOwners* witnesses,
      OriginalRawTextureWrappers* raw_wrappers) noexcept -> OriginalPixelTextureKeys {
    if(witnesses)*witnesses={};
    if(raw_wrappers)*raw_wrappers={};
    if(!draw.original_engine_shader_method || !draw.observed_vs_matrices)return {};
    const auto& owner=*draw.original_engine_shader_method;
    // A nested material can replace the thread's last descriptor before
    // this original Draw. Recover only the exact current material context;
    // the resolver rechecks the descriptor and every live XDK texture.
    const auto remembered=g_source_material_history.Find(
        guest_base,owner.original_pass_material_context_guest,ReadGuest);
    const auto applied=remembered.value_or(UsaAppliedMaterial{});
    if (owner.original_decal_item_material_binding_verified &&
        ValidOriginalDecalItemMaterialBinding(draw)) {
      return ReadUsaMaterialPixelTextures(
          owner.original_decal_material_context_guest,owner.original_decal_material_word0,
          owner.original_decal_material_word8,bound,
          ReadGuest,guest_base,witnesses,raw_wrappers);
    } else if (owner.original_engine_item_abi_verified &&
               owner.original_engine_item_material_source_verified &&
               owner.original_pass_vs_ps_xdk_binding_verified) {
      return ReadUsaItemPixelTextures(
          applied,owner.original_pass_material_context_guest,
          owner.original_engine_render_item_material_guest,
          bound,ReadGuest,guest_base,
          witnesses,raw_wrappers);
    } else if (owner.original_pass_vs_ps_xdk_binding_verified &&
               owner.original_pass_sampler_slots_verified &&
               applied.context &&
               applied.context==
                   owner.original_pass_material_context_guest &&
               applied.descriptor &&
               applied.selector &&
               applied.parameters &&
               applied==ReadUsaAppliedMaterial(
                   owner.original_pass_material_context_guest,
                   applied.descriptor,ReadGuest,guest_base)) {
      // EFontShader and other non-Decal EoR classes can bind an original
      // material without the independent per-item descriptor ABI. The
      // setter is observed in THIS original shader-method TLS scope;
      // compare the descriptor's CURRENT game bytes, pass material context
      // and bound XDK texture-object pointers before claiming a texture
      // archive hash. Never infer an atlas from a similar shader or logo.
      // Original 825F84C0 applies sampler STATE records. The
      // independent material row at 825F87B0 binds textures, including
      // slots whose sampler state was inherited. Do not erase an
      // exact ERTexture -> live XDK object merely because no sampler
      // setter appeared for that slot in this pass. Actual shader
      // sampling and live fetch controls are still checked below.
      return ReadUsaMaterialPixelTextures(
          owner.original_pass_material_context_guest,
          applied.selector,applied.parameters,
          bound,
          ReadGuest,guest_base,witnesses,raw_wrappers);
    }
    return {};
  };
  if(draw.observed_vs_matrices)
    draw.original_pixel_texture_keys=read_material_textures(
        draw.observed_vs_matrices->original_texture_guest_objects,
        &draw.original_pixel_texture_owners,
        &draw.original_pixel_texture_raw_wrappers);
  // Three source-defined USA geometry callsites have an engine owner even
  // when a virtual material method was not active. Validate the original
  // caller AND the wrapper's tail branch once per immutable guest image.
  if(draw.observed_vs_matrices &&
     (draw.lr==0x826676A8u || draw.lr==0x8268BFE4u || draw.lr==0x82667718u)) {
    struct SourceImage {uint8_t* base=nullptr;bool indexed=false,quad=false,points=false;};
    static thread_local SourceImage image;
    if(image.base!=guest_base) {
      image={guest_base,false,false,false};
      // These are raw-byte FNV-1a fingerprints from the section-mapped
      // USA loaded image. Do not derive them from PE file offsets (VA-ImageBase).
      const auto fingerprint=[&](uint32_t addr,size_t size,uint64_t expected) {
        std::array<std::byte,256> bytes{};
        if(size>bytes.size() || !ReadGuest(guest_base,addr,bytes.data(),size))return false;
        uint64_t hash=0xcbf29ce484222325ull;
        for(size_t i=0;i<size;++i)
          hash=(hash^std::to_integer<uint8_t>(bytes[i]))*0x100000001b3ull;
        return hash==expected;
      };
      const bool stream_contract=
          fingerprint(0x826761d8u,0x58u,0xd9a6beb94b40ebb3ull) &&
          fingerprint(0x82676230u,0x54u,0xb1cc4dbda55f56f8ull) &&
          fingerprint(0x826623b8u,0xb0u,0xa3a06d21b2949455ull) &&
          fingerprint(0x8287e650u,0xf8u,0x848b23574c037c27ull);
      const bool index_contract=fingerprint(0x82676190u,0x44u,0x324b2480e66dd44eull);
      image.indexed=stream_contract && index_contract &&
                    fingerprint(0x82667648u,0x78u,0xd34f839f3b155fd4ull) &&
                    fingerprint(0x82676288u,0x34u,0xc7f5b83530a2bfedull);
      image.quad=stream_contract && fingerprint(0x8268bf98u,0x64u,0x6644db577deaebd1ull) &&
                 fingerprint(0x826762c0u,0x28u,0x30aec5671f9f3f59ull);
      image.points=stream_contract && index_contract && fingerprint(0x826676c0u,0x70u,0x72a12b5eecbee6edull) &&
                   fingerprint(0x826762c0u,0x28u,0x30aec5671f9f3f59ull);
    }
    if((draw.lr==0x826676A8u && image.indexed) ||
       (draw.lr==0x8268BFE4u && image.quad) ||
       (draw.lr==0x82667718u && image.points)) {
      // Resolve the authentic engine binding after its setters run, not
      // at entry: lazy declaration realization may replace the pointer.
      if(g_engine_geometry_entry && g_engine_geometry_base==guest_base) {
        const auto word=[&](uint32_t address)->std::optional<uint32_t>{
          std::array<std::byte,4> bytes{};
          if(!ReadGuest(guest_base,address,bytes.data(),bytes.size()))return {};
          return MaterialWord(bytes.data());
        };
        const auto prepared=native::ReadBoundEngineGeometry(*g_engine_geometry_entry,word);
        if(prepared)draw.original_geometry_wrapper=ValidateEngineGeometrySubmission(draw,*prepared);
      }
      // An incomplete optional parent must not poison a real Draw that
      // has independently verified geometry. Remove ONLY the failed
      // attribution; do not remove the Draw or promote any shader or
      // texture. The direct runtime path still requires exact resources.
      // Point ownership is newly recovered. Preserve its original parent
      // attribution until an actual live source frame confirms the new route.
      if(draw.original_geometry_wrapper && !draw.original_geometry_wrapper->point_list &&
         !OriginalGeometryWrapperHasValidParent(draw))
        draw.original_engine_shader_method.reset();
    }
  }
  // Keep buffer revisions and their Draw in the same Present epoch.
  phases.Next(); // source device, material and wrapper reads
  std::lock_guard lock(g_mutex);
  phases.Next(); // producer contention with consumer
  // Learn authentic material texture ownership before shader admission.
  // An otherwise incomplete frame still contains useful exact ERTexture
  // bindings from the Draws whose material owner was actually observed.
  for(const auto& witness:draw.original_pixel_texture_owners)
    if(witness.asset)g_original_texture_owners.Remember(witness,ReadGuest,guest_base);
  // Read both objects from this Draw's device shadow. UI, intro and world
  // Draws can bind shaders outside an observed engine shader-method scope.
  // Every source Draw must authenticate its own bound VS/PS and EoR
  // effect, even after an earlier Draw made this Present ineligible.
  // The old g_frame_shader_complete shortcut silently discarded ALL later
  // shader identities when the 5194-program AOT bank was complete, so the
  // bridge could never establish full coverage or identify valid later
  // materials. Only expensive constant/mesh snapshots are short-circuited.
  if(draw.observed_vs_matrices &&
     draw.observed_vs_matrices->original_guest_device==draw.gpr[0])
    ObserveBoundShaderIdentity(draw,draw.observed_vs_matrices->original_vs_guest_object,
                               draw.observed_vs_matrices->original_ps_guest_object,guest_base);
  else if(identity_only)
    ObserveBoundShaderIdentity(draw,identity_only->vertex,identity_only->pixel,guest_base);
  // Depth-only draws already read the fixed state to classify the absent
  // PS. Keep that exact same Draw snapshot for native pipeline creation.
  std::optional<OriginalXdkFixedGraphicsState> stage_fixed;
  if(draw.observed_vs_matrices) {
    const auto& live=*draw.observed_vs_matrices;
    draw.original_pixel_stage=CaptureUsaPixelStageKind(live.original_guest_device,
        {live.original_vs_guest_object,live.original_ps_guest_object},ReadGuest,guest_base,
        replay?&stage_fixed:nullptr);
  } else if(identity_only)
    draw.original_pixel_stage=CaptureUsaPixelStageKind(draw.gpr[0],*identity_only,ReadGuest,guest_base);
  if(replay && !HasOriginalDrawProgram(draw)) {
    // Preserve the very first failed original program pairing in a source
    // Present. A later incomplete-frame shortcut must never hide WHICH
    // genuine XDK Draw first blocked the independent EoR replay.
    const bool first=g_frame_shader_complete.exchange(
        false,std::memory_order_relaxed);
    if(first) {
      const auto frame=g_collector.NextFrameSequence();
      if(frame<=5 || frame%120u==0u)
        REXLOG_WARN("[HULK/EOR-FIRST-SHADER-GAP] frame={} draw={} "
                    "XDK=0x{:08X} LR=0x{:08X} vs_object=0x{:08X} "
                    "ps_object=0x{:08X} source_vs={} source_ps={} effect_pass={}",
                    frame,g_collector.NextDrawOrdinal(),draw.function,draw.lr,
                    draw.observed_vs_matrices ?
                        draw.observed_vs_matrices->original_vs_guest_object : 0u,
                    draw.observed_vs_matrices ?
                        draw.observed_vs_matrices->original_ps_guest_object : 0u,
                    bool(draw.observed_live_vertex_shader_header),
                    bool(draw.observed_live_pixel_shader_header),
                    bool(draw.observed_live_eor_effect_pass));
    }
  }
  phases.Next(); // shader identity and owner resolution
  // Keep observing later genuine shader/material identities after the first
  // gap, but do not repeatedly copy full guest registers and mesh allocations
  // for an already unpresentable frame. Explicit mesh research can still
  // request those copies, independent of normal gameplay.
  // The final timeline gate rejects invalid engine parents and unsupported
  // Draw ABIs even with complete VS/PS coverage. Apply the SAME gate before
  // copying megabytes of live guest memory for a frame that cannot replay.
  // The optional engine-method attribution for EndVertices may be
  // stale even when the real 82676328 entry owns a valid immediate
  // stream. Do not poison this epoch before the independent geometry
  // path can prove that allocation. All ordinary Draws keep the early
  // parent gate. The final snapshot gate checks the retained parent.
  const auto& inline_entry=g_font_end_entry;
  const bool may_recover_inline_owner=kind==Kind::EndVertices &&
      inline_entry.base==guest_base && inline_entry.owner &&
      ProvenUsaXdkDirectBlCaller(draw.function,draw.lr)==0x82676328u;
  if(replay && ((!may_recover_inline_owner && !OriginalGeometryWrapperHasValidParent(draw)) ||
      (kind==Kind::DrawIndexedVertices && !DecodeOriginalIndexedXdkCall(draw)) ||
      (kind==Kind::DrawVertices && !DecodeOriginalVerticesXdkCall(draw)) ||
      kind==Kind::DrawVerticesUP || kind==Kind::DrawIndexedVerticesUP))
    g_frame_shader_complete.store(false,std::memory_order_relaxed);
  const bool verified_draw_program=draw.observed_vs_matrices && HasOriginalDrawProgram(draw);
  const bool capture_heavy=diagnostic_mesh ||
      (replay && verified_draw_program &&
       g_frame_shader_complete.load(std::memory_order_relaxed));
  if(replay && !capture_heavy)++g_frame_heavy_capture_skipped;
  if(capture_heavy && draw.observed_vs_matrices) {
      // Store the full register bank only for a viable replay frame or
      // explicit mesh research. The lightweight identity observer does
      // not need 256 original vertex AND pixel float4 registers:
      // later source-proven native SPIR-V material declarations can read
      // exact per-Draw shader parameters without another guest memory read.
      try {
        auto constants=std::make_shared<OriginalShaderRegisters>();
        const bool captured=EorReplayEnabled()?
            CaptureUsaReplayShaderRegisters(ctx.r3.u32,ReadGuest,guest_base,*constants,stage_fixed):
            CaptureUsaAllShaderRegisters(ctx.r3.u32,ReadGuest,guest_base,*constants);
        if(captured && constants->fixed_graphics_state && draw.original_engine_shader_method) {
          const auto& owner=*draw.original_engine_shader_method;
          const auto& live=*draw.observed_vs_matrices;
          auto& fixed=*constants->fixed_graphics_state;
          if(owner.original_pass_vs_ps_xdk_binding_verified && owner.original_pass_state_record_captured &&
             fixed.original_guest_device==live.original_guest_device) {
            const auto writes=g_source_pass_history.FindDepthWrites(guest_base,owner.original_pass_material_context_guest,
                owner.original_pass_state_one_based,live.original_guest_device,owner.original_pass_state_record,
                owner.original_pass_vertex_handle_entry_guest,owner.original_pass_pixel_handle_entry_guest);
            const auto control=fixed.ReadOriginalXenosRegister(0x2200u);
            if(writes && writes->fields && control && writes->Matches(native::DecodeLegacyDepthControl(*control)))
              fixed.original_engine_depth_writes=writes;
          }
        }
        if(captured)draw.observed_shader_constants=std::move(constants);
      } catch (const std::bad_alloc&) {
        // Never crash game logic on a diagnostic snapshot allocation.
      }
  }
  // A failed required register read cannot be repaired on the Vulkan worker.
  // Stop expensive texture/mesh acquisition for this epoch, not the live
  // shader/effect identity observer or an explicitly requested diagnostic.
  if(replay && capture_heavy && !HasRequiredReplayRegisters(draw))
    g_frame_shader_complete.store(false,std::memory_order_relaxed);
  const bool replay_geometry=replay && capture_heavy && verified_draw_program &&
      g_frame_shader_complete.load(std::memory_order_relaxed);
  if(replay_geometry && g_original_shader_capture_index) {
    const auto& sources=*g_original_shader_capture_index;
    if(auto& vertex=draw.observed_live_vertex_shader_header;
       vertex && draw.observed_shader_constants && draw.observed_shader_constants->valid_vertex_fetch) {
      try {
        if(const auto sha=aot::ResolveOriginalLiveXdkShaderSource(
              sources,*vertex,draw.observed_vs_matrices->original_vs_guest_object,
              aot::Stage::Vertex,g_collector.NextFrameSequence(),g_collector.NextDrawOrdinal())) {
          vertex->vertex_sampling=aot::CaptureOriginalVertexSamplerControls(
              *vertex,*sha,ReadGuest,guest_base,g_vertex_sampling,&sources,CompareGuestBytes);
          if(vertex->vertex_sampling)
            for(uint32_t slot=0;slot<4u;++slot) {
              if(!(vertex->vertex_sampling->sampled_slots&(1u<<slot)))continue;
              const auto bound=draw.observed_vs_matrices->original_vertex_texture_guest_objects[slot];
              if(const auto owner=g_original_texture_owners.Find(bound,ReadGuest,guest_base))
                draw.original_vertex_texture_owners[slot]=*owner;
            }
        }
      } catch(const std::bad_alloc&) { /* No source policy means no verified VS texture draw. */ }
    }
    if(auto& pixel=draw.observed_live_pixel_shader_header;
       pixel && EorReplayEnabled() && draw.observed_shader_constants) {
      try {
        if(const auto sha=aot::ResolveOriginalLiveXdkShaderSource(
              sources,*pixel,draw.observed_vs_matrices->original_ps_guest_object,
              aot::Stage::Pixel,g_collector.NextFrameSequence(),g_collector.NextDrawOrdinal())) {
          pixel->pixel_sampling=aot::CaptureOriginalPixelSamplerControls(
              *pixel,*sha,ReadGuest,guest_base,g_pixel_sampling,&sources,CompareGuestBytes);
          if(pixel->pixel_sampling) {
            auto& live=*draw.observed_vs_matrices;
            for(uint32_t slot=0;slot<16u;++slot) {
              const auto bit=uint16_t(1u<<slot);
              if(!(pixel->pixel_sampling->sampled_slots&bit))continue;
              auto& witness=draw.original_pixel_texture_owners[slot];
              uint32_t retained_runtime_object=0;
              // Original SetTexture(NULL) clears the software pointer,
              // not the hardware fetch. Admit the retained owner only
              // when its live header and the actual six fetch words agree.
              if(!live.original_texture_guest_objects[slot] &&
                 (draw.observed_shader_constants->valid_pixel_fetch&bit)) {
                const auto retained=g_retained_texture_bindings.Find(guest_base,
                    live.original_guest_device,slot,draw.observed_shader_constants->pixel_fetch[slot]);
                if(retained) {
                  const auto header=ReadRetainedTextureHeader(retained->object,
                      [&](uint32_t address,std::byte* out,size_t size) noexcept {
                        return ReadGuest(guest_base,address,out,size);
                      });
                  if(header && *header==retained->header &&
                      *header==draw.observed_shader_constants->pixel_fetch[slot]) {
                    auto owner=g_original_texture_owners.Find(retained->object,ReadGuest,guest_base);
                    const bool resolved=g_collector.HasPriorResolveDestination(
                        live.original_guest_device,retained->object);
                    // The normal material snapshot skipped this zero CPU
                    // slot. Re-run the exact live descriptor proof for
                    // the authenticated retained object, not for a guessed
                    // archive hash. A prior Resolve remains authoritative.
                    if(!owner && !resolved) {
                      owner=ReadOriginalMaterialSlotOwner(slot,retained->object,
                          [&](const std::array<uint32_t,16>& bound,
                              OriginalTextureOwners* witnesses) noexcept {
                            return read_material_textures(bound,witnesses,nullptr);
                          });
                      if(owner)g_original_texture_owners.Remember(*owner,ReadGuest,guest_base);
                    }
                    if(owner || resolved) {
                      live.original_texture_guest_objects[slot]=retained->object;
                      draw.original_retained_pixel_texture_mask|=bit;
                      if(owner && !resolved) {
                        witness=*owner;
                        draw.original_pixel_texture_keys[slot]=owner->hash;
                      }
                    } else {
                      // CPU-produced images have neither an archive owner
                      // nor a prior Resolve. Preserve only the authenticated
                      // candidate until the existing capture path proves it.
                      retained_runtime_object=retained->object;
                    }
                  }
                }
              }
              const uint32_t live_texture_object=live.original_texture_guest_objects[slot];
              if(!witness.asset && !draw.original_pixel_texture_keys[slot] &&
                 live_texture_object)
                if(const auto owner=g_original_texture_owners.Find(
                     live_texture_object,ReadGuest,guest_base)) {
                  witness=*owner;
                  draw.original_pixel_texture_keys[slot]=owner->hash;
                }
              // A normal 16-slot material read can omit one direct XDK
              // object when another live slot in the same descriptor is
              // stale or no longer bound. Re-read only THIS exact sampled
              // slot against the current material row and the live device
              // object. ReadOriginalMaterialSlotOwner validates asset ->
              // wrapper -> XDK resource identity and the cache revalidates
              // the same chain again before publishing the witness.
              if(!witness.asset && !draw.original_pixel_texture_keys[slot] &&
                 live_texture_object &&
                 (draw.observed_shader_constants->valid_pixel_fetch&bit)) {
                const auto row_owner=ReadOriginalMaterialSlotOwner(slot,live_texture_object,
                    [&](const std::array<uint32_t,16>& bound,
                        OriginalTextureOwners* witnesses) noexcept {
                      return read_material_textures(bound,witnesses,nullptr);
                    });
                if(row_owner && row_owner->xdk==live_texture_object) {
                  g_original_texture_owners.Remember(*row_owner,ReadGuest,guest_base);
                  if(const auto verified=g_original_texture_owners.Find(
                         live_texture_object,ReadGuest,guest_base)) {
                    witness=*verified;
                    draw.original_pixel_texture_keys[slot]=verified->hash;
                  }
                }
              }
              // CPU-produced images can be bound to either immediate
              // geometry or the original buffered frontend quad. Resource
              // identity is determined by the live fetch, not Draw kind.
              // In particular, USA 8268BFE4 uses a four-vertex triangle
              // strip. It may sample the very same movie image as EndVertices.
              // Native graph Resolve ownership still takes precedence.
              const bool frontend_quad=kind==Kind::DrawVertices &&
                  draw.function==0x8288DF30u && draw.lr==0x8268BFE4u &&
                  draw.gpr[1]==6u && draw.gpr[2]==0u && draw.gpr[3]==4u;
              const auto runtime_object=live.original_texture_guest_objects[slot]?
                  live.original_texture_guest_objects[slot]:retained_runtime_object;
              const auto& fetch=draw.observed_shader_constants->pixel_fetch[slot];
              const bool valid_fetch=(draw.observed_shader_constants->valid_pixel_fetch&(1u<<slot))!=0u;
              // The object pointer alone is not enough. The original USA
              // ERTexture stores the same six fetch words at object+0x1c;
              // require an exact readable match before allowing physical
              // RAM capture for an otherwise unowned direct XDK sampler.
              const bool has_native_resolve=runtime_object &&
                  g_collector.HasPriorResolveDestination(live.original_guest_device,runtime_object);
              const bool unowned_runtime_candidate=runtime_object && valid_fetch &&
                  !witness.asset && !draw.original_pixel_texture_keys[slot] && !has_native_resolve;
              const bool live_texture_header_verified=unowned_runtime_candidate &&
                  OriginalTextureObjectHeaderMatchesFetch(runtime_object,fetch,
                      [&](uint32_t address,std::byte* out,size_t size) noexcept {
                        return ReadGuest(guest_base,address,out,size);
                      });
              if(unowned_runtime_candidate && !live_texture_header_verified) {
                static thread_local uint64_t last_header_failure_key=0;
                uint64_t key=0xcbf29ce484222325ull;
                const auto mix=[&](uint32_t word) {
                  for(unsigned b=0;b<4;++b)
                    key=(key^uint8_t(word>>(b*8u)))*0x100000001b3ull;
                };
                mix(runtime_object);for(const auto word:fetch)mix(word);
                if(key!=last_header_failure_key) {
                  REXLOG_WARN("[HULK/EOR-RUNTIME-TEXTURE] Draw={} LR=0x{:08X} slot={} object=0x{:08X} capture=object-header-unreadable-or-mismatched fetch={:08X}/{:08X}/{:08X}/{:08X}/{:08X}/{:08X}",
                      g_collector.NextDrawOrdinal(),draw.lr,slot,runtime_object,
                      fetch[0],fetch[1],fetch[2],fetch[3],fetch[4],fetch[5]);
                  last_header_failure_key=key;
                }
              }
              const auto raw_wrapper=draw.original_pixel_texture_raw_wrappers[slot];
              const bool raw_wrapper_verified=raw_wrapper &&
                  MatchesOriginalRawTextureWrapper(raw_wrapper,runtime_object,
                      ReadGuest,guest_base);
              // The exact live ERTexture header is an independent resource
              // ownership witness. It permits a normal buffered world Draw
              // to snapshot its real texture without inventing an archive
              // hash or relying on one of three unrelated geometry wrappers.
              const bool engine_indexed=HasVerifiedOriginalEngineIndexedGeometry(draw);
              // Keep the capture admission proof explicit. Every route below
              // is independently authenticated; do not make the runtime-pixel
              // failure report depend only on the ERTexture-header route.
              const bool capture_authorized=
                  kind==Kind::EndVertices || frontend_quad || raw_wrapper_verified ||
                  engine_indexed || live_texture_header_verified;
              if(capture_authorized && runtime_object && !witness.asset &&
                 !draw.original_pixel_texture_keys[slot] &&
                 !has_native_resolve && valid_fetch) {
                static RuntimePixelFrameCache images;
                static RuntimePixelDecodeCache decoded;
                static RuntimePixelReadBudget reads;
                const auto epoch=g_collector.NextFrameSequence();
                images.Begin(epoch);reads.Begin(epoch);
                draw.original_runtime_pixel_images[slot]=CaptureOriginalRuntimePixelBinding(
                    live.original_texture_guest_objects[slot],draw.original_retained_pixel_texture_mask,
                    slot,retained_runtime_object,[&](uint32_t object) {
                      RuntimePixelCaptureFailure failure=RuntimePixelCaptureFailure::None;
                      auto image=CaptureRuntimePixelImage(object,fetch,
                          [&](uint32_t address,std::byte* data,size_t size){
                            return reads.Charge(size) &&
                                ReadOriginalPhysical(guest_base,address,data,size);
                          },std::min<size_t>(16u<<20,reads.Remaining()),&decoded,&failure);
                      const bool decoded_image=bool(image);
                      auto admitted=images.Adopt(std::move(image));
                      if(capture_authorized && !admitted) {
                        static thread_local uint64_t last_failure_key=0;
                        uint64_t key=0xcbf29ce484222325ull;
                        const auto mix=[&](uint32_t word) {
                          for(unsigned b=0;b<4;++b)
                            key=(key^uint8_t(word>>(b*8u)))*0x100000001b3ull;
                        };
                        mix(object);mix(draw.lr);mix(slot);
                        for(const auto word:fetch)mix(word);
                        if(key!=last_failure_key) {
                          REXLOG_WARN("[HULK/EOR-RUNTIME-TEXTURE] Draw={} LR=0x{:08X} slot={} object=0x{:08X} capture={} authorized={} header={} engine_indexed={} raw_wrapper={} frontend_quad={} immediate={} fetch={:08X}/{:08X}/{:08X}/{:08X}/{:08X}/{:08X}",
                              g_collector.NextDrawOrdinal(),draw.lr,slot,object,
                              decoded_image? "frame-cache-budget" : RuntimePixelCaptureFailureName(failure),
                              capture_authorized,live_texture_header_verified,engine_indexed,
                              raw_wrapper_verified,frontend_quad,kind==Kind::EndVertices,
                              fetch[0],fetch[1],fetch[2],fetch[3],fetch[4],fetch[5]);
                          last_failure_key=key;
                        }
                      }
                      return admitted;
                    });
              }
            }
          }
        }
      } catch(const std::bad_alloc&) { /* Missing source policy rejects only direct replay. */ }
    }
  }
  // The exact original Font_Main pass has an independently verified
  // BaseMap s0. Recover its live archive owner even when the generic
  // pixel-fetch analyzer cannot establish its own sampled-slot metadata.
  // No atlas is guessed: the cache revalidates ERTexture -> XDK binding.
  if(replay_geometry) {
    (void)RecoverUsaFontAtlasOwner(draw,g_original_texture_owners,ReadGuest,guest_base);
    draw.original_font_fetch=CaptureUsaFontFetchAtDraw(draw,ReadGuest,guest_base);
  }
  phases.Next(); // constants, fetches and runtime pixel snapshots
  // Only a requested direct Vulkan render performs byte-exact guest
  // resource capture; diagnostics-only XDK observer is unaffected.
  // EndVertices still belongs to the command timeline even when a previous
  // Draw made this epoch ineligible for replay. In that case the real
  // glyph bytes cannot rescue the epoch; avoid another guest allocation
  // copy for every HUD string. Retain full capture for viable replay and
  // explicit mesh diagnostics, and preserve the standalone observer.
  if(kind==Kind::EndVertices && draw.observed_vs_matrices &&
     (!replay || diagnostic_mesh || replay_geometry)) {
    try {
      const char* failure=nullptr;
      uint32_t wrapper=ctx.r31.u32,stack=ctx.r1.u32,entry_lr=0;
      // The source-defined 82676328 wrapper saves r3 in a nonvolatile
      // register that may be host-local in generated PPC. Prefer the
      // actual entry argument only when its source owner points at the
      // current device and the nested call has the exact EndVertices LR.
      const auto& entry=g_font_end_entry;
      if(font_witness) {
        wrapper=font_witness->wrapper;
        stack=font_witness->stack;
        entry_lr=font_witness->entry_lr;
      } else if(entry.base==guest_base && entry.lr==0x8266A0B8u &&
         draw.function==0x8288D8F8u && draw.lr==0x82676344u &&
         entry.owner && entry.stack>=96u) {
        std::array<std::byte,4> word{};
        if(ReadGuest(guest_base,entry.owner,word.data(),word.size())) {
          uint32_t device=0;
          for(auto byte:word)device=(device<<8)|std::to_integer<uint8_t>(byte);
          if(device==draw.gpr[0]) {
            wrapper=entry.owner;
            // Generated AOT may keep its adjusted r1 host-local. Never
            // fabricate a materialized stack frame by subtracting 96
            // from the saved entry SP: those bytes can belong to stale
            // calls. Use the actual nested context only when it observed
            // the source prologue; otherwise rely on the verified live
            // wrapper, allocation, declaration and Font_Main stage pair.
            if(stack!=entry.stack-96u)stack=0;
            entry_lr=entry.lr;
          }
        }
      }
      draw.inline_glyphs=CaptureUsaInlineGlyphs(
          draw,wrapper,stack,ReadGuest,guest_base,g_original_glyph_buffers,&failure,entry_lr);
      // The same original wrapper serves other shaders. If the
      // font-specific owner cannot be proven, capture the exact generic
      // immediate stream from the REAL wrapper entry, not old VB0.
      // A valid glyph allocation alone does not establish Font_Main
      // material/atlas ownership. If that specialized route cannot bind
      // the real atlas, try the same original bytes via the normal
      // direct-XDK material path. Its live sampler checks stay mandatory.
      const bool specialized_font_ready=!replay_geometry ||
          (draw.original_font_fetch && ui::ResolveUsaInlineFontLayout(draw));
      if((!draw.inline_glyphs || !OriginalGeometryWrapperHasValidParent(draw) ||
          !specialized_font_ready) && entry.base==guest_base) {
        draw.inline_vertices=CaptureUsaInlineRuntimeVertices(draw,entry.owner,
            ReadGuest,guest_base,g_original_glyph_buffers,entry.lr,
            &draw.inline_topology_witness);
        if(!draw.inline_vertices && draw.inline_topology_witness) {
          const auto& topology=*draw.inline_topology_witness;
          if(topology.primitive==kOriginalRectList)
            failure="original immediate RECTLIST wrapper, declaration or payload proof invalid";
          else if(topology.primitive==kOriginalLineList || topology.primitive==kOriginalLineStrip)
            failure="original immediate line source proof or geometry invalid";
          else if(topology.primitive==kOriginalPointList)
            failure="original immediate point source proof failed";
          else if(!VerifiedRuntimeTriangleListCount(topology.primitive,topology.vertex_count))
            failure="original immediate topology or element count unsupported";
          else failure="original immediate declaration or payload capture failed";
        }
        if(draw.inline_vertices) {
          draw.inline_glyphs.reset();
          failure=nullptr;
          // Only the independently captured original allocation permits
          // dropping an invalid OPTIONAL engine attribution. Never drop
          // the Draw, fabricate its owner or waive the direct runtime
          // shader/texture proofs. Keep valid attribution for other passes.
          if(!OriginalGeometryWrapperHasValidParent(draw))
            draw.original_engine_shader_method.reset();
        }
      }
      draw.inline_capture_failure=failure;
      if(replay_geometry && !draw.inline_glyphs && !draw.inline_vertices && failure) {
        const auto frame=g_collector.NextFrameSequence();
        if(frame<=5 || frame%120u==0u)
          REXLOG_WARN("[HULK/EOR-FONT-GAP] frame={} draw={} reason={}",
                      frame,g_collector.NextDrawOrdinal(),failure);
      }
    } catch(const std::bad_alloc&) {
      draw.inline_capture_failure="inline capture allocation failure";
    }
  } else if(kind==Kind::EndVertices) {
    draw.inline_capture_failure=draw.observed_vs_matrices ?
        "earlier replay admission rejected this epoch" : "missing live device state";
  }
  if(kind!=Kind::EndVertices && (diagnostic_mesh || replay_geometry) &&
     draw.observed_vs_matrices) {
    try {
      const auto& state=*draw.observed_vs_matrices;
      // Source snapshots are deduplicated by the existing per-Present
      // full-byte checked cache. Repeated Xbox Draws retain identical GPU
      // buffer owners; changed vertex skinning creates a new generation.
      // The per-Present immutable allocation budget is shared by all 16
      // streams. Prioritize the mandatory vertex/index pair BEFORE optional
      // stale bound slots: otherwise an unused slot 15 can exhaust the budget
      // and turn a valid real DrawIndexed into a missing source IB.
      {
        draw.captured_vertex_bindings=true;
        // Authenticated EoR geometry owns its declaration independently
        // of the device shadow. Other original draws retain the observer.
        const auto declaration_owner=draw.original_geometry_wrapper ?
            draw.original_geometry_wrapper->declaration :
            state.original_vertex_declaration_guest_object;
        draw.vertex_declaration=native::ReadEngineVertexDeclaration(
            declaration_owner,[&](uint32_t address,std::byte* data,size_t size){
              return ReadGuest(guest_base,address,data,size);
            });
        const auto capture_stream=[&](uint32_t slot) {
          const uint32_t object=state.original_vertex_buffer_guest_objects[slot];
          auto& binding=draw.vertex_bindings[slot];
          // These three source-proven EoR methods bind stream 0 at offset
          // zero. Native preparation uses their actual resource allocation
          // and engine stride without decoding device vertex fetch registers.
          if(slot==0 && draw.original_geometry_wrapper &&
             draw.original_geometry_wrapper->vertex_stride) {
            const auto& owner=*draw.original_geometry_wrapper;
            const auto word=[&](uint32_t address)->std::optional<uint32_t>{
              std::array<std::byte,4> bytes{};
              if(!ReadGuest(guest_base,address,bytes.data(),bytes.size()))return {};
              return MaterialWord(bytes.data());
            };
            if(owner.vertex==object)
              if(const auto native_buffer=native::ReadEngineVertexAllocation(
                    owner.vertex,owner.vertex_stride,word))
                binding=UsaVertexStreamBinding{native_buffer->object,native_buffer->address,
                    native_buffer->bytes,0u,native_buffer->bytes,native_buffer->stride};
          } else binding=ReadUsaVertexStreamBinding(
              state.original_guest_device,slot,object,ReadGuest,guest_base);
          if(binding)draw.source_vertex_streams[slot]=g_original_buffers.Capture(object,
              binding->allocation_address,binding->allocation_bytes,ReadGuest,guest_base);
        };
        // SetStreamSource retains old bindings. A missing declaration is
        // a hard replay rejection, so do not read any IB/VB allocations
        // for this Draw merely because stale stream objects are still bound.
        // Observer-only mesh research retains its original all-stream path.
        const uint16_t streams=draw.vertex_declaration ? draw.vertex_declaration->streams :
            (replay ? uint16_t{0} : UINT16_MAX);
        if(kind==Kind::DrawIndexedVertices && (!replay || draw.vertex_declaration)) {
          // For authenticated EoR geometry the index resource belongs to
          // the engine object. Other original draws retain the observer.
          const uint32_t index_owner=draw.original_geometry_wrapper &&
              draw.original_geometry_wrapper->index ?
              draw.original_geometry_wrapper->index:state.original_index_buffer_guest_object;
          const bool strict=replay && !diagnostic_mesh;
          const auto requested=strict?DecodeOriginalIndexedXdkCall(draw):std::nullopt;
          if(!strict || requested)
            draw.source_ib=SourceIndexBuffer(index_owner,guest_base,draw.index_binding,
                requested?&*requested:nullptr);
        }
        // The index interval is mandatory for every indexed replay path.
        // A rejected interval cannot be rescued by copying vertex streams.
        // Explicit diagnostics still retain their original capture behavior.
        if(!replay || diagnostic_mesh || kind!=Kind::DrawIndexedVertices ||
           HasRequiredReplayIndexPayload(draw)) {
          if(streams&1u)capture_stream(0);
          draw.source_vb0=draw.source_vertex_streams[0];
          for(uint32_t slot=1;slot<draw.source_vertex_streams.size();++slot)
            if((streams&(1u<<slot)) && state.original_vertex_buffer_guest_objects[slot])capture_stream(slot);
        }
      }
    } catch (const std::bad_alloc&) {
      draw.source_vb0.reset();
      draw.source_ib.reset();
      draw.source_vertex_streams={};
    }
  }
  if(replay && capture_heavy &&
     (!OriginalGeometryWrapperHasValidParent(draw) || !HasRequiredReplaySnapshot(draw)))
    g_frame_shader_complete.store(false,std::memory_order_relaxed);
  g_collector.Record(std::move(draw));
}

void CapturePpcDraw(Kind kind,uint32_t guest,const PPCContext& ctx,
                    uint8_t* guest_base) {
  CapturePpcDrawWithContext(kind,guest,ctx,guest_base);
}
template <typename Context>
void CapturePpcCommandWithContext(CommandKind kind,uint32_t guest,
                       const Context& ctx,uint8_t* guest_base) {
  if(!CaptureEnabled())return;
  const EorHookTimer profile{g_command_hook_cost};
  RawCommand event{kind,guest,static_cast<uint32_t>(ctx.lr),
                   {ctx.r3.u32,ctx.r4.u32,ctx.r5.u32,ctx.r6.u32,
                    ctx.r7.u32,ctx.r8.u32,ctx.r9.u32,ctx.r10.u32},
                   UINT32_MAX};
  // The engine publishes the logical screen at actual device creation.
  // Capture only at Clear/Resolve, not thousands of Draws, and retain
  // the original device ownership witness in the immutable FIFO entry.
  if(EorReplayEnabled() &&
     (kind==CommandKind::ClearF || kind==CommandKind::Resolve))
    event.captured_engine_screen=ReadOriginalEngineScreen(event.gpr[0],
        [guest_base](uint32_t address,std::byte* out,size_t size) noexcept {
          return ReadGuest(guest_base,address,out,size);
        });
  // Copy original guest data while ClearF's pointers still refer to
  // the actual command arguments. No guest memory writes or RT guessing.
  if(kind==CommandKind::ClearF) {
    event.captured_clear=CaptureOriginalXdkClearF(
        event.gpr,ctx.f1.f64,ReadGuest,guest_base);
    if(event.captured_clear && EorReplayEnabled() &&
       g_frame_shader_complete.load(std::memory_order_relaxed)) {
      auto targets=CaptureUsaVsMatrices(event.gpr[0],ReadGuest,guest_base);
      auto fixed=CaptureUsaFixedGraphicsState(event.gpr[0],ReadGuest,guest_base);
      if(targets && (fixed || ReadLogicalClearImages(*targets,event.captured_clear->flags))) {
        try {
          event.captured_clear_targets=std::make_shared<const OriginalVsMatrices>(std::move(*targets));
          if(fixed)event.captured_clear_fixed=std::make_shared<const OriginalXdkFixedGraphicsState>(std::move(*fixed));
        } catch(const std::bad_alloc&) {
          // Preserve the original ClearF call-through. An incomplete
          // snapshot must never authorize a partially captured scene.
          event.captured_clear_targets.reset();
          event.captured_clear_fixed.reset();
        }
      }
      if(!event.captured_clear_targets)
        g_frame_shader_complete.store(false,std::memory_order_relaxed);
    }
  }
  if(kind==CommandKind::Resolve) {
    event.captured_resolve=CaptureOriginalColorResolveRegion(event.gpr,ReadGuest,guest_base);
    // The original Resolve reads r6's destination texture header before
    // any copy. Capture the independently allocated 2D color/depth
    // destination here, not just the shape of the source attachment.
    if(event.captured_resolve && event.gpr[1]<=4u &&
       EorReplayEnabled()) {
      event.captured_resolve_destination=ReadOriginalResolveDestination(event.gpr[3],
          [guest_base](uint32_t address,std::byte* out,size_t size) noexcept {
            return ReadGuest(guest_base,address,out,size);
          });
    }
    if(event.captured_resolve && event.gpr[1]<=4u &&
       (event.gpr[1] || event.gpr[2] || event.gpr[4] || EorReplayEnabled())) {
      if(auto state=CaptureUsaVsMatrices(event.gpr[0],ReadGuest,guest_base)) {
        event.captured_resolve_raster=state->raster;
        const auto slot=event.gpr[1];
        if(slot<4u && state->original_color_attachments)
          event.captured_resolve_color_owner=(*state->original_color_attachments)[slot].guest_object;
        else if(!slot)event.captured_resolve_color_owner=state->original_rt0_guest_object;
        if(((slot<4u && event.captured_resolve_color_owner) ||
            (slot==4u && state->original_depth_guest_object)) && EorReplayEnabled()) {
          const auto fixed=CaptureUsaFixedGraphicsState(event.gpr[0],ReadGuest,guest_base);
          // A Resolve consumes a logical image, not the raster pipeline.
          // Preserve its authentic object if the compatibility register
          // shadow is unavailable. Only the independent lifetime/graph
          // proof can authorize that copy.
          const auto logical_depth=slot==4u && state->original_depth_description && state->original_depth_extent?
              ReadIndependentLogicalSurfaceShape(*state->original_depth_description,
                  state->original_depth_guest_object,*state->original_depth_extent,true):std::nullopt;
          const auto logical_color=slot<4u?ReadLogicalColorSnapshot(*state,slot,
              event.captured_resolve_color_owner):std::nullopt;
          if(fixed || logical_color || (logical_depth && logical_depth->samples==1u)) {
            try {
              event.captured_resolve_targets=std::make_shared<const OriginalVsMatrices>(std::move(*state));
              if(fixed)event.captured_resolve_fixed=std::make_shared<const OriginalXdkFixedGraphicsState>(*fixed);
            } catch(const std::bad_alloc&) {
              event.captured_resolve_targets.reset();
              event.captured_resolve_fixed.reset();
            }
          }
        }
      }
    }
  }
  std::lock_guard lock(g_mutex);
  if(EorReplayEnabled() && kind==CommandKind::ClearF &&
     (!event.captured_clear || event.captured_clear->flags!=event.gpr[1]))
    g_frame_shader_complete.store(false,std::memory_order_relaxed);
  g_collector.RecordCommand(event);
}

void CapturePpcCommand(CommandKind kind,uint32_t guest,
                       const PPCContext& ctx,uint8_t* guest_base) {
  CapturePpcCommandWithContext(kind,guest,ctx,guest_base);
}
void CaptureOriginalSourceCall(OriginalSourceCall role,uint32_t guest,
    const PPCContext& ctx,uint8_t* base) {
  if(!CaptureEnabled())return;
  switch(role) {
    case OriginalSourceCall::DrawVertices: CapturePpcDraw(Kind::DrawVertices,guest,ctx,base); break;
    case OriginalSourceCall::DrawIndexedVertices: CapturePpcDraw(Kind::DrawIndexedVertices,guest,ctx,base); break;
    case OriginalSourceCall::DrawIndexedVerticesUP: CapturePpcDraw(Kind::DrawIndexedVerticesUP,guest,ctx,base); break;
    case OriginalSourceCall::DrawVerticesUP: CapturePpcDraw(Kind::DrawVerticesUP,guest,ctx,base); break;
    case OriginalSourceCall::SetRenderTarget: CapturePpcCommand(CommandKind::SetRenderTarget,guest,ctx,base); break;
    case OriginalSourceCall::SetDepthStencilSurface: CapturePpcCommand(CommandKind::SetDepthStencilSurface,guest,ctx,base); break;
    case OriginalSourceCall::ClearF: CapturePpcCommand(CommandKind::ClearF,guest,ctx,base); break;
    case OriginalSourceCall::Resolve: CapturePpcCommand(CommandKind::Resolve,guest,ctx,base); break;
    case OriginalSourceCall::BeginTiling: CapturePpcCommand(CommandKind::BeginTiling,guest,ctx,base); break;
    case OriginalSourceCall::EndTiling: CapturePpcCommand(CommandKind::EndTiling,guest,ctx,base); break;
    case OriginalSourceCall::Present: CapturePpcCommand(CommandKind::Present,guest,ctx,base); break;
    default: break;
  }
}

int32_t CaptureOriginalXexSourceCall(
    uint32_t function,const HulkXexPpcRegistersV1& source,
    uint8_t* base) noexcept {
  if(!base)return HULK_XEX_BRIDGE_INVALID_ARGUMENT;
  if(!CaptureEnabled())return HULK_XEX_BRIDGE_CAPTURE_DISABLED;
  try {
    // Preserve the XEX guest's native r[32]/f[32]/lr layout. The view
    // exposes only registers consumed by EoR source capture; it does not
    // construct or alias the old ReXGlue PPCContext.
    auto registers=source;
    guest::XexPpcContextView<HulkXexPpcRegistersV1> context(registers);
    switch(function) {
      case HULK_XEX_D3DDEVICE_DRAW_VERTICES:
        CapturePpcDrawWithContext(Kind::DrawVertices,function,context,base);
        break;
      case HULK_XEX_D3DDEVICE_DRAW_INDEXED_VERTICES:
        CapturePpcDrawWithContext(Kind::DrawIndexedVertices,function,context,base);
        break;
      case HULK_XEX_D3DDEVICE_DRAW_INDEXED_VERTICES_UP:
        CapturePpcDrawWithContext(Kind::DrawIndexedVerticesUP,function,context,base);
        break;
      case HULK_XEX_D3DDEVICE_DRAW_VERTICES_UP:
        CapturePpcDrawWithContext(Kind::DrawVerticesUP,function,context,base);
        break;
      case HULK_XEX_D3DDEVICE_END_VERTICES:
        CapturePpcDrawWithContext(Kind::EndVertices,function,context,base);
        break;
      case HULK_XEX_D3DDEVICE_SET_RENDER_TARGET:
        CapturePpcCommandWithContext(CommandKind::SetRenderTarget,function,context,base);
        break;
      case HULK_XEX_D3DDEVICE_SET_DEPTH_STENCIL_SURFACE:
        CapturePpcCommandWithContext(CommandKind::SetDepthStencilSurface,function,context,base);
        break;
      case HULK_XEX_D3DDEVICE_CLEAR_F:
        CapturePpcCommandWithContext(CommandKind::ClearF,function,context,base);
        break;
      case HULK_XEX_D3DDEVICE_RESOLVE:
        CapturePpcCommandWithContext(CommandKind::Resolve,function,context,base);
        break;
      case HULK_XEX_D3DDEVICE_BEGIN_TILING:
        CapturePpcCommandWithContext(CommandKind::BeginTiling,function,context,base);
        break;
      case HULK_XEX_D3DDEVICE_END_TILING:
        CapturePpcCommandWithContext(CommandKind::EndTiling,function,context,base);
        break;
      case HULK_XEX_D3DDEVICE_SWAP:
        CapturePpcCommandWithContext(CommandKind::Present,function,context,base);
        FinishOriginalPresent();
        break;
      default:
        return HULK_XEX_BRIDGE_UNHANDLED;
    }
    return HULK_XEX_BRIDGE_OK;
  } catch(...) {
    return HULK_XEX_BRIDGE_EXCEPTION;
  }
}
#if !defined(HULK_EOR_ONLY)
void EndPpcHook(native_x_renderer::Call kind) {
  if(kind==native_x_renderer::Call::kPresent)FinishOriginalPresent();
}
#endif
void FinishOriginalPresent() {
  if (!CaptureEnabled()) return;
  const auto profile_start=EorProfileClock::now();
  Frame frame;
  // Observer-only mode remains a research tool. The retail native path
  // must not build a cumulative PPC caller database on every Present.
  const bool callsite_ledger=!EorReplayEnabled() ||
      CallsiteLedgerEnabled();
  bool complete_timeline=false;
  std::vector<CallsiteEvidenceRecord> hot;
  uint64_t untracked=0;
  uint32_t heavy_skipped=0;
  bool profile_report=false;
  uint64_t draw_ns=0,command_ns=0;
  std::array<uint64_t,5> phase_ns{};
  OriginalGuestBufferCaptureStats buffer_stats{};
  double present_gap_ms=0;
  {
    std::lock_guard lock(g_mutex);
#if defined(_WIN32) && defined(HULK_EOR_ONLY)
    // Finish the transport epoch before the existing complete-frame
    // capture moves its vectors. No accepted prefix can disappear.
    PublishNativePrefixLocked(true);
    if(g_native_prefixes.Frame()==g_collector.NextFrameSequence()) {
      const auto sequence=g_collector.NextFrameSequence();
      const auto position=g_native_prefixes.Position();
      const bool complete=g_native_prefixes.Close(sequence,
          g_collector.NextCommandPrefix(),g_collector.NextDrawOrdinal());
      if(sequence<=10u || sequence%120u==0u) {
        REXLOG_INFO("[HULK/EOR-NATIVE-PREFIX] frame={} transferred_commands={}/{} transferred_draws={}/{} complete={} queued={}",
            sequence,position.command,g_collector.NextCommandPrefix(),position.draw,
            g_collector.NextDrawOrdinal(),complete,g_native_prefixes.Size());
      }
    }
#endif
    frame = g_collector.Finish();
    if(g_profile_last_present!=EorProfileClock::time_point{})
      present_gap_ms=std::chrono::duration<double,std::milli>(profile_start-g_profile_last_present).count();
    g_profile_last_present=profile_start;
    draw_ns=g_draw_hook_cost.ns.exchange(0,std::memory_order_relaxed);
    command_ns=g_command_hook_cost.ns.exchange(0,std::memory_order_relaxed);
    for(size_t i=0;i<phase_ns.size();++i)
      phase_ns[i]=g_draw_phase_cost[i].ns.exchange(0,std::memory_order_relaxed);
    const bool slow=present_gap_ms>=250.0 || draw_ns>=50000000u || command_ns>=50000000u;
    profile_report=frame.sequence<=10u || frame.sequence%120u==0u ||
        (slow && (g_profile_last_report==EorProfileClock::time_point{} ||
                  profile_start-g_profile_last_report>=std::chrono::seconds(1)));
    if(profile_report)g_profile_last_report=profile_start;
    heavy_skipped=g_frame_heavy_capture_skipped;
    g_frame_heavy_capture_skipped=0;
    g_frame_shader_complete=true;
    buffer_stats=g_original_buffers.Stats();
    g_original_buffers.BeginFrame();
    g_original_glyph_buffers.Reset();
    if(callsite_ledger)g_callsite_evidence.Observe(frame);
    // This independent original PPC telemetry also works with the
    // compatibility Xenos renderer and NO compiled SPIR-V shader bank.
    // Compute once per real Present, not on every ImGui refresh. A late
    // UI query can never see half-updated VS/PS/effect counts.
    OriginalEorSourceCoverage coverage{};
    coverage.original_frame_sequence=frame.sequence;
    coverage.original_xdk_draws=static_cast<uint32_t>(frame.calls.size());
    complete_timeline=coverage.complete_xdk_timeline=
        !frame.dropped && !frame.dropped_commands &&
        ValidateOriginalCommandTimeline(frame);
    for(const auto& draw:frame.calls) {
      if(draw.source_vb0 && !draw.source_vb0->bytes.empty())
        ++coverage.original_live_vb0;
      if(draw.source_ib && !draw.source_ib->bytes.empty())
        ++coverage.original_live_ib;
      if(draw.kind==Kind::DrawIndexedVertices &&
         draw.source_vb0 && draw.source_ib &&
         !draw.source_vb0->bytes.empty() &&
         !draw.source_ib->bytes.empty())
        ++coverage.original_indexed_with_exact_buffer_bytes;
      if(draw.observed_live_vertex_shader_header)
        ++coverage.original_vs_headers;
      if(draw.observed_live_pixel_shader_header)
        ++coverage.original_ps_headers;
      if(draw.observed_live_vertex_shader_header &&
         draw.observed_live_pixel_shader_header)
        ++coverage.original_vs_ps_pairs;
      if(draw.observed_live_eor_effect_pass)
        ++coverage.original_effect_passes;
    }
    g_original_source_coverage=coverage;
    if(callsite_ledger && (frame.sequence<=5 || frame.sequence%600==0)) {
      hot=g_callsite_evidence.HotCallsites(8);
      untracked=g_callsite_evidence.UntrackedCalls();
    }
  }
  if (frame.sequence <= 5 || frame.sequence % 600 == 0) {
    uint32_t indexed = 0, verts = 0, up = 0;
    uint32_t original_shader_parented=0,original_font_draws=0;
    uint32_t decal_original_geometry_verified=0;
    uint32_t decal_original_material_descriptor_verified=0;
    uint32_t live_original_pass_vs_ps_verified=0;
    uint32_t original_source_sampler_state_verified=0;
    uint32_t original_live_xdk_texture_slot_present=0;
    uint32_t original_engine_render_item_parented=0;
    uint32_t original_engine_item_material_verified=0;
    uint32_t original_header_vs=0,original_header_ps=0;
    uint32_t original_header_pairs=0,original_effect_passes=0;
    uint32_t vertex_only_depth=0,vertex_only_no_color=0,unresolved_stage=0;
    for (const RawDraw& call : frame.calls) {
      if(call.observed_live_eor_effect_pass)++original_effect_passes;
      else if(call.observed_live_vertex_shader_header &&
              call.original_pixel_stage==OriginalPixelStageKind::VertexOnlyDepthStencil)
        ++vertex_only_depth;
      else if(call.observed_live_vertex_shader_header &&
              call.original_pixel_stage==OriginalPixelStageKind::VertexOnlyNoColor)
        ++vertex_only_no_color;
      else ++unresolved_stage;
      if(call.observed_live_vertex_shader_header)++original_header_vs;
      if(call.observed_live_pixel_shader_header)++original_header_ps;
      if(call.observed_live_vertex_shader_header &&
         call.observed_live_pixel_shader_header)++original_header_pairs;
      if(const auto& source=call.original_engine_shader_method;source) {
        ++original_shader_parented;
        if(source->original_engine_item_abi_verified &&
           ValidOriginalEorSourceRenderItem(call)) {
          ++original_engine_render_item_parented;
          if(source->original_engine_item_material_source_verified)
            ++original_engine_item_material_verified;
        }
        if(source->original_shader_method_guest==0x8266A0C0u)
          ++original_font_draws;
        if(source->original_decal_xdk_vb_ib_binding_verified &&
           ValidOriginalDecalGeometryBinding(call))
          ++decal_original_geometry_verified;
        if(source->original_decal_item_material_binding_verified &&
           ValidOriginalDecalItemMaterialBinding(call))
          ++decal_original_material_descriptor_verified;
        if(source->original_pass_vs_ps_xdk_binding_verified &&
           ValidOriginalShaderPassStageBinding(call))
          ++live_original_pass_vs_ps_verified;
        if(source->original_pass_sampler_slots_verified &&
           ValidOriginalShaderPassSamplerStateAtDraw(call))
          ++original_source_sampler_state_verified;
        if(source->original_pass_sampler_slot_mask &&
           source->original_pass_live_texture_objects_present &&
           ValidOriginalShaderPassSamplerStateAtDraw(call))
          ++original_live_xdk_texture_slot_present;
      }
      switch (call.kind) {
      case Kind::EndVertices:
      case Kind::DrawVertices: ++verts; break;
      case Kind::DrawIndexedVertices: ++indexed; break;
      case Kind::DrawVerticesUP:
      case Kind::DrawIndexedVerticesUP: ++up; break;
      }
    }
    REXLOG_INFO("[HULK/EOR-XDK-PROVENANCE] frame={} real PPC: "
                "indexed={} vertices={} UP={} dropped={} "
                "commands={} dropped_commands={} complete_timeline={} "
                "source_shader_parented={} original_font_draws={} "
                "original_decal_geometry_verified={} "
                "original_decal_material_descriptor_verified={} "
                "eor_pass_stage_vs_ps_xdk_verified={} "
                "eor_pass_sampler_state_verified={} "
                "xdk_sampler_texture_object_presence={} "
                "original_engine_render_item_parented={} "
                "original_engine_item_material_verified={}; "
                "source model hash/texture fetch identity remains unverified",
                frame.sequence,indexed,verts,up,frame.dropped,
                frame.commands.size(),frame.dropped_commands,
                complete_timeline,
                original_shader_parented,original_font_draws,
                decal_original_geometry_verified,
                decal_original_material_descriptor_verified,
                live_original_pass_vs_ps_verified,
                original_source_sampler_state_verified,
                original_live_xdk_texture_slot_present,
                original_engine_render_item_parented,
                original_engine_item_material_verified);
    REXLOG_INFO("[HULK/EOR-SOURCE-SHA] original XDK Draw frame={} "
                "virtual_header_vs_verified={} virtual_header_ps_verified={} "
                "live_vs_ps_pairs_verified={} "
                "original_effect_passes_verified={} total_draws={}; "
                "0 means source row+4 header ABI not proven, not a "
                "license to substitute ShaderEffects archive bytes",
                frame.sequence,original_header_vs,original_header_ps,
                original_header_pairs,original_effect_passes,
                frame.calls.size());
    REXLOG_INFO("[HULK/EOR-STAGE-COVERAGE] frame={} effect_pairs={} "
                "vertex_only_depth_stencil={} vertex_only_no_color={} unresolved={} "
                "vertex-only stages classified separately from effect pairs",
                frame.sequence,original_effect_passes,vertex_only_depth,vertex_only_no_color,unresolved_stage);
    REXLOG_INFO("[HULK/EOR-CAPTURE-COST] frame={} full_snapshot_skipped={} (missing pair or already rejected frame)",frame.sequence,heavy_skipped);
    for (const auto& site: hot) {
      REXLOG_INFO("[HULK/EOR-XDK-CALLSITE] XDK=0x{:08X} LR=0x{:08X} "
                  "kind={} draws={} frames={} first={} last={} "
                  "varying_r3_r10_mask=0x{:02X} nonzero_mask=0x{:02X} "
                  "untracked={} source_defined_guest_bl_caller=0x{:08X}; "
                  "USA XDK entry ABI proven, EoR engine material ABI UNVERIFIED",
                  site.xdk_function,site.caller_lr,static_cast<unsigned>(site.kind),
                  site.recorded_draws,site.frames_seen,site.first_frame,
                  site.last_frame,site.varying_gpr_mask,site.nonzero_gpr_mask,
                  untracked,
                  ProvenUsaXdkDirectBlCaller(site.xdk_function,site.caller_lr));
    }
    // Representative REAL PPC arguments, not invented engine structure
    // offsets. One sample per reported frame is enough for an ABI oracle.
    // Never log original game memory, shader contents or raw GPU buffers.
    const auto sample = callsite_ledger ? std::find_if(frame.calls.begin(), frame.calls.end(),
        [](const RawDraw& call) {
          return call.kind == Kind::DrawIndexedVertices;
        }) : frame.calls.end();
    if (sample != frame.calls.end()) {
      const auto& r = sample->gpr;
      REXLOG_INFO("[HULK/EOR-XDK-ABI] indexed_fn=0x{:08X} LR=0x{:08X}"
                  " PPC_r3_r10={:08X},{:08X},{:08X},{:08X},"
                  "{:08X},{:08X},{:08X},{:08X} (uninterpreted)",
                  sample->function, sample->lr, r[0], r[1], r[2], r[3],
                  r[4], r[5], r[6], r[7]);
    }
  }
  // A slow Vulkan worker can replace several real original frames in the
  // mailbox. Discover missing original shader pairs from the producer's
  // immutable snapshot BEFORE publication; otherwise transient menu,
  // loading or world material passes can disappear without ever reaching
  // the incremental compiler. This never admits an incomplete GPU frame.
  if(EorReplayEnabled())
    RecordObservedOriginalAotPairDemand(frame);
  // The actual guest Present boundary is the only source of completed
  // original frames. The native Vulkan consumer receives this real,
  // immutable PPC Draw/matrix/object snapshot through TakeCompletedPpcFrame.
  // Keep Xenos as presenter until verified materials and full shader
  // coverage authorize an independent handoff.
  const auto profile_sequence=frame.sequence;
  const auto profile_draws=frame.calls.size(),profile_commands=frame.commands.size();
  {
    std::lock_guard lock(g_mutex);
    g_frames_for_native.Publish(std::move(frame));
#ifdef _WIN32
    if(g_notify_exclusive_frame)g_notify_exclusive_frame();
#endif
  }
  if(profile_report) {
    const auto finish_ms=std::chrono::duration<double,std::milli>(
        EorProfileClock::now()-profile_start).count();
    REXLOG_INFO("[HULK/EOR-PRODUCER-TIME] frame={} guest_present_gap_ms={:.3f} draw_hook_sum_ms={:.3f} command_hook_sum_ms={:.3f} finish_publish_ms={:.3f} draws={} commands={} heavy_skipped={}",
        profile_sequence,present_gap_ms,double(draw_ns)/1000000.0,
        double(command_ns)/1000000.0,finish_ms,profile_draws,profile_commands,heavy_skipped);
    REXLOG_INFO("[HULK/EOR-DRAW-PHASES] frame={} source_ms={:.3f} lock_ms={:.3f} identity_ms={:.3f} registers_images_ms={:.3f} geometry_ms={:.3f}",
        profile_sequence,double(phase_ns[0])/1000000.0,double(phase_ns[1])/1000000.0,
        double(phase_ns[2])/1000000.0,double(phase_ns[3])/1000000.0,double(phase_ns[4])/1000000.0);
    REXLOG_INFO("[HULK/EOR-GEOMETRY-BUFFERS] frame={} compare_requests={} compare_requested_bytes={} read_requests={} read_requested_bytes={} reuse_hits={} new_versions={} max_request_bytes={}",
        profile_sequence,buffer_stats.compare_requests,buffer_stats.compare_bytes,
        buffer_stats.read_requests,buffer_stats.read_bytes,buffer_stats.reuse_hits,
        buffer_stats.published_versions,buffer_stats.max_request_bytes);
  }
}
bool InstallOriginalShaderCaptureIndex(
    std::shared_ptr<const aot::OriginalVirtualShaderIdentity> original,
    std::shared_ptr<const aot::EffectCatalog> original_effects) noexcept {
  // This project deliberately pins the USA ShaderEffects source census:
  // a partial/truncated private identity index must not label guest memory.
  if(!original || original->size()!=5194u ||
     (original_effects &&
      (original_effects->PairCount()!=2597u ||
       original_effects->ShaderCount()!=original->size())))
    return false;
  std::lock_guard lock(g_mutex);
  if(g_offline_shader_pack &&
     ((g_offline_shader_pack->virtual_ids &&
       g_offline_shader_pack->virtual_ids!=original &&
       !g_offline_shader_pack->virtual_ids->SameOriginalSources(*original)) ||
      (original_effects &&
       g_offline_shader_pack->effects!=original_effects &&
       !g_offline_shader_pack->effects->SameOriginalSources(*original_effects))))
    return false;
  g_original_shader_capture_index=std::move(original);
  g_original_effect_capture_catalog=std::move(original_effects);
  return true;
}
void ClearOriginalShaderCaptureIndex() noexcept {
  std::lock_guard lock(g_mutex);
  g_original_effect_capture_catalog.reset();
  g_pixel_sampling.clear();
  g_vertex_sampling.clear();
  g_original_shader_capture_index.reset();
  g_worker_catalog_factory_last_attempt=0;
  // Any old catalogue attached to that original shader generation must
  // not be allowed to authorize a new independent Vulkan Present.
  g_worker_owner_catalog.reset();
  g_verified_worker_frame.reset();
}
bool InstallVerifiedSourceShaderPackFromDirectory(
    const std::filesystem::path& directory) noexcept {
  if(directory.empty())return false;
  try {
    auto shaders=std::make_shared<aot::ShaderBank>();
    auto effects=std::make_shared<aot::EffectCatalog>();
    auto reflection=std::make_shared<aot::ReflectionBank>();
    auto samplers=std::make_shared<aot::OriginalXdkShaderSamplers>();
    auto virtual_ids=std::make_shared<aot::OriginalVirtualShaderIdentity>();
    // All local paths are under ONE caller-selected private root; loading
    // metadata without the compiled original code must never announce a
    // source-complete native Vulkan renderer.
    // The private Hulk XenosRecomp/DXC compiler emits
    // hulk_shader_bank.bin (with HEORSPV1 magic). Accept its generated
    // filename as well as the explicit HEORSPV1.bin install alias.
    const auto alias=directory/"HEORSPV1.bin";
    const auto generated=directory/"hulk_shader_bank.bin";
    // Prefer the compiler's atomically replaced cumulative bank. The
    // explicit HEORSPV1 alias can still exist from an OLDER partial run;
    // loading it first permanently masked newly compiled original VS/PS.
    shaders->Load(std::filesystem::is_regular_file(generated) ?
                  generated : alias);
    // NativePC's original guest loader already accepts the historical
    // private hulk_* filenames and source HEOR* aliases. The Vulkan
    // worker must honor the SAME private generation, or the game
    // authenticates original VS/PS at the PPC hook while the GPU side
    // silently rejects their matching source material catalog.
    const auto source_file=[&](const char* generated_name,
                               const char* source_alias) {
      const auto preferred=directory/generated_name;
      return std::filesystem::is_regular_file(preferred) ?
          preferred : directory/source_alias;
    };
    effects->Load(source_file("hulk_effect_ledger.bin","HEORMAT2.bin"));
    reflection->Load(source_file("hulk_shader_reflection.bin","HEORREF1.bin"));
    samplers->Load(source_file("hulk_sampler_bank.bin","HEORSMP1.bin"));
    virtual_ids->Load(source_file(
        "hulk_shader_virtual_fingerprints.bin","HEORVRT1.bin"));
    std::filesystem::path game_root;
    {
      std::lock_guard lock(g_mutex);
      game_root=g_original_game_asset_root;
    }
    (void)virtual_ids->LoadOriginalPixelDebugAliases(game_root);
    // The source-identity ledgers must cover the complete original USA
    // ShaderEffects archive, but HEORSPV1 may contain only the original
    // VS/PS programs actually compiled so far. Each real frame still
    // requires EVERY current Draw shader to be present and checked by its
    // original SHA: no generic fallback shader or missing Draw can pass.
    // Requiring all 5,194 shader variants just to start one valid menu
    // scene made incremental AOT impossible without improving correctness.
    if(!shaders->size() || !shaders->expected() ||
       shaders->size()>shaders->expected() ||
       shaders->expected()!=effects->ShaderCount() ||
       shaders->expected()!=reflection->size() ||
       shaders->expected()!=samplers->ShaderCount() ||
       shaders->expected()!=virtual_ids->size())
      {
        REXLOG_WARN("[HULK/EOR-SOURCE-PACK] incompatible counts compiled={} expected={} effects={} pairs={} reflection={} samplers={} virtual={}",
                    shaders->size(),shaders->expected(),effects->EffectCount(),effects->PairCount(),reflection->size(),samplers->ShaderCount(),virtual_ids->size());
        return false;
      }
    const bool scroll_projection=aot::AuthorizeScrollProjection(*shaders,*effects,*reflection);
    REXLOG_INFO("[HULK/EOR-SCROLL-PROJECTION] effect=35507B65 pass=1 verified_position_program={}",
                scroll_projection);
    const bool gameplay_projection=aot::AuthorizeGameplayProjection395(*shaders,*effects,*reflection);
    REXLOG_INFO("[HULK/EOR-GAMEPLAY-PROJECTION] effect=FDCBCFAC pass=1 verified_position_program={}",
                gameplay_projection);
    const auto audit=aot::AuthorizeOriginalCatalogProjection(*shaders,*effects,*reflection);
    REXLOG_INFO("[HULK/EOR-PROJECTION-CATALOG] candidates={} verified={}",audit.candidates,audit.verified);
    const bool installed=InstallVerifiedSourceShaderPack(
        std::move(shaders),std::move(effects),std::move(reflection),
        std::move(samplers),std::move(virtual_ids));
    if(!installed)REXLOG_WARN("[HULK/EOR-SOURCE-PACK] live source generation mismatch");
    return installed;
  } catch (const std::exception& e) {
    REXLOG_WARN("[HULK/EOR-SOURCE-PACK] loader rejected source bank: {}",e.what());
    return false;
  } catch (...) {
    // Missing files, incomplete AOT compiler outputs, corrupt SPIR-V or
    // archive digest mismatches NEVER replace the current verified bank.
    return false;
  }
}
bool InstallVerifiedSourceShaderPack(
    std::shared_ptr<const aot::ShaderBank> shaders,
    std::shared_ptr<const aot::EffectCatalog> effects,
    std::shared_ptr<const aot::ReflectionBank> reflection,
    std::shared_ptr<const aot::OriginalXdkShaderSamplers> samplers,
    std::shared_ptr<const aot::OriginalVirtualShaderIdentity> virtual_ids) {
  if(!shaders || !shaders->size() || !shaders->expected() ||
     (samplers && samplers->ShaderCount()!=shaders->expected()) ||
     (virtual_ids && virtual_ids->size()!=shaders->expected()) ||
     !effects || !effects->EffectCount() ||
     effects->ShaderCount()!=shaders->expected() ||
     !reflection || reflection->size()!=shaders->expected())
    return false;
  std::lock_guard lock(g_mutex);
  // The app's read-only observer and the render worker may load separate
  // shared_ptr instances of the exact SAME privately SHA-authenticated
  // HEORVRT1 and HEORMAT2 files. Address inequality alone used to reject
  // every Vulkan source-pack handoff even when all 5194 source programs
  // and every original effect/pass matched. Compare immutable content;
  // preserve rejection for any real differing source generation.
  if(virtual_ids && g_original_shader_capture_index &&
     virtual_ids!=g_original_shader_capture_index &&
     !virtual_ids->SameOriginalSources(*g_original_shader_capture_index))
    return false;
  if(g_original_effect_capture_catalog &&
     effects!=g_original_effect_capture_catalog &&
     !effects->SameOriginalSources(*g_original_effect_capture_catalog))
    return false;
  // Retain the authenticated archive alias index when a cumulative
  // shader-bank refresh loaded the same HEORVRT1 but no archive path.
  if(virtual_ids && g_original_shader_capture_index &&
     g_original_shader_capture_index->PixelDebugAliasCount()>virtual_ids->PixelDebugAliasCount())
    virtual_ids=g_original_shader_capture_index;
  // A new ShaderEffects generation invalidates source-bound material PSOs,
  // live shader identities and every reusable source owner catalogue.
  // Register the new owner catalogue after installing the new shader pack.
  if(!g_offline_shader_pack ||
     g_offline_shader_pack->shaders!=shaders ||
     g_offline_shader_pack->effects!=effects ||
     g_offline_shader_pack->reflection!=reflection ||
     g_offline_shader_pack->samplers!=samplers ||
     g_offline_shader_pack->virtual_ids!=virtual_ids) {
    g_worker_owner_catalog.reset();
    g_worker_catalog_factory_last_attempt=0;
  }
  g_verified_worker_frame.reset();
  g_offline_shader_pack=OfflineShaderPack{
      std::move(shaders),std::move(effects),std::move(reflection),
      std::move(samplers),std::move(virtual_ids)};
  // The guest PPC Draw observer must use the SAME original source SHA
  // and effect ledger generation as the registered Vulkan shaders.
  // Previously this required a second independent registration call;
  // leaving it out meant every live XDK shader header/pass was absent,
  // even when the complete private HEOR* pack had loaded successfully.
  g_original_shader_capture_index=g_offline_shader_pack->virtual_ids;
  g_original_effect_capture_catalog=g_offline_shader_pack->effects;
  return true;
}
void InstallOriginalEorGameAssetRoot(
    const std::filesystem::path& user_original_game_root) {
  if(user_original_game_root.empty())
    throw std::invalid_argument("Original USA game-data root is empty");
  const auto canonical=std::filesystem::weakly_canonical(user_original_game_root);
  const auto archives=source::FindGraphicsArchives(canonical);
  if(!archives || archives->streams.empty())
    throw std::invalid_argument(
        "A complete coherent USA INDEX.IND/MODELS.ARC/TEXTURES.ARC/TEXSTREAMS.ARC family is required");
  const auto index=Index::LoadPinnedUsaGraphicsArchive(archives->index);
  const auto models=index.groups().find("Models");
  const auto texture_group=index.groups().find("Textures");
  const auto streams=index.groups().find("TexStreams");
  if(models==index.groups().end() || models->second.size()!=4174u ||
     texture_group==index.groups().end() || texture_group->second.size()!=6669u ||
     streams==index.groups().end() || streams->second.size()!=5836u ||
     !ArchiveCoversIndexedGroup(models->second,archives->models) ||
     !ArchiveCoversIndexedGroup(texture_group->second,archives->textures) ||
     !ArchiveCoversIndexedGroup(streams->second,archives->streams))
    throw std::invalid_argument("Original USA INDEX/ARC census or byte coverage mismatch");
  std::lock_guard lock(g_mutex);
  g_original_game_asset_root=canonical;
  g_worker_owner_catalog.reset();
  g_verified_worker_frame.reset();
  g_worker_catalog_factory_last_attempt=0;
}

void ClearOriginalEorGameAssetRoot() noexcept {
  std::lock_guard lock(g_mutex);
  g_original_game_asset_root.clear();
  g_original_texture_owners.Reset();
  g_retained_texture_bindings.Reset();
  g_original_material_candidate_index.clear();
  g_original_shader_aot_demand_path.clear();
  g_original_shader_aot_requests.clear();
  g_last_incremental_spirv_file.clear();
  g_last_incremental_spirv_write={};
  g_last_incremental_spirv_size=0;
  g_last_incremental_spirv_poll=0;
}
void InstallOriginalEorMaterialCandidateIndexPath(
    const std::filesystem::path& private_source_index) {
  std::lock_guard lock(g_mutex);
  g_original_material_candidate_index=private_source_index;
  g_original_shader_aot_demand_path=private_source_index.empty() ?
      std::filesystem::path{} : private_source_index.parent_path()/"HEORREQ1.txt";
  g_original_shader_aot_requests.clear();
  g_last_incremental_spirv_file.clear();
  g_last_incremental_spirv_write={};
  g_last_incremental_spirv_size=0;
  g_last_incremental_spirv_poll=0;
}
bool HasVerifiedOriginalShaderCaptureIndex() noexcept {
  std::lock_guard lock(g_mutex);
  return g_original_shader_capture_index &&
      g_original_shader_capture_index->size()==5194u &&
      g_original_effect_capture_catalog &&
      g_original_effect_capture_catalog->PairCount()==2597u &&
      g_original_effect_capture_catalog->ShaderCount()==5194u;
}
bool HasVerifiedSourceShaderPack() noexcept {
  std::lock_guard lock(g_mutex);
  return g_offline_shader_pack && g_offline_shader_pack->shaders &&
      g_offline_shader_pack->shaders->size() &&
      g_offline_shader_pack->effects && g_offline_shader_pack->reflection &&
      g_offline_shader_pack->samplers && g_offline_shader_pack->virtual_ids;
}
void ClearVerifiedSourceShaderPack() noexcept {
  std::lock_guard lock(g_mutex);
  g_verified_worker_frame.reset();
  g_worker_owner_catalog.reset();
  g_worker_catalog_factory.reset();
  g_worker_catalog_factory_last_attempt=0;
  const auto old=g_offline_shader_pack;
  g_offline_shader_pack.reset();
  if(old && g_original_shader_capture_index==old->virtual_ids) {
    g_pixel_sampling.clear();
    g_vertex_sampling.clear();
    g_original_shader_capture_index.reset();
  }
  if(old && g_original_effect_capture_catalog==old->effects)
    g_original_effect_capture_catalog.reset();
}
bool InstallVerifiedWorkerEorFrame(
    std::shared_ptr<const VerifiedWorkerEorFrame> frame) {
  if(!frame || !frame->original_frame_sequence || !frame->device ||
     !frame->output.direct_engine_path_ready ||
     !native::HasFullNativeCompositePixels(
        frame->output.world,frame->output.composite,frame->output.backbuffer) ||
     frame->witnesses.empty() || frame->residents.empty() ||
     !frame->gpu)
    return false;
  for(const auto& model:frame->residents)
    if(!model || !model->original_resource_hash)return false;
  for(const auto& witness:frame->witnesses) {
    const bool same_frame=std::visit([&](const auto& original) {
      return original.native_draw.original_frame_sequence ==
          frame->original_frame_sequence;
    },witness.original_source_submission);
    if(!same_frame)return false;
  }
  std::lock_guard lock(g_mutex);
  if(!g_offline_shader_pack ||
     (frame->owner_catalog &&
      frame->owner_catalog!=g_worker_owner_catalog))
    return false;
  const auto& pack=*g_offline_shader_pack;
  // Never permit a caller's independently constructed ShaderEffects
  // generation to be mixed with the app's actual loaded USA source pack.
  if((frame->shaders && frame->shaders!=pack.shaders) ||
     (frame->effects && frame->effects!=pack.effects) ||
     (frame->reflection && frame->reflection!=pack.reflection) ||
     (frame->samplers && frame->samplers!=pack.samplers) ||
     (frame->virtual_ids && frame->virtual_ids!=pack.virtual_ids))
    return false;
  auto complete=std::make_shared<VerifiedWorkerEorFrame>(*frame);
  // The original USA frame is the sole authority for shader-class parent
  // ownership; no caller may install a stale or invented scope in front of
  // an otherwise valid Vulkan material/mesh witness.
  const auto exact_guest=g_frames_for_native.Peek();
  if(!exact_guest ||
     exact_guest->sequence!=frame->original_frame_sequence ||
     g_frames_for_native.MissedSinceTake()!=0)
    return false;
  try {
    complete->witnesses=native::AttachLiveEorShaderMethodParents(
        *exact_guest,complete->witnesses);
  } catch (...) {
    return false;
  }
  complete->shaders=pack.shaders;
  complete->effects=pack.effects;
  complete->reflection=pack.reflection;
  complete->samplers=pack.samplers;
  complete->virtual_ids=pack.virtual_ids;
  g_verified_worker_frame=std::move(complete);
  return true;
}
bool InstallVerifiedWorkerEorFrameWithResidents(
    std::shared_ptr<const VerifiedWorkerEorFrame> frame,
    const native::VerifiedOriginalResidentLookup& lookup) {
  if(!frame || !frame->original_frame_sequence ||
     frame->witnesses.empty() || !lookup)
    return false;
  std::shared_ptr<const Frame> source;
  {
    std::lock_guard lock(g_mutex);
    source=g_frames_for_native.Peek();
    if(!source || source->sequence!=frame->original_frame_sequence ||
       g_frames_for_native.MissedSinceTake()!=0)
      return false;
  }
  try {
    // A producer may supply independently verified reusable original
    // material/mesh candidates instead of synthesizing a witness for each
    // identical XDK Draw. Acquire ONLY real already-uploaded Xbox models;
    // their host GPU buffers remain strongly owned through submission.
    std::map<uint32_t,std::shared_ptr<const model::UploadedOriginalModel>>
        candidate_models;
    std::vector<native::VerifiedXdkResourceWitness> applicable;
    applicable.reserve(frame->witnesses.size());
    for(const auto& candidate:frame->witnesses) {
      const auto& owner=std::visit([](const auto& link)
          ->const native::VerifiedDrawSource& {return link.native_draw;},
          candidate.original_source_submission);
      if(!candidate.original_guest_resource_to_material_mapping_verified ||
         !owner.engine_draw_verified || !owner.mesh_material_verified ||
         !owner.host_vertex_layout_verified || !owner.render_state_verified ||
         !owner.original_model_hash ||
         (owner.original_frame_sequence &&
          owner.original_frame_sequence!=source->sequence))
        return false;
      // Avoid loading the ENTIRE world material catalogue each Present.
      // The original XDK shader/declaration/device pair is a prefilter
      // ONLY, never a material proof. The final byte-for-byte VB/IB,
      // effect/pass, sampler, surface and per-Draw checks remain mandatory.
      const auto& expected=candidate.original_resources;
      const bool possible=std::any_of(source->calls.begin(),
          source->calls.end(),[&](const RawDraw& call) {
            if(!call.observed_vs_matrices)return false;
            const auto actual=native::ResourcesAtDraw(
                *call.observed_vs_matrices);
            if(actual.device!=expected.device ||
               actual.vertex_declaration!=expected.vertex_declaration ||
               actual.vertex_shader!=expected.vertex_shader ||
               actual.pixel_shader!=expected.pixel_shader ||
               actual.rt0!=expected.rt0 || actual.depth!=expected.depth)
              return false;
            if(call.observed_live_eor_effect_pass &&
               (call.observed_live_eor_effect_pass->effect_hash!=
                    owner.original_effect_hash ||
                call.observed_live_eor_effect_pass->pass_index!=
                    owner.original_pass_index))
              return false;
            return true;
          });
      if(!possible)continue;
      if(!candidate_models.contains(owner.original_model_hash)) {
        auto model=lookup(owner.original_model_hash);
        if(!model || model->original_resource_hash!=owner.original_model_hash ||
           model->original_identity.platform!=model::Platform::Xbox360)
          return false; // possible active source is not resident: no GPU Draw
        candidate_models.emplace(owner.original_model_hash,std::move(model));
      }
      applicable.push_back(candidate);
    }
    if(applicable.empty())return false;
    std::vector<const model::UploadedOriginalModel*> borrowed;
    borrowed.reserve(candidate_models.size());
    for(const auto& [_,model]:candidate_models)
      borrowed.push_back(model.get());
    // The actual per-Draw producer: authenticate all current PPC XDK
    // shader, buffer, sampler and material bindings against original
    // resident meshes. Reusable candidates become EXACT frame/ordinal
    // witnesses only after unique current-source selection.
    auto materialized=native::MaterializeLiveOriginalResourceWitnesses(
        *source,applicable,borrowed);
    auto source_parents=native::AttachLiveEorShaderMethodParents(
        *source,materialized);
    auto residents=native::RetainVerifiedOriginalFrameResidents(
        *source,source_parents,lookup);
    if(residents.empty())return false;
    auto complete=std::make_shared<VerifiedWorkerEorFrame>(*frame);
    complete->witnesses=std::move(source_parents);
    complete->residents=std::move(residents);
    // A newer XDK Present can replace source while retrieving models.
    // InstallVerifiedWorkerEorFrame rechecks the source sequence under
    // the original Present mutex before publishing to the GPU worker.
    return InstallVerifiedWorkerEorFrame(std::move(complete));
  } catch (...) {
    // No GPU work started. Keep the established NativeX presentation.
    return false;
  }
}
namespace {
bool InstallVerifiedWorkerEorOwnerCatalogInternal(
    std::shared_ptr<const VerifiedWorkerEorOwnerCatalog> catalog,
    const std::shared_ptr<const VerifiedWorkerEorCatalogFactory>* factory,
    const OfflineShaderPack* pack,
    const std::shared_ptr<const VerifiedWorkerEorOwnerCatalog>* expected_previous) {
  // Permit the EXISTING direct Vulkan backend to accept a purely
  // source-backed resident-model bootstrap BEFORE the first material owner
  // has been proven. It may stream real archive meshes from live XDK
  // texture hashes, but never authorizes a Draw or physical Present until
  // source witnesses and exact SPIR-V/Vulkan PSOs have been adopted.
  // Earlier the empty-catalog reject created a deadlock: no source GPU
  // mesh was eligible to upload until at least one fully verified material
  // existed, but material verification itself needed that resident mesh.
  const bool source_residency_bootstrap =
      catalog && catalog->verified_candidates.empty() &&
      catalog->verified_font_materials.empty() &&
      catalog->direct_gpu && catalog->gpu &&
      catalog->gpu.get()==catalog->direct_gpu.get() &&
      catalog->source_models && catalog->source_material_candidates &&
      catalog->source_models->UsesGpuBackend(
          catalog->direct_gpu->OriginalModelUploader());
  if(!catalog || !catalog->device || !catalog->gpu ||
     (!catalog->resident_lookup && !catalog->source_models &&
      !catalog->verified_candidates.empty()) ||
     (catalog->verified_candidates.empty() &&
      catalog->verified_font_materials.empty() &&
      !source_residency_bootstrap) ||
     (!catalog->verified_font_materials.empty() &&
      (!catalog->direct_gpu ||
       catalog->gpu.get()!=catalog->direct_gpu.get())) ||
     !catalog->output.direct_engine_path_ready ||
     !native::HasFullNativeCompositePixels(
         catalog->output.world,catalog->output.composite,
         catalog->output.backbuffer))
    return false;
  // Catalogues are REUSABLE original engine material candidates, not
  // manually forged frames. Exact per-instance guest shader pointers and
  // frame/ordinal are acquired anew from the real Present inside the worker.
  for(const auto& item:catalog->verified_candidates) {
    const auto& owner=std::visit([](const auto& link)
        ->const native::VerifiedDrawSource& {return link.native_draw;},
        item.original_source_submission);
    if(!item.original_guest_resource_to_material_mapping_verified ||
       !owner.engine_draw_verified || !owner.mesh_material_verified ||
       !owner.host_vertex_layout_verified || !owner.render_state_verified ||
       !owner.original_model_hash || owner.original_surface_name.empty() ||
       owner.original_surface_ordinal==UINT32_MAX ||
       owner.original_frame_sequence ||
       owner.original_call_ordinal!=UINT32_MAX ||
       item.original_source_engine_shader_method)
      return false;
    if(item.original_shader_class_material_owner_verified &&
       (!item.original_material_shader_method_guest ||
        !item.original_material_shader_vtable_guest ||
        !ProvenUsaEorShaderMethodVtablePair(
            item.original_material_shader_method_guest,
            item.original_material_shader_vtable_guest)))
      return false;
  }
  // A genuine UI pass must have a source-proven XDK vertex declaration
  // and real atlas ownership; the display name or a logo texture is not
  // permission to invent a font input layout.
  for(const auto& font:catalog->verified_font_materials) {
    const auto& v=font.source_vertex_layout;
    if(!font.original_font_resource_hash ||
       font.original_surface_ordinal==UINT32_MAX ||
       !v.original_font_atlas_hash ||
       font.original_effect_hash!=ui::kOriginalFontMainEffectHash ||
       font.original_pass_index!=ui::kOriginalFontMainPassIndex ||
       !v.original_font_sampler_owner_verified ||
       v.original_pixel_texture_slot>=16 ||
       (!font.resolve_verified_live_vertex_layout && !ui::UsesLiveUsaFontDeclaration(v) &&
        (!v.original_vertex_declaration_guest ||
         !v.original_vertex_declaration_layout_verified ||
         !v.original_stride)))
      return false;
  }
  std::lock_guard lock(g_mutex);
  // Check source-pack/factory generation in the SAME critical section as
  // publication. Validating the callback under one lock and installing
  // later allowed a stale GPU catalog to overwrite a newer owner.
  if(!g_offline_shader_pack || !g_offline_shader_pack->virtual_ids ||
     (factory && (!*factory || g_worker_catalog_factory!=*factory)) ||
     (pack && (g_offline_shader_pack->shaders!=pack->shaders ||
               g_offline_shader_pack->effects!=pack->effects ||
               g_offline_shader_pack->reflection!=pack->reflection ||
               g_offline_shader_pack->samplers!=pack->samplers ||
               g_offline_shader_pack->virtual_ids!=pack->virtual_ids)) ||
     (expected_previous &&
      g_worker_owner_catalog!=*expected_previous))
    return false;
  // Private metadata-only ShaderEffects headers do not execute on Vulkan.
  // Both genuine independently compiled original Font_Main VS+PS modules
  // must be in the active HEORSPV1 source pack before any UI material is
  // eligible for native frame submission. Do not create a placeholder.
  if(!catalog->verified_font_materials.empty() &&
     (!g_offline_shader_pack->shaders ||
      !g_offline_shader_pack->effects ||
      !g_offline_shader_pack->shaders->Find(
          ui::kOriginalFontMainVsSha,aot::Stage::Vertex) ||
      !g_offline_shader_pack->shaders->Find(
          ui::kOriginalFontMainPsSha,aot::Stage::Pixel) ||
      !g_offline_shader_pack->effects->HasPair(
          ui::kOriginalFontMainEffectHash,ui::kOriginalFontMainPassIndex,
          ui::kOriginalFontMainVsSha,ui::kOriginalFontMainPsSha)))
    return false;
  g_verified_worker_frame.reset();
  g_worker_owner_catalog=std::move(catalog);
  return true;
}
} // namespace
bool InstallVerifiedWorkerEorOwnerCatalog(
    std::shared_ptr<const VerifiedWorkerEorOwnerCatalog> catalog) {
  return InstallVerifiedWorkerEorOwnerCatalogInternal(
      std::move(catalog),nullptr,nullptr,nullptr);
}
bool InstallVerifiedWorkerEorCatalogFactory(
    VerifiedWorkerEorCatalogFactory factory) {
  if(!factory)return false;
  auto verified_callback=
      std::make_shared<const VerifiedWorkerEorCatalogFactory>(
          std::move(factory));
  std::lock_guard lock(g_mutex);
  // A registered producer can be invoked on the next real source Present
  // with the actual initialized Vulkan Device, not a speculative handle
  // guessed at startup before NativeX device initialization.
  g_worker_catalog_factory=std::move(verified_callback);
  g_worker_catalog_factory_last_attempt=0;
  g_worker_owner_catalog.reset();
  g_verified_worker_frame.reset();
  return true;
}
void ClearVerifiedWorkerEorCatalogFactory() noexcept {
  std::lock_guard lock(g_mutex);
  g_worker_catalog_factory.reset();
  g_worker_catalog_factory_last_attempt=0;
  g_worker_owner_catalog.reset();
  g_verified_worker_frame.reset();
}
void ClearVerifiedWorkerEorOwnerCatalog() noexcept {
  std::lock_guard lock(g_mutex);
  g_worker_owner_catalog.reset();
  g_verified_worker_frame.reset();
  g_worker_catalog_factory_last_attempt=0;
}
void ClearVerifiedWorkerEorFrame() noexcept {
  std::lock_guard lock(g_mutex);
  g_verified_worker_frame.reset();
}
EorWorkerStatus GetEorWorkerStatus() noexcept {
  return {g_eor_ready_backbuffers.load(std::memory_order_relaxed),
          g_eor_gpu_failures.load(std::memory_order_relaxed)};
}
OriginalEorSourceCoverage GetOriginalEorSourceCoverage() noexcept {
  std::lock_guard lock(g_mutex);
  return g_original_source_coverage;
}
namespace {
// The mixed native scene accepts genuine EFontShader Draws in their exact
// original source order. Static original meshes continue to use the byte-
// exact MODELS.ARC witness resolver; transient font vertices use the verified
// XDK declaration, current source VB/IB and archived atlas, never a forged
// static model. Any unsupported Draw fails the ENTIRE frame before Clear.
struct PreparedEorMixedFrame {
  std::vector<aot::BoundIndexedDraw> ordered;
  std::vector<std::shared_ptr<const model::UploadedOriginalModel>> world;
};
// A single-target source frame is the first supported production path.
// Establish the actual original screen by its current guest target objects,
// full original clears and one final full-surface Resolve -> Present.
// Tiled, chained postprocess, MRT, partial resolve and unknown target formats
// are NOT equivalent to this path and must keep the compatibility presenter.
struct AutomaticDrawProjection {
  aot::Digest vertex{};
  bool pixel_ui=false,clip_preserved=false;
  std::optional<aot::LivePerspectiveProjection> perspective;
};
struct AutomaticSceneContract {
  native::FrameGeometry output;
  gpu::VerifiedSceneFormat format;
  // Per-Draw evidence belongs to this immutable original frame only.
  // It is never carried forward with reusable physical RT storage.
  uint64_t projection_sequence=0;
  std::vector<std::optional<AutomaticDrawProjection>> projection_proofs;
  const AutomaticDrawProjection* ProjectionAt(uint64_t sequence,size_t ordinal,
      const aot::Digest& vertex) const noexcept {
    if(!sequence || sequence!=projection_sequence || ordinal>=projection_proofs.size())return nullptr;
    const auto& proof=projection_proofs[ordinal];
    return proof && proof->vertex==vertex ? &*proof : nullptr;
  }
};
// Prove an authentic fullscreen draw can define every color pixel without
// a preceding ClearF. No synthetic geometry, shader or texture is supplied.
gpu::OriginalFullColorOverwrites ProveOriginalFullColorOverwrites(
    const Frame& frame,const OfflineShaderPack& pack) {
  gpu::OriginalFullColorOverwrites out;out.frame=frame.sequence;
  if(!pack.shaders || !pack.effects || !pack.virtual_ids)return out;
  for(size_t i=0;i<frame.calls.size();++i) {
    const auto& call=frame.calls[i];
    if(i>=UINT32_MAX || !HasOriginalDrawProgram(call) ||
       !xdk::MayCoverOriginalFullscreen(call) || IsVerifiedVertexOnlyDraw(call) ||
       (call.original_engine_shader_method &&
        call.original_engine_shader_method->original_shader_method_guest==0x8266a0c0u) ||
       !call.observed_vs_matrices || !call.observed_shader_constants ||
       !call.observed_shader_constants->fixed_graphics_state ||
       !call.observed_live_eor_effect_pass || !call.observed_live_vertex_shader_header ||
       !call.observed_live_pixel_shader_header ||
       !gpu::OriginalFullColorOverwriteState(*call.observed_vs_matrices,
          *call.observed_shader_constants->fixed_graphics_state,xdk::IsOriginalRuntimeRectDraw(call)))continue;
    try {
      const auto ordinal=static_cast<uint32_t>(i);
      const auto& live=*call.observed_vs_matrices;
      const auto vs=aot::ResolveOriginalLiveXdkShaderSource(*pack.virtual_ids,
          *call.observed_live_vertex_shader_header,live.original_vs_guest_object,
          aot::Stage::Vertex,frame.sequence,ordinal);
      const auto ps=aot::ResolveOriginalLiveXdkShaderSource(*pack.virtual_ids,
          *call.observed_live_pixel_shader_header,live.original_ps_guest_object,
          aot::Stage::Pixel,frame.sequence,ordinal);
      const auto effect=*call.observed_live_eor_effect_pass;
      if(!vs || !ps || !pack.effects->HasPair(effect.effect_hash,effect.pass_index,*vs,*ps) ||
         ui::MatchesOriginalUsaFontMainProgram(effect.effect_hash,effect.pass_index,*vs,*ps))continue;
      const auto* vertex=pack.shaders->Find(*vs,aot::Stage::Vertex);
      const auto* pixel=pack.shaders->Find(*ps,aot::Stage::Pixel);
      const auto alpha=gpu::ResolveOriginalScalarAlpha(*call.observed_shader_constants->fixed_graphics_state);
      if(!vertex || !pixel || !alpha || alpha->flags ||
         // OriginalFullColorOverwriteState above already proves stencil
         // cannot reject and depth disabled or ALWAYS, with full color writes.
         !aot::OriginalFullscreenPixelProof(*pixel))continue;
      // Static proof belongs to the immutable bank generation. Live geometry,
      // alpha, depth/stencil and exact effect ownership remain per Draw.
      const auto clip=aot::OriginalFullscreenVertexProof(*vertex);
      if(!clip.admitted)continue;
      const bool strict_clip=clip.strict_clip;
      const bool depth_requires_w_at_least_one=clip.depth_requires_w_at_least_one;
      const auto interface=gpu::live::InspectScalarInterface(*vertex);
      const auto geometry=gpu::live::DecodeOriginalRuntimeGeometry(call,interface);
      // The existing depth proof's false flag means exact input Z, zero
      // or W, not just a bounded but possibly different value at each
      // corner. For RECTLIST require that stronger proof plus the real
      // smooth VS/PS interface used by the native geometry stage.
      if(geometry.rect_list) {
        const auto raster=call.observed_shader_constants->fixed_graphics_state->ReadOriginalXenosRegister(0x2205u);
        if(!raster)continue;
        const auto signature=aot::ResolveRectSmoothInterface(vertex->spirv,pixel->spirv,
            xdk::RectFlatSource(*raster),true,true);
        if(depth_requires_w_at_least_one || interface.inputs.empty() ||
           interface.inputs.front().components!=4u || interface.inputs.front().uint_bits ||
           !signature || gpu::rectlist::RectClipDistanceCount(*signature))continue;
      }
      if(!gpu::live::CoversOriginalFullscreenGeometry(geometry,geometry.rect_list))continue;
      bool inside=true;
      for(const auto index:geometry.indices) {
        const auto& v=geometry.attributes.front()[index];
        if(!std::isfinite(v[2]) || !std::isfinite(v[3]) || v[3]<=0.f ||
           v[2]<0.f || v[2]>v[3] || (depth_requires_w_at_least_one && v[3]<1.f) ||
           (!strict_clip && v[3]!=1.f)){inside=false;break;}
      }
      if(inside)out.ordinals.insert(ordinal);
    } catch(const std::exception&) {} // unsupported data cannot establish coverage
  }
  return out;
}
// Some original screen-space programs explicitly output W=1 rather than
// copying input W. That is exactly the same projection only when every
// referenced original POSITION has W=1. Check actual decoded Draw data;
// a constant-W shader alone is not sufficient evidence for a HUD pass.
bool CanDecodeOriginalRuntimeFont(const RawDraw& draw,const aot::Blob& vertex) {
  try {
    // The exact original Font_Main effect pair is established by the
    // caller. General transient layouts need not match the old 24-byte
    // special-case font declaration, but must decode every live input.
    const auto interface=gpu::live::InspectScalarInterface(vertex);
    const auto geometry=gpu::live::DecodeOriginalRuntimeGeometry(draw,interface);
    return !geometry.point_list && !geometry.line_list && geometry.vertex_count!=0 &&
        !geometry.indices.empty() && !geometry.layout.empty() &&
        geometry.layout.front().InputIndex==0u &&
        !geometry.attributes.empty() &&
        geometry.attributes.front().size()==geometry.vertex_count;
  } catch(const std::exception&) {return false;}
}
bool HasVerifiedUnitWClip(const RawDraw& draw,const aot::Blob& vertex) {
  if(!aot::SupportsOriginalUnitWClipProgram(vertex))return false;
  try {
    const auto geometry=gpu::live::DecodeOriginalRuntimeGeometry(
        draw,gpu::live::InspectScalarInterface(vertex));
    if(geometry.attributes.empty() || geometry.layout.empty() ||
       geometry.layout.front().InputIndex!=0u || geometry.indices.empty() ||
       geometry.attributes.front().size()!=geometry.vertex_count)return false;
    for(const auto index:geometry.indices) {
      if(index>=geometry.vertex_count)return false;
      const auto& v=geometry.attributes.front()[index];
      if(v[3]!=1.f || !std::isfinite(v[0]) || !std::isfinite(v[1]) ||
         !std::isfinite(v[2]))return false;
    }
    return true;
  } catch(const std::exception&) {return false;}
}
// A proven pixel-space orthographic canvas can legitimately use a live
// ViewProj matrix instead of supplying normalized clip XY at the vertex.
// The original matrix is retained byte-for-byte. Fit only this screen UI,
// never the perspective world. Check the actual referenced vertex range.
bool HasVerifiedPixelSpaceUi(const RawDraw& draw,const aot::Blob& vertex,
    const aot::ReflectedShader* reflection,native::Size source) {
  if(!reflection || !draw.observed_shader_constants ||
     !aot::HasOriginalPixelSpaceProjection(vertex,*reflection,
        *draw.observed_shader_constants,source.width,source.height))return false;
  try {
    const auto g=gpu::live::DecodeOriginalRuntimeGeometry(
        draw,gpu::live::InspectScalarInterface(vertex));
    if(g.point_list || g.line_list || g.attributes.empty() || g.layout.empty() ||
       g.layout.front().InputIndex!=0u || g.indices.empty() ||
       g.attributes.front().size()!=g.vertex_count)return false;
    if(vertex.scalar_verified_world_view_position) {
      // The exact audited module computes Position=ViewProj*(World*p).
      // Raw local coordinates alone cannot prove pixel-space HUD ownership.
      if(reflection->world.index!=7u || reflection->world.count!=4u ||
         !aot::ScalarReadsOriginalMatrix(vertex,reflection->world))return false;
      std::array<float,16> world{};
      for(uint32_t i=0;i<4u;++i) {
        const auto reg=ReadOriginalShaderFloat4(*draw.observed_shader_constants,
            OriginalShaderStage::Vertex,7u+i);
        if(!reg)return false;
        std::copy(reg->begin(),reg->end(),world.begin()+i*4u);
      }
      auto transformed=g.attributes.front();
      for(const auto index:g.indices) {
        if(index>=transformed.size())return false;
        const auto p=native::OriginalAffineUiPosition(world,g.attributes.front()[index]);
        if(!p)return false;
        transformed[index]=*p;
      }
      // Only this exact audited VS proves both affine World and the
      // pixel-space ViewProj. Valid off-canvas triangles are still in
      // that same UI coordinate system. Preserve the original fitted
      // viewport instead of applying a world-camera aspect expansion.
      return native::ValidOriginalPixelSpaceCanvasGeometry(
          transformed,g.indices,source.width,source.height);
    }
    return native::IntersectsOriginalPixelSpaceCanvas(
        g.attributes.front(),g.indices,source.width,source.height);
  } catch(const std::exception&) {return false;}
}
// Capture the same reflection/read/shape tests used by admission. This
// runs only on a rejected draw with a private QA witness; it cannot
// authorize a render or mutate any original constants.
gpu::OriginalProjectionFailureDetails DescribeOriginalProjectionFailure(
    const aot::Digest& digest,const aot::Blob& vertex,
    const aot::ReflectedShader* reflection,const RawDraw& draw,
    native::Size source,bool static_clip,bool pixel_ui,bool unit_w_geometry) {
  gpu::OriginalProjectionFailureDetails out;
  std::copy(digest.begin(),digest.end(),out.vertex_digest.begin());
  out.static_clip=static_clip;
  out.unit_w_program=aot::SupportsOriginalUnitWClipProgram(vertex);
  out.unit_w_geometry=unit_w_geometry;
  out.pixel_ui=pixel_ui;
  if(!reflection || !draw.observed_shader_constants)return out;
  const auto& captured=*draw.observed_shader_constants;
  out.complete_float_banks=captured.complete_float_banks;
  const std::array ranges{reflection->view_projection,reflection->sky_view_projection};
  for(size_t j=0;j<ranges.size();++j) {
    const auto range=ranges[j];auto& candidate=out.candidates[j];
    candidate.index=range.index;candidate.count=range.count;
    if(!range.Present() || !aot::ScalarReadsOriginalMatrix(vertex,range))continue;
    candidate.reads_all=true;
    if(!out.complete_float_banks)continue;
    std::array<float,16> matrix{};
    bool complete=true;
    for(uint32_t i=0;i<4;++i) {
      const auto reg=ReadOriginalShaderFloat4(captured,OriginalShaderStage::Vertex,range.index+i);
      if(!reg){complete=false;break;}
      std::copy(reg->begin(),reg->end(),matrix.begin()+i*4);
    }
    candidate.complete=complete;
    if(!complete)continue;
    candidate.pixel_space=camera::IsOriginalPixelSpaceProjection(matrix,source.width,source.height);
    const auto convention=aot::IdentifyLivePerspectiveStorage(matrix,double(source.width)/source.height);
    if(convention)candidate.perspective_convention=static_cast<uint32_t>(*convention);
  }
  return out;
}
std::optional<AutomaticSceneContract> ProjectAutomaticSceneContract(
    const Frame& frame,native::Size backbuffer,const OfflineShaderPack& pack,
    const gpu::OriginalSourceTargetFormat& target,xdk::OriginalSurfaceExtent source,
    bool open,const char** rejection,gpu::OriginalTargetFailureWitness* witness) {
  if(rejection)*rejection=nullptr;
  const auto reject=[&](const char* reason)->std::optional<AutomaticSceneContract> {
    if(rejection)*rejection=reason;
    return {};
  };
  if(witness){*witness={};witness->phase="projection";}
  AutomaticSceneContract result{};
  result.format=target.format;
  const auto& graph=result.format.original_graph;
  const double source_aspect=double(source.width)/source.height;
  const bool aspect_change=uint64_t(backbuffer.width)*source.height!=
                           uint64_t(backbuffer.height)*source.width;
  // The same original vertex program can occur hundreds of times in a
  // city frame. Cache only immutable SPIR-V clip semantics; live camera
  // register validation below remains per Draw.
  std::map<aot::Digest,bool> clip_programs;
  if(aspect_change && (!pack.shaders || !pack.reflection || !pack.effects || !pack.virtual_ids))
    return reject("projection: shader metadata unavailable");
  if(aspect_change) {
    result.projection_sequence=frame.sequence;
    result.projection_proofs.resize(frame.calls.size());
  }
  // All known source images have a single output. A distinct source RT is
  // never aliased to the main scene just because it is the same extent.
  // Non-screen-sized targets retain their exact original extent and
  // projection; screen-sized targets still require a proven view ABI.
  for(size_t ordinal=0;ordinal<frame.calls.size();++ordinal) {
    if(witness)witness->draw=static_cast<uint32_t>(ordinal);
    const auto& draw=frame.calls[ordinal];
    // The target planner can be reached from immutable frames whose first
    // missing shader prevented heavy register capture. A missing guest
    // device snapshot or projection constants is not a valid 16:10 camera
    // contract; reject before dereferencing either optional owner.
    if(!draw.observed_vs_matrices)
      return reject("projection: original Draw target snapshot missing");
    const auto& state=*draw.observed_vs_matrices;
    const auto& extent=OriginalDrawRasterExtent(state);
    if(witness){witness->rt0=state.original_rt0_guest_object;witness->depth=state.original_depth_guest_object;}
    if(aspect_change) {
      if(!HasOriginalDrawProgram(draw))return reject("projection: original Draw program unverified");
      const auto vs=aot::ResolveOriginalLiveXdkShaderSource(*pack.virtual_ids,
          *draw.observed_live_vertex_shader_header,state.original_vs_guest_object,
          aot::Stage::Vertex,frame.sequence,static_cast<uint32_t>(ordinal));
      if(!vs)return reject("projection: original vertex shader identity unresolved");
      bool font_program=false;
      if(!IsVerifiedVertexOnlyDraw(draw)) {
        const auto ps=aot::ResolveOriginalLiveXdkShaderSource(*pack.virtual_ids,
            *draw.observed_live_pixel_shader_header,state.original_ps_guest_object,
            aot::Stage::Pixel,frame.sequence,static_cast<uint32_t>(ordinal));
        const auto effect=*draw.observed_live_eor_effect_pass;
        if(!ps || !pack.effects->HasPair(effect.effect_hash,effect.pass_index,*vs,*ps))
          return reject("projection: original effect pass identity unresolved");
        font_program=ui::MatchesOriginalUsaFontMainProgram(effect.effect_hash,effect.pass_index,*vs,*ps);
      }
      // The target planner admitted this exact immutable Draw only after
      // authentic shader/geometry/fixed-state fullscreen coverage was
      // proved. Material preparation already consumes this same proof.
      // Do not demand another unrelated perspective or UI classification.
      // Keep the live program/paired effect identity checks above.
      if(result.format.full_color_overwrites.Contains(frame.sequence,static_cast<uint32_t>(ordinal)))
        continue;
      if(font_program) {
        const auto font=draw.kind==Kind::EndVertices ? ui::ResolveUsaInlineFontLayout(draw) :
                                                      ui::ResolveUsaBufferedFontLayout(draw);
        if(!font && !HasRuntimeFontGeometry(draw)) {
          const auto* vertex=pack.shaders->Find(*vs,aot::Stage::Vertex);
          if(!vertex || !CanDecodeOriginalRuntimeFont(draw,*vertex))
            return reject("projection: original Font_Main geometry missing");
        }
      } else if(state.raster && extent &&
                gpu::OriginalRasterHasNoCoverage(*state.raster,*extent)) {
        // The actual viewport/scissor provably emits zero fragments at any
        // positive scale. Keep original vertex work, but no camera rewrite
        // is necessary. The backend independently checks this same Draw.
        continue;
      } else if(!extent ||
                (extent->width==source.width && extent->height==source.height)) {
        const auto* shader=pack.shaders->Find(*vs,aot::Stage::Vertex);
        const auto* reflection=pack.reflection->Find(*vs,aot::Stage::Vertex);
        if(!shader)return reject("projection: original vertex shader unavailable");
        const auto [clip,inserted]=clip_programs.try_emplace(*vs,false);
        if(inserted)clip->second=shader->scalar_preserves_clip_xyw ?
            *shader->scalar_preserves_clip_xyw :
            aot::ScalarPreservesClipXYW(shader->spirv);
        auto& proof=result.projection_proofs[ordinal].emplace();
        proof.vertex=*vs;
        // Material preparation also needs to distinguish pixel-space UI
        // from a normalized full-screen pass, even for clip-preserving VS.
        // Decode and classify the immutable source once, not again per PSO.
        proof.pixel_ui=HasVerifiedPixelSpaceUi(draw,*shader,reflection,{source.width,source.height});
        const bool unit_w_geometry=!clip->second && !proof.pixel_ui && HasVerifiedUnitWClip(draw,*shader);
        proof.clip_preserved=clip->second || proof.pixel_ui || unit_w_geometry;
        // A real Font_Main or already clip-space shader does not consume
        // camera matrices for 16:10 projection. Perspective world Draws do:
        // never dereference missing full registers or invent a FOV.
        if(!proof.clip_preserved) {
          if(!reflection)return reject("projection: perspective shader reflection unavailable");
          if(!draw.observed_shader_constants)
            return reject("projection: original vertex constants missing");
          proof.perspective=aot::IdentifyLiveScalarProjection(*shader,*reflection,
                 *draw.observed_shader_constants,source_aspect);
          if(!proof.perspective) {
            if(witness) {
              // A failed optional diagnostic must not replace the actual
              // rejection or propagate through the game rendering hook.
              try {
                witness->projection=DescribeOriginalProjectionFailure(*vs,*shader,reflection,draw,
                    {source.width,source.height},clip->second,proof.pixel_ui,unit_w_geometry);
              } catch (...) {}
            }
            return reject("projection: neither original clip-space nor perspective matrix proven");
          }
        }
      }
    }
  }
  native::FrameSetup setup;
  setup.backbuffer=backbuffer;setup.original_guest={source.width,source.height};
  setup.engine_draw_hook_verified=true;
  setup.offline_shader_cache_verified=true;
  setup.samples=target.samples;
  setup.projection_hook_verified=aspect_change;
  result.output=native::PlanFrame(setup);
  if(witness){witness->phase="output";witness->draw=UINT32_MAX;witness->rt0=0;witness->depth=0;}
  if(!result.output.direct_engine_path_ready)return reject("output: native frame setup incomplete");
  if(!gpu::OriginalTargetGraphFitsBudget(result.format.original_graph,result.output,
      gpu::kMaxOriginalSceneImageBytes,open))
    return reject("output: original target graph exceeds host budget");
  return result;
}
std::optional<AutomaticSceneContract> OriginalTargetContract(
    const Frame& frame,native::Size backbuffer,const OfflineShaderPack& pack,
    const char** rejection=nullptr,gpu::OriginalTargetFailureWitness* witness=nullptr,
    const gpu::OriginalTargetContentHistory* previous_content=nullptr) {
  if(rejection)*rejection=nullptr;
  const auto reject=[&](const char* reason)->std::optional<AutomaticSceneContract> {
    if(rejection)*rejection=reason;
    return {};
  };
  const char* target_rejection=nullptr;
  const auto plan_target=[&](const gpu::OriginalFullColorOverwrites* overwrites) {
    auto candidate=gpu::PlanOriginalNativeTargets(frame,0,0,&target_rejection,
        overwrites,witness,backbuffer,previous_content);
    if(candidate && previous_content && candidate->format.inherited_target_content) {
      const auto& graph=candidate->format.original_graph;
      const auto final=graph.extents.find(graph.final_color);
      const native::Size logical=final==graph.extents.end()?native::Size{}:
          native::Size{final->second.width,final->second.height};
      if(!logical.width || !logical.height ||
         !gpu::MatchesPresentedOriginalTargetContent(*previous_content,
             candidate->format,logical,backbuffer,candidate->samples))
        candidate=gpu::PlanOriginalNativeTargets(frame,0,0,&target_rejection,
            overwrites,witness,backbuffer,nullptr);
    }
    return candidate;
  };
  auto target=plan_target(nullptr);
  const auto reason=target_rejection?std::string_view(target_rejection):std::string_view{};
  if(!target && (reason=="Resolve requires initialized color target" ||
                 reason=="Draw blends with uninitialized RT0")) {
    const auto overwrites=ProveOriginalFullColorOverwrites(frame,pack);
    if(!overwrites.ordinals.empty())
      target=plan_target(&overwrites);
  }
  if(!target) {
    if(rejection)*rejection=target_rejection?target_rejection:"original target graph rejected";
    return {};
  }
  return ProjectAutomaticSceneContract(frame,backbuffer,pack,*target,
      target->format.original_graph.extents.at(target->format.original_graph.final_color),
      false,rejection,witness);
}
struct AutomaticOpenContract {
  AutomaticSceneContract contract;
  gpu::OriginalOpenTargetPlan plan;
};
std::optional<AutomaticOpenContract> OriginalOpenTargetContract(const Frame& frame,
    native::Size backbuffer,const OfflineShaderPack& pack,uint32_t front,
    uint32_t initial_samples=0,const char** rejection=nullptr) {
  gpu::OriginalFullColorOverwrites overwrites;
  const char* detail=nullptr;
  auto plan=gpu::PlanCapturedOriginalNativeTargetPrefix(frame,front,backbuffer,&detail);
  const auto reason=detail?std::string_view(detail):std::string_view{};
  if(!plan && (reason=="open prefix lacks independent surface lifetimes" ||
               reason=="Resolve requires initialized color target" ||
               reason=="Draw blends with uninitialized RT0")) {
    overwrites=ProveOriginalFullColorOverwrites(frame,pack);
    if(!overwrites.ordinals.empty())
      plan=gpu::PlanCapturedOriginalNativeTargetPrefix(frame,front,backbuffer,&detail,&overwrites);
  }
  if(!plan) {
    if(rejection)*rejection=detail?detail:"open original target graph rejected";
    return {};
  }
  const auto& g=plan->graph;
  const auto first=g.colors.empty()?g.depths.front():g.colors.front();
  // The open scene's initial bookkeeping sample count remains fixed
  // until the actual terminal color is known. Every attachment uses
  // the independently observed per-owner sample count, not this default.
  const auto samples=initial_samples?initial_samples:g.Samples(first,0);
  gpu::OriginalSourceTargetFormat target{gpu::OriginalOpenSceneFormat(*plan,&overwrites),samples};
  auto contract=ProjectAutomaticSceneContract(frame,backbuffer,pack,target,
      {plan->logical_screen.width,plan->logical_screen.height},true,rejection,nullptr);
  if(!contract)return {};
  return AutomaticOpenContract{std::move(*contract),std::move(*plan)};
}

bool SameAutomaticScene(const AutomaticSceneContract& a,
                        const AutomaticSceneContract& b) noexcept {
  const auto& x=a.format.original_screen;
  const auto& y=b.format.original_screen;
  return a.output.backbuffer.width==b.output.backbuffer.width &&
         a.output.backbuffer.height==b.output.backbuffer.height &&
         a.output.original_guest.width==b.output.original_guest.width &&
         a.output.original_guest.height==b.output.original_guest.height &&
         a.output.samples==b.output.samples &&
         a.format.color==b.format.color && a.format.depth==b.format.depth &&
         x.guest_device==y.guest_device &&
         x.guest_rt0==a.format.original_graph.final_color &&
         y.guest_rt0==b.format.original_graph.final_color &&
         x.guest_depth==y.guest_depth &&
         gpu::SameOriginalTargetStorage(a.format.original_graph,b.format.original_graph);
}
// Archive identity, immutable GPU mesh allocations, texture residency and
// compiled source shader modules are independent of the current screen RT
// graph. Share them across menu/gameplay transitions and native resizes.
// The scene/backend itself is deliberately NOT shared: its target and PSO
// witnesses must be rebuilt for the exact next original command timeline.
struct AutomaticEorResources {
  Diligent::IRenderDevice* device;
#ifdef _WIN32
  // Target owner recreation must not reset the queue's fence or source labels.
  std::shared_ptr<gpu::NativeSegmentSync> segment_sync;
#endif
  OfflineShaderPack pack;
  std::filesystem::path game_data_root;
  source::GraphicsArchivePaths original_archives;
  textures::OriginalXboxTextureAssets original_texture_assets;
  gpu::DiligentMeshUploadBackend meshes;
  gpu::DiligentAotShaderModules shaders;
  gpu::DiligentOriginalTextureResidency textures;
  std::shared_ptr<world::NativeWorldStream> source_models;
  std::shared_ptr<world::OriginalMaterialCandidateIndex> candidates;
  gpu::live::ScalarAnalysisCache scalar_analysis;
  // This index is loaded once per authenticated archive generation and
  // never mutated afterwards. Keep bounded PREFETCH hints across frames
  // and render-target rebuilds, not any live Draw or GPU residency proof.
  using TextureSetKey=std::pair<uint16_t,std::array<uint32_t,16>>;
  struct CandidateHint {
    std::vector<world::OriginalSurfaceCandidate> surfaces;
    bool exceeds_limit=false;
    size_t page=SIZE_MAX;
  };
  std::map<TextureSetKey,CandidateHint> candidate_hints;
  const CandidateHint& PrefetchCandidates(
      const std::array<uint32_t,16>& keys,uint16_t mask,uint64_t sequence) {
    const TextureSetKey key{mask,keys};
    auto found=candidate_hints.find(key);
    if(found==candidate_hints.end()) {
      CandidateHint hint;
      hint.surfaces=candidates->FindLiveSurfaceCandidates(keys,mask,0,96,&hint.exceeds_limit);
      // Bound ownership to 4096 texture sets of <=96 source surfaces.
      if(candidate_hints.size()>=4096u)candidate_hints.erase(candidate_hints.begin());
      found=candidate_hints.emplace(key,std::move(hint)).first;
    }
    auto& hint=found->second;
    const auto page=static_cast<size_t>(sequence/60u);
    if(hint.exceeds_limit && hint.page!=page) {
      // The legacy worker already uses rotating pages of authentic
      // archive owners. These are I/O hints ONLY, never a complete
      // candidate set for selecting a live model from its VB/IB.
      hint.surfaces=candidates->PrefetchLiveSurfaceCandidatesPage(keys,mask,page,12);
      hint.page=page;
    }
    return hint;
  }

  static source::GraphicsArchivePaths RequireOriginalGraphicsArchives(
      const std::filesystem::path& root) {
    const auto found=source::FindGraphicsArchives(root);
    if(!found || found->streams.empty())
      throw std::invalid_argument(
          "Original USA indexed MODELS/TEXTURES/TEXSTREAMS ARC family is incomplete");
    const auto index=Index::LoadPinnedUsaGraphicsArchive(found->index);
    const auto models=index.groups().find("Models");
    const auto texture_group=index.groups().find("Textures");
    const auto streams=index.groups().find("TexStreams");
    if(models==index.groups().end() || models->second.size()!=4174u ||
       texture_group==index.groups().end() || texture_group->second.size()!=6669u ||
       streams==index.groups().end() || streams->second.size()!=5836u ||
       !ArchiveCoversIndexedGroup(models->second,found->models) ||
       !ArchiveCoversIndexedGroup(texture_group->second,found->textures) ||
       !ArchiveCoversIndexedGroup(streams->second,found->streams))
      throw std::invalid_argument("Original USA archive family failed exact index census/coverage");
    return *found;
  }
  AutomaticEorResources(Diligent::IRenderDevice* render_device,OfflineShaderPack source_pack,
      const std::filesystem::path& original_game_root)
      :device(render_device),pack(std::move(source_pack)),
        game_data_root(std::filesystem::weakly_canonical(original_game_root)),
        original_archives(RequireOriginalGraphicsArchives(game_data_root)),
        original_texture_assets(hulk::eor::textures::OriginalXboxTextureAssets::OpenPinnedUsa(
            original_archives.index,original_archives.textures,original_archives.streams)),
        meshes(render_device),shaders(render_device),
        textures(render_device,original_texture_assets) {
    if(!pack.shaders || !pack.effects || !pack.reflection ||
       !pack.virtual_ids || !pack.samplers)
      throw std::invalid_argument("Incomplete live EoR source resources");
    candidates=std::make_shared<world::OriginalMaterialCandidateIndex>();
    candidates->LoadFromOriginalXboxArchive(
        original_archives.index,original_archives.models);
    auto archive_models=std::make_unique<world::ArchiveModelSource>(
        original_archives.index,original_archives.models);
    source_models=std::make_shared<world::NativeWorldStream>(
        std::move(archive_models),meshes,std::vector<world::LodTier>{});
    constexpr std::array<uint32_t,1> frontend_model{0x21e3a96cu};
    source_models->RequestSourceVerifiedModels(frontend_model,true);
  }
  bool MatchesArchiveDevice(Diligent::IRenderDevice* render_device,
      const std::filesystem::path& install_root) const {
    return render_device && device==render_device &&
        game_data_root==install_root;
  }
    bool MatchesShaderPack(const OfflineShaderPack& source) const noexcept {
    return pack.shaders==source.shaders && pack.effects==source.effects &&
        pack.reflection==source.reflection && pack.samplers==source.samplers &&
        pack.virtual_ids==source.virtual_ids;
  }
  bool Matches(Diligent::IRenderDevice* render_device,const OfflineShaderPack& source,
      const std::filesystem::path& install_root) const {
    return MatchesArchiveDevice(render_device,install_root) &&
        MatchesShaderPack(source);
  }
};
// A weak reference cannot retain resources beyond their owning GPU
// catalogue; only the existing sole Vulkan worker may read or replace it.
thread_local std::weak_ptr<AutomaticEorResources> g_automatic_resources;

// A per-owner GPU timeline replaces the forced vkQueueWaitIdle on EACH
// correctly submitted EoR frame. Every dynamic font/physics debris Draw
// keeps its original host VB/IB, PSO and shader bindings alive until the
// actual Vulkan fence completes. This is not an elapsed-frame heuristic.
struct OriginalEorGpuCompletion {
  Diligent::RefCntAutoPtr<Diligent::IDeviceContext> context;
  Diligent::RefCntAutoPtr<Diligent::IFence> fence;
  gpu::DiligentEorDirectBackend* backend=nullptr; // owned by AutomaticEorOwner
  std::deque<std::pair<uint64_t,uint64_t>> in_flight; // fence value, source frame
  uint64_t last_signal=0;
  OriginalEorGpuCompletion(Diligent::IRenderDevice* device,
      Diligent::IDeviceContext* worker,gpu::DiligentEorDirectBackend* gpu)
      :context(worker),backend(gpu) {
    if(device) {
      Diligent::FenceDesc desc{};
      desc.Name="Original EoR native in-flight Draw retirement";
      desc.Type=Diligent::FENCE_TYPE_CPU_WAIT_ONLY;
      // A backend without fences falls back to the existing completion
      // barrier. It must never fake GPU completion to release live VBs.
      try {device->CreateFence(desc,&fence);} catch (...) {fence.Release();}
    }
  }
  void Poll() {
    if(!fence || !backend)return;
    const auto completed=fence->GetCompletedValue();
    uint64_t safe=0;
    while(!in_flight.empty() && in_flight.front().first<=completed) {
      safe=in_flight.front().second;
      in_flight.pop_front();
    }
    if(safe)backend->RetireCompletedOriginalFontDraws(safe);
  }
  bool Submit(uint64_t original_frame) {
    if(!context || !backend || !original_frame)return false;
    if(!fence) {
      context->Flush();
      context->WaitForIdle();
      backend->RetireCompletedOriginalFontDraws(original_frame);
      return true;
    }
    if(last_signal==UINT64_MAX)return false;
    // The worker and its immediate Vulkan context are single-threaded.
    // Signal AFTER the last EoR Draw/Resolve/Composite, flush and check
    // actual completion only; never free by source Present sequence alone.
    const uint64_t value=last_signal+1;
    context->EnqueueSignal(fence,value);
    context->Flush();
    last_signal=value;
    in_flight.emplace_back(value,original_frame);
    Poll();
    if(in_flight.size()>3) {
      // Wait only for the oldest queued Draw resources to become reusable.
      fence->Wait(in_flight.front().first);
      Poll();
    }
    return true;
  }
  ~OriginalEorGpuCompletion() noexcept {
    if(in_flight.empty() || !context)return;
    try {
      context->Flush();
      context->WaitForIdle();
      Poll(); // original backend is still alive: member destruction order
    } catch (...) {
      // On device loss keep references until the existing device teardown.
    }
  }
};
struct OriginalFrameGpu {
  native_x_renderer::Device* worker=nullptr;
#ifdef _WIN32
  gpu::EorWin32VulkanHost* window=nullptr;
#endif
  Diligent::IRenderDevice* device() const noexcept {
#ifdef _WIN32
    if(window)return window->Device();
#endif
#if defined(HULK_EOR_ONLY)
    return nullptr; // independent host above is mandatory
#else
    return worker->device();
#endif
  }
  Diligent::IDeviceContext* context() const noexcept {
#ifdef _WIN32
    if(window)return window->Context();
#endif
#if defined(HULK_EOR_ONLY)
    return nullptr; // independent host above is mandatory
#else
    return worker->context();
#endif
  }
  Diligent::ISwapChain* swap_chain() const noexcept {
#ifdef _WIN32
    if(window)return window->SwapChain();
#endif
#if defined(HULK_EOR_ONLY)
    return nullptr; // independent host above is mandatory
#else
    return worker->swap_chain();
#endif
  }
};
struct AutomaticEorOwner {
  OriginalFrameGpu worker_host;
  Diligent::ISwapChain* const owner_swapchain;
  std::shared_ptr<AutomaticEorResources> resources;
  const OfflineShaderPack& pack;
  AutomaticSceneContract contract;
  gpu::DiligentSceneTargets scene;
  gpu::PresentedOriginalTargetContentStore presented_target_content;
  gpu::DiligentMeshUploadBackend& meshes;
  gpu::DiligentAotShaderModules& shaders;
  gpu::DiligentOriginalTextureResidency& textures;
#ifdef _WIN32
  std::unique_ptr<gpu::NativeWin32EorBackbuffer> worker_output;
#else
  std::unique_ptr<gpu::DiligentEorHostOutput> worker_output;
#endif
  Diligent::RefCntAutoPtr<Diligent::IBuffer> shared_constants;
  std::shared_ptr<world::NativeWorldStream> source_models;
  std::shared_ptr<world::OriginalMaterialCandidateIndex> candidates;
  std::unique_ptr<gpu::DiligentEorDirectBackend> backend;
  std::unique_ptr<OriginalEorGpuCompletion> gpu_completion;
#ifdef _WIN32
  std::unique_ptr<gpu::EorNativeFrameExecutor> native_executor;
#endif
  gpu::live::ScalarAnalysisCache& scalar_analysis;
  uint64_t checked_sequence=0;
  native::Size checked_size{};
  bool checked_accepts=false,checked_rebuild=false;

  AutomaticEorOwner(OriginalFrameGpu host,
      std::shared_ptr<AutomaticEorResources> source,AutomaticSceneContract source_contract,
      std::optional<gpu::OriginalOpenTargetPlan> live_open=std::nullopt)
      :worker_host(host),owner_swapchain(host.swap_chain()),
       resources(std::move(source)),pack(resources->pack),contract(std::move(source_contract)),
       scene(host.device(),host.context()),meshes(resources->meshes),
       shaders(resources->shaders),textures(resources->textures),
       source_models(resources->source_models),candidates(resources->candidates),
       scalar_analysis(resources->scalar_analysis) {
    gpu::DiligentEorDirectBackend::CompositeOutput composite;
#ifdef _WIN32
    if(host.window) {
      composite=[window=host.window](Diligent::ITextureView* color,native::Rect rect,native::Size size) {
        const bool requested=rex::cvar::Query<bool>("hulk_eor_spatial_aa");
        window->SetSpatialAa(requested);
        const bool presented=window->CompositeOriginalColor(color,rect,size,rex::cvar::Query<bool>("vsync"));
        if(presented && requested && window->SpatialAaUnavailable()) {
          // An unavailable optional pass must not make the settings UI
          // claim it ran. Disable only the live preference; leave the
          // stored preference available for a future supported device.
          // Logging after Present must never turn success into a retry.
          try {
            (void)rex::cvar::SetFlagByName("hulk_eor_spatial_aa","false");
            REXLOG_WARN("[HULK/EOR-AA] Spatial AA unavailable; exact native presentation retained");
          } catch(...) {}
        }
        return presented;
      };
    } else
#endif
    {
#ifdef _WIN32
      worker_output=std::make_unique<gpu::NativeWin32EorBackbuffer>();
      if(!worker_output->Initialize(host.device(),host.context(),host.swap_chain()))
        throw std::invalid_argument("Incomplete native Windows EoR scene output");
      composite=[output=worker_output.get()](Diligent::ITextureView* color,
          native::Rect rect,native::Size size) {
        return output->Composite(color,rect,size);
      };
#else
      worker_output=std::make_unique<gpu::DiligentEorHostOutput>(
          *host.device(),*host.context(),*host.swap_chain());
      if(!worker_output->Initialize())
        throw std::invalid_argument("Incomplete live EoR scene output");
      composite=gpu::BindNativeEorVulkanBackbuffer(*worker_output);
#endif
    }
    std::array<uint32_t,8> native_values{};
    Diligent::BufferDesc desc{};
    desc.Name="Hulk scalar host ABI constants";
    desc.BindFlags=Diligent::BIND_UNIFORM_BUFFER;
    desc.Usage=Diligent::USAGE_DYNAMIC;
    desc.CPUAccessFlags=Diligent::CPU_ACCESS_WRITE;
    desc.Size=sizeof(native_values);
    host.device()->CreateBuffer(desc,nullptr,&shared_constants);
    if(!shared_constants)throw std::runtime_error("Scalar Vulkan shared UBO unavailable");
    auto bind=[this,context=host.context()](Diligent::IShaderResourceBinding* binding,
        const aot::ReflectedShader&,const aot::ReflectedShader&,
        const native::IndexedDraw&,const aot::OriginalDrawVsMatrices&,
        const xdk::OriginalShaderRegisters& registers,std::span<const float>,std::span<const float>) {
      if(!binding || !shared_constants || !context || !registers.fixed_graphics_state)return false;
      const auto alpha=gpu::ResolveOriginalScalarAlpha(*registers.fixed_graphics_state);
      if(!alpha)return false;
      // A shader with no shared uniform block does not consume these bytes.
      // Avoid allocating dynamic uniform storage for such draws, especially
      // the original depth-only prepass. Source validation above is unchanged.
      auto* vertex_shared=binding->GetVariableByName(Diligent::SHADER_TYPE_VERTEX,"HulkSharedConstants");
      auto* pixel_shared=binding->GetVariableByName(Diligent::SHADER_TYPE_PIXEL,"HulkSharedConstants");
      if(!vertex_shared && !pixel_shared)return true;
      std::array<uint32_t,8> shared{};
      if(const auto bits=PackOriginalScalarBooleans(registers))shared[0]=*bits;
      shared[4]=std::bit_cast<uint32_t>(alpha->threshold);
      shared[5]=alpha->flags;
      void* mapped=nullptr;
      context->MapBuffer(shared_constants,Diligent::MAP_WRITE,Diligent::MAP_FLAG_DISCARD,mapped);
      if(!mapped)return false;
      std::memcpy(mapped,shared.data(),sizeof(shared));
      context->UnmapBuffer(shared_constants,Diligent::MAP_WRITE);
      for(auto* var:{vertex_shared,pixel_shared})
        if(var && var->Get()!=shared_constants.RawPtr())
          var->Set(shared_constants.RawPtr(),Diligent::SET_SHADER_RESOURCE_FLAG_ALLOW_OVERWRITE);
      return true;
    };
    backend=std::make_unique<gpu::DiligentEorDirectBackend>(
        host.device(),host.context(),scene,meshes,shaders,*pack.shaders,*pack.effects,
        contract.output,contract.format,std::vector<gpu::NativeEorPassResources>{},
        std::vector<gpu::NativeEorDrawBuffers>{},std::move(bind),
        std::move(composite),std::move(live_open));
#ifdef _WIN32
    if(host.window)
      native_executor=std::make_unique<gpu::EorNativeFrameExecutor>(
          *host.window,*backend,*pack.shaders,*pack.effects,*pack.reflection,&resources->segment_sync);
    else native_executor=std::make_unique<gpu::EorNativeFrameExecutor>(
        host.device(),host.context(),host.swap_chain(),*backend,
        *pack.shaders,*pack.effects,*pack.reflection,&resources->segment_sync);
    if(SignalWitnessEnabled()) {
      native_executor->SetSourceCompletionObserver([](const gpu::NativeSegmentCompletion::Record& record,
          uint64_t observed) noexcept {
        static std::atomic<uint32_t> emitted{0};
        if(!record.boundary.writeback || emitted.load(std::memory_order_relaxed)>=32768u)return;
        if(emitted.fetch_add(1,std::memory_order_relaxed)>=32768u)return;
        try {
          const auto& mark=record.boundary;
          const auto& words=*mark.writeback;
          REXLOG_INFO("[HULK/EOR-SIGNAL-HOST] frame={} device={:08X} ticket={:08X} prefix={} signal={} observed={} guest_address={:08X} cursor_value={:08X}",
              record.frame,mark.device,mark.ticket,mark.prefix,record.signal,observed,
              words.address,words.EncodedCursor());
        } catch(...) {} // Diagnostics cannot change actual completion.
      });
    }
#else
    gpu_completion=std::make_unique<OriginalEorGpuCompletion>(
        host.device(),host.context(),backend.get());
#endif
  }
  void RecordPresentedTargetContent(bool presented) noexcept {
    const auto& output=contract.output;
    (void)presented_target_content.RecordAfterPresent(
        presented,contract.format,output.original_guest,output.backbuffer,output.samples);
  }
  bool SameWorkerHandles() const noexcept {
    return owner_swapchain && owner_swapchain==worker_host.swap_chain() &&
        backend && backend->UsesNativeHostGpu(worker_host.device(),worker_host.context());
  }
  bool Accepts(const Frame& frame,native::Size size,
      const AutomaticSceneContract* planned=nullptr) {
    // Same HWND/extent is not proof that the Vulkan owner survived a reset.
    // Rebuild the catalog before dereferencing a replaced swapchain.
    if(!SameWorkerHandles()) {
      checked_accepts=false;checked_rebuild=true;return false;
    }
    // Front-buffer rotation can be waiting for transient owners from the
    // last submission. Poll before deciding whether to accept the next
    // frame; a rejected frame never reaches Submit's retirement poll.
#ifdef _WIN32
    if(native_executor)native_executor->RetireCompleted();
#else
    if(gpu_completion)gpu_completion->Poll();
#endif
    // A claimed source frame is immutable. Factory refresh, early worker
    // validation and final submission must not repeatedly decode its full
    // Draw/Resolve graph and inspect all source projection shaders.
    if(checked_sequence && checked_sequence==frame.sequence &&
       checked_size.width==size.width && checked_size.height==size.height)
      return checked_accepts;
    checked_sequence=frame.sequence;
    checked_size=size;
    checked_accepts=false;
    checked_rebuild=false;
    // Exclusive mode has already validated this immutable frame against
    // the current shader generation and physical extent. Reuse that plan.
    std::optional<AutomaticSceneContract> computed;
    if(!planned) {
      computed=OriginalTargetContract(frame,size,pack,nullptr,nullptr,
          presented_target_content.Get());
      if(!computed)return false;
      planned=&*computed;
    }
    checked_rebuild=!SameAutomaticScene(contract,*planned);
    if(checked_rebuild || !backend->RebindOriginalFrontBuffer(planned->format))
      return false;
    contract=*planned;
    checked_accepts=true;
    return true;
  }
  std::vector<aot::BoundIndexedDraw> Prepare(const Frame& frame,
      std::vector<std::shared_ptr<const model::UploadedOriginalModel>>& retained,
      gpu::OriginalTargetFailureWitness* failure=nullptr,size_t first_ordinal=0,
      bool continuation=false) {
    if(first_ordinal>frame.calls.size() || (!continuation && first_ordinal))
      throw std::invalid_argument("Invalid original material staging range");
    if(failure){*failure={};failure->phase="material preparation";}
    const auto mark_draw=[&](size_t ordinal,const char* phase) {
      if(!failure)return;
      *failure={};failure->phase=phase;failure->draw=static_cast<uint32_t>(ordinal);
      const auto& call=frame.calls[ordinal];
      if(call.observed_vs_matrices) {
        const auto& live=*call.observed_vs_matrices;
        failure->rt0=live.original_rt0_guest_object;
        failure->depth=live.original_depth_guest_object;
      }
    };
    if(!continuation) {
    std::map<std::string,std::string,std::less<>> pc_bindings;
    if(ui::PcPromptInputActive()) {
      for(const char* key:{"hulk_bind_confirm","hulk_bind_back","hulk_bind_primary",
          "hulk_bind_secondary","hulk_bind_lt","hulk_bind_rt","hulk_bind_lb",
          "hulk_bind_rb","hulk_bind_start","hulk_bind_select","hulk_bind_menu_up",
          "hulk_bind_menu_down","hulk_bind_menu_left","hulk_bind_menu_right",
          "hulk_bind_forward","hulk_bind_left","hulk_bind_backward","hulk_bind_right"}) {
#if defined(HULK_XEX_RUNTIME)
        const auto value=ui::DefaultPcPromptBinding(key);
        if(!value.empty())pc_bindings.emplace(key,std::string(value));
#else
        pc_bindings.emplace(key,rex::cvar::Query<std::string>(key));
#endif
      }
    }
    // Native AF is a real Vulkan sampler option, not an SDK/Xenos override.
    const auto native_af=rex::cvar::Query<int32_t>("hulk_world_anisotropy");
    const int32_t encoded_af=native_af==16?5:native_af==8?4:native_af==4?3:
        native_af==2?2:native_af==1?1:-1;
    if(!backend->SetHostPresentationOptions(encoded_af,std::move(pc_bindings),
        rex::cvar::Query<bool>("hulk_world_full_mips")))
      throw std::runtime_error("Native host settings cannot change during an active scene");
    }
    std::vector<aot::BoundIndexedDraw> ordered;
    ordered.reserve(frame.calls.size()-first_ordinal);
    // Strong owners remain attached to this source frame until the
    // existing worker's Vulkan queue completion barrier.
    std::map<uint32_t,std::shared_ptr<const model::UploadedOriginalModel>> models;
    std::set<size_t> runtime_required;
    std::set<uint32_t> requested;
    // Cache only immutable archive intersections across source frames.
    // Recheck actual residency, live geometry, shaders and materials below
    // on EVERY Draw, including when a cached hint contains no candidates.
    // Discover only source-proven texture candidates. Request ALL unique
    // original archive owners for the sampled texture set (bounded).
    // A unique match among an incomplete subset is not archive proof.
    for(size_t ordinal=first_ordinal;ordinal<frame.calls.size();++ordinal) {
      mark_draw(ordinal,"archive candidate preparation");
      const auto& call=frame.calls[ordinal];
      const auto& parent=call.original_engine_shader_method;
      if(contract.format.full_color_overwrites.Contains(frame.sequence,static_cast<uint32_t>(ordinal))) {
        runtime_required.insert(ordinal);continue;
      }
      // The archive/live skin index lane shares the #361-proven XDK
      // BLENDINDICES0 conversion. Archive geometry is still attempted only
      // after the exact live VB/IB window, declaration, material and texture
      // owners are independently matched; every miss falls back to the
      // source-verified transient runtime path below.
      if(IsOriginalRuntimeRectDraw(call) || (call.observed_vs_matrices &&
          HasOriginalDepthOnlyFramebuffer(*call.observed_vs_matrices))) {runtime_required.insert(ordinal);continue;}
      if(call.kind==Kind::EndVertices) {
        if(call.inline_vertices)runtime_required.insert(ordinal);
        continue;
      }
      if(parent && parent->original_shader_method_guest==0x8266a0c0u) {
        // Font geometry is transient even when the specialized material
        // route is unavailable; never search city archive models for it.
        runtime_required.insert(ordinal);
        continue;
      }
      if(!parent || !call.observed_live_pixel_shader_header ||
         !call.observed_live_pixel_shader_header->pixel_sampling ||
         !parent->original_pass_sampler_slots_verified)
        {runtime_required.insert(ordinal);continue;}
      auto mask=call.observed_live_pixel_shader_header->pixel_sampling->sampled_slots;
      if(call.observed_vs_matrices)
        for(uint32_t slot=0;slot<16;++slot)
          if(contract.format.original_graph.HasResolve(call.observed_vs_matrices->original_texture_guest_objects[slot]))
            mask&=static_cast<uint16_t>(~(1u<<slot));
      const auto archive=SelectOriginalSampledArchiveKeys(call.original_pixel_texture_keys,mask);
      if(!archive) {runtime_required.insert(ordinal);continue;}
      const auto& hint=resources->PrefetchCandidates(archive->keys,archive->mask,frame.sequence);
      if(hint.exceeds_limit) {
        // Never authorize an archive draw from a truncated set. Continue
        // to use exact live geometry while staging a bounded rotating
        // page for later, independently verified source material passes.
        runtime_required.insert(ordinal);
        for(const auto& surface:hint.surfaces) {
          if(requested.size()>=96u)break;
          if(!source_models->ResidentShared(surface.original_model_hash))
            requested.insert(surface.original_model_hash);
        }
        continue;
      }
      if(hint.surfaces.empty()){runtime_required.insert(ordinal);continue;}
      for(const auto& surface:hint.surfaces) {
        const auto hash=surface.original_model_hash;
        if(models.contains(hash))continue;
        // A missing resident cannot become visible until the next worker
        // upload tick. Reuse this frame's negative result for every surface.
        if(requested.contains(hash)){runtime_required.insert(ordinal);continue;}
        auto resident=source_models->ResidentShared(hash);
        if(!resident){runtime_required.insert(ordinal);requested.insert(hash);continue;}
        models.emplace(hash,std::move(resident));
      }
    }
    if(failure){*failure={};failure->phase="archive resource publication";}
    if(!requested.empty()) {
      const std::vector<uint32_t> queue(requested.begin(),requested.end());
      source_models->RequestSourceVerifiedModels(queue);
    }
    std::vector<const model::UploadedOriginalModel*> borrowed;
    for(const auto& [_,model]:models) {
      retained.push_back(model);borrowed.push_back(model.get());
    }
    if(!borrowed.empty())backend->AdoptVerifiedResidentWorldMeshes(borrowed);
    native::FrameMeshLookup mesh_lookup(borrowed);
    for(size_t i=first_ordinal;i<frame.calls.size();++i) {
      mark_draw(i,"native material and geometry preparation");
      const auto& call=frame.calls[i];
      const auto ordinal=static_cast<uint32_t>(i);
      const auto& parent=call.original_engine_shader_method;
      const bool font_parent=parent && parent->original_shader_method_guest==0x8266a0c0u;
      std::optional<ui::VerifiedFontVertexLayout> layout;
      if(font_parent && !call.inline_vertices)
        layout=call.kind==Kind::EndVertices ? ui::ResolveUsaInlineFontLayout(call) :
                                             ui::ResolveUsaBufferedFontLayout(call);
      // If the specialized Font_Main layout is absent, the ordinary
      // original runtime producer must decode and validate all real
      // vertex inputs, effect identity and atlas ownership below.
      // Do not reject a valid alternate font declaration here.
      if(layout) {
        if(!layout->color || !call.observed_vs_matrices ||
           !call.observed_live_vertex_shader_header || !call.observed_live_pixel_shader_header ||
           !call.observed_shader_constants ||
           !call.observed_shader_constants->fixed_graphics_state)
          throw std::invalid_argument("Live original font material or fixed-state registers unavailable");
        const auto& live=*call.observed_vs_matrices;
        const auto vs=aot::ResolveOriginalLiveXdkShaderSource(*pack.virtual_ids,
             *call.observed_live_vertex_shader_header,live.original_vs_guest_object,
             aot::Stage::Vertex,frame.sequence,ordinal);
        const auto ps=aot::ResolveOriginalLiveXdkShaderSource(*pack.virtual_ids,
             *call.observed_live_pixel_shader_header,live.original_ps_guest_object,
             aot::Stage::Pixel,frame.sequence,ordinal);
        if(!vs || !ps || !call.observed_live_eor_effect_pass ||
           !ui::MatchesOriginalUsaFontMainProgram(call.observed_live_eor_effect_pass->effect_hash,
              call.observed_live_eor_effect_pass->pass_index,*vs,*ps) ||
           !pack.effects->HasPair(ui::kOriginalFontMainEffectHash,ui::kOriginalFontMainPassIndex,*vs,*ps))
          throw std::invalid_argument("Original live Font_Main shader identity unavailable");
        const auto* v=pack.shaders->Find(*vs,aot::Stage::Vertex);
        const auto* p=pack.shaders->Find(*ps,aot::Stage::Pixel);
        if(!v || !p || !scalar_analysis.Get(*pack.shaders,*vs,aot::Stage::Vertex).interface.supported ||
           !scalar_analysis.Get(*pack.shaders,*ps,aot::Stage::Pixel).interface.supported)
          throw std::invalid_argument("Original Font_Main scalar ABI unsupported");
        // Dynamic EFont has no model/surface archive ordinal. Its actual
        // atlas texture resource is the material owner; subresource zero
        // is the only atlas binding, not an invented MODELS.ARC record.
        const auto atlas=layout->original_font_atlas_hash;
        gpu::VerifiedNativeMaterialPass material;
        material.original_model_hash=atlas;material.original_surface_ordinal=0;
        auto& pass=material.original_pipeline;
        pass=gpu::live::OriginalScalarPass(call,*vs,*ps,contract.format);
        using namespace Diligent;
        pass.exact_host_input_layout={{0,0,layout->position.components,VT_FLOAT32,False},
                                      {4,1,layout->texcoord.components,VT_FLOAT32,False},
                                      {8,2,layout->color->components,VT_FLOAT32,False}};
        for(auto& element:pass.exact_host_input_layout)element.Stride=16u;
        const auto& pixel_interface=scalar_analysis.Get(*pack.shaders,*ps,aot::Stage::Pixel).interface;
        pass.original_scalar_alpha_test_verified=pixel_interface.has_kill &&
            (pixel_interface.shared_members&24u)==24u;
        const auto alpha=gpu::ResolveOriginalScalarAlpha(*call.observed_shader_constants->fixed_graphics_state);
        if(!alpha || (alpha->flags && !pass.original_scalar_alpha_test_verified))
          throw std::invalid_argument("Original Font_Main alpha test unsupported");
        pass.original_dynamic_font_vertex_layout_verified=true;
        pass.original_host_vertex_layout_verified=true;
        pass.original_view_space=gpu::VerifiedOriginalViewSpace::OriginalAspectHud;
        pass.original_view_space_verified=pass.original_hud_clip_coordinates_verified=true;
        material.original_images=gpu::live::OriginalScalarImages(call,*vs,*ps,
            *pack.shaders,*pack.samplers,atlas,0,1u,textures,contract.format,&scalar_analysis);
        pass.material_pass_verified=true;
        backend->AdoptVerifiedOriginalMaterialPasses({&material,1},textures);
        ordered.push_back(backend->StageVerifiedOriginalFontDraw(
            call,*layout,frame.sequence,ordinal,atlas,0,*pack.virtual_ids));
      } else {
        // Prefer exact resident archive geometry. A transient Draw is
        // independently verified against its actual declaration, VB/IB and
        // original material setter, not treated as an approximate archive match.
        std::optional<gpu::live::ProducedWorldMaterial> archived;
        if(!IsVerifiedVertexOnlyDraw(call) && !runtime_required.contains(i)) {
          try {
            archived=gpu::live::ProduceOriginalWorldMaterial(frame,ordinal,
                borrowed,mesh_lookup,*pack.shaders,*pack.effects,*pack.virtual_ids,*pack.samplers,
                contract.format,textures,&scalar_analysis);
          } catch(const std::invalid_argument&) {}
        }
        auto project=[&](gpu::VerifiedOriginalGraphicsPass& pipeline,const aot::Digest& digest,
                         const gpu::DecodedRuntimeGeometry* prepared_geometry) {
          // View classification also controls PC key art and world AF in
          // 16:9. Only the requirement for projection expansion depends
          // on whether the physical output changes the original aspect.
          const auto& extent=OriginalDrawRasterExtent(*call.observed_vs_matrices);
          const auto source=contract.output.original_guest;
          const double source_aspect=double(source.width)/source.height;
          if(extent && (extent->width!=source.width || extent->height!=source.height)) {
            pipeline.original_view_space=gpu::VerifiedOriginalViewSpace::Offscreen;
            pipeline.original_view_space_verified=true;
            return;
          }
          if(contract.format.full_color_overwrites.Contains(frame.sequence,ordinal)) {
            // This independently proven overwrite must cover the actual
            // native target, not a fitted HUD subrectangle.
            pipeline.original_view_space=gpu::VerifiedOriginalViewSpace::FullOutputPost;
            pipeline.original_view_space_verified=true;
            return;
          }
          // Exact Font_Main pair and authentic inline OR buffered geometry
          // establish screen-space layout even if the specialized material
          // route was unavailable. Keep the ordinary material proof.
          if((HasRuntimeFontGeometry(call) || pipeline.original_runtime_draw_verified) &&
             ui::MatchesOriginalUsaFontMainProgram(pipeline.original_effect_hash,
                 pipeline.original_pass_index,digest,pipeline.original_pixel_shader_sha256)) {
            pipeline.original_view_space=gpu::VerifiedOriginalViewSpace::OriginalAspectHud;
            pipeline.original_view_space_verified=true;
            pipeline.original_hud_clip_coordinates_verified=true;
            return;
          }
          const auto& observed=*call.observed_vs_matrices;
          if(observed.raster && extent &&
             gpu::OriginalRasterHasNoCoverage(*observed.raster,*extent)) {
            pipeline.original_view_space=gpu::VerifiedOriginalViewSpace::NoRasterCoverage;
            pipeline.original_view_space_verified=true;
            return;
          }
          // The target admission gate already classified this exact
          // immutable Draw at non-original aspect. Reuse only a matching
          // frame/ordinal/VS proof; source-aspect frames retain the existing
          // live classification for PC prompts and world anisotropy.
          const auto* proof=contract.ProjectionAt(frame.sequence,ordinal,digest);
          const auto* vertex=proof ? nullptr : pack.shaders->Find(digest,aot::Stage::Vertex);
          const auto* reflected=proof ? nullptr : pack.reflection->Find(digest,aot::Stage::Vertex);
          const bool pixel_ui=proof ? proof->pixel_ui :
              vertex && HasVerifiedPixelSpaceUi(call,*vertex,reflected,source);
          const bool clip_preserved=proof ? proof->clip_preserved : vertex &&
              ((vertex->scalar_preserves_clip_xyw ? *vertex->scalar_preserves_clip_xyw :
                aot::ScalarPreservesClipXYW(vertex->spirv)) ||
               pixel_ui || HasVerifiedUnitWClip(call,*vertex));
          const auto projection=proof ? proof->perspective :
              !clip_preserved && vertex && reflected && call.observed_shader_constants ?
              aot::IdentifyLiveScalarProjection(*vertex,*reflected,*call.observed_shader_constants,source_aspect) :
              std::nullopt;
          if(!projection) {
            if(!clip_preserved) {
              if(contract.output.widescreen_camera)
                throw std::invalid_argument("Live perspective or clip-space camera matrix not proven");
              return; // exact original aspect needs no projection change
            }
            // Geometry is already in clip coordinates. Preserve its original
            // picture aspect unless this is a proven full-screen post pass.
            pipeline.original_view_space=gpu::VerifiedOriginalViewSpace::OriginalAspectHud;
            pipeline.original_view_space_verified=true;
            pipeline.original_hud_clip_coordinates_verified=true;
            const auto& live=*call.observed_vs_matrices;
            const auto& raster=live.raster;
            if(!pixel_ui && raster && native::CoversFullRaster(*raster,source) &&
               call.observed_live_pixel_shader_header &&
               call.observed_live_pixel_shader_header->pixel_sampling) {
              const auto sampled=call.observed_live_pixel_shader_header->pixel_sampling->sampled_slots;
              bool resolved=false;
              for(uint32_t slot=0;slot<16;++slot)
                if((sampled&(1u<<slot)) && contract.format.original_graph.HasResolve(live.original_texture_guest_objects[slot]))
                  resolved=true;
              // A fullscreen post pass must actually cover the entire
              // original viewport. Do not infer that from its effect name.
              if(resolved && xdk::MayCoverOriginalFullscreen(call) &&
                 (call.captured_vertex_bindings || call.inline_vertices)) {
                try {
                  // The transient producer already decoded this exact immutable
                  // Draw with the same shader interface. Avoid repeating all
                  // index compaction, stream gathering and attribute decoding
                  // just to classify postprocess coverage. Archive draws still
                  // require an independent live geometry decode here.
                  std::optional<gpu::DecodedRuntimeGeometry> owned_geometry;
                  if(!prepared_geometry)
                    owned_geometry=gpu::live::DecodeOriginalRuntimeGeometry(call,
                        scalar_analysis.Get(*pack.shaders,digest,aot::Stage::Vertex).interface);
                  const auto& decoded=prepared_geometry?*prepared_geometry:*owned_geometry;
                  bool rect_depth_proven=false;
                  if(decoded.rect_list && pipeline.original_rect_list) {
                    // ProjectionAt deliberately skips fetching vertex on a cache
                    // hit. That proof does not include RECTLIST depth/interface
                    // semantics; recover the same immutable VS in either path.
                    const auto* rect_vertex=vertex?vertex:pack.shaders->Find(digest,aot::Stage::Vertex);
                    rect_depth_proven=rect_vertex && aot::OriginalRectFullscreenDepthProof(*rect_vertex);
                  }
                  if(gpu::live::CoversOriginalFullscreenGeometry(decoded,rect_depth_proven))
                    pipeline.original_view_space=gpu::VerifiedOriginalViewSpace::FullOutputPost;
                } catch(const std::exception&) {}
              }
            }
            return;
          }
          pipeline.original_view_space=gpu::VerifiedOriginalViewSpace::MainPerspective;
          pipeline.original_view_space_verified=true;
          pipeline.source_main_view=gpu::VerifiedOriginalMainView{
              projection->proof,projection->registers.index,source_aspect,true};
        };
        if(IsVerifiedVertexOnlyDraw(call)) {
          auto produced=gpu::live::ProduceOriginalVertexOnlyMaterial(call,frame.sequence,ordinal,
              *pack.shaders,pack.virtual_ids,contract.format,scalar_analysis,*pack.samplers,textures);
          project(produced.material.original_pipeline,produced.material.original_pipeline.original_vertex_shader_sha256,&produced.geometry);
          ordered.push_back(backend->StageOriginalRuntimeDraw(call,frame.sequence,ordinal,
              produced.material,produced.geometry,textures));
        } else {
          // An archive match is a fast path, not the only native geometry
          // representation. A genuine streamed surface can change shader
          // pair, layout, or image ownership while its archive hash stays
          // constant. Admission checks the existing resident generation
          // BEFORE inserting this single material. If it rejects, keep
          // that resident material intact and independently prove the
          // actual current Draw using the existing transient producer.
          if(archived) {
            try {
              auto& produced=*archived;
              project(produced.material.original_pipeline,produced.draw.vertex_source_sha256,nullptr);
              backend->AdoptVerifiedOriginalMaterialPasses({&produced.material,1},textures);
              ordered.push_back(std::move(produced.draw));
              continue;
            } catch(const std::invalid_argument&) {
              // No draw or Present has occurred. Do not suppress allocation
              // failures or relax the transient source/texture/PSO proof.
              archived.reset();
            }
          }
          auto produced=gpu::live::ProduceOriginalRuntimeMaterial(call,frame.sequence,ordinal,
              *pack.shaders,*pack.effects,*pack.virtual_ids,*pack.samplers,contract.format,textures,&scalar_analysis);
          project(produced.material.original_pipeline,produced.material.original_pipeline.original_vertex_shader_sha256,&produced.geometry);
          ordered.push_back(backend->StageOriginalRuntimeDraw(call,frame.sequence,ordinal,
              produced.material,produced.geometry,textures));
        }
      }
    }
    if(failure)*failure={};
    return ordered;
  }
};
// Upload and publish on the same context on which the mesh was requested.
void AdvanceOriginalMeshUploads(world::NativeWorldStream& stream,
                                gpu::DiligentEorDirectBackend& backend) {
  if(!stream.UsesGpuBackend(backend.OriginalModelUploader()))
    throw std::logic_error("Original mesh stream belongs to a different GPU");
  stream.TickAndPublishSourceVerifiedModels(4u,std::chrono::milliseconds(2),
      [&](const auto& resident) {
    if(!resident->original_resource_hash ||
       resident->original_identity.platform!=model::Platform::Xbox360)
      throw std::logic_error("Invalid original resident world model");
    const model::UploadedOriginalModel* mesh=resident.get();
    backend.AdoptVerifiedResidentWorldMeshes({&mesh,1});
  });
}

void RecordObservedOriginalAotPairDemand(const Frame& snapshot) noexcept;
bool AdoptNewPrivateOriginalSpirvIfSafe(uint64_t sequence,
    Diligent::IDeviceContext* context) noexcept;

#ifdef _WIN32
class ExclusiveEorSession : public std::enable_shared_from_this<ExclusiveEorSession> {
 public:
  std::unique_ptr<gpu::EorWin32VulkanHost> host;
  std::shared_ptr<AutomaticEorResources> resources;
  std::unique_ptr<AutomaticEorOwner> owner;
  std::filesystem::path game_data_root;
  std::function<bool(std::function<void()>)> post;
  bool queued=false,draining=false,pending=false,retired=false; // guarded by g_mutex

  void RetireLocked() noexcept {
    retired=true;pending=false;
#if defined(HULK_EOR_ONLY)
    StopCompletionTimerLocked();
#endif
  }

  void NotifyLocked() noexcept {
    // Coalesce source frames arriving during GPU execution. A window
    // callback nested by the driver must never run a second Present on
    // the same exclusive context or mutate its live target owner.
    if(retired)return;
    if(draining){pending=true;return;}
    if(queued)return;
    try {
      queued=true;
      if(!post([weak=weak_from_this()] {if(auto self=weak.lock())self->Drain();}))
        queued=false;
    } catch (...) {queued=false;}
  }
 private:
#if defined(HULK_EOR_ONLY)
  gpu::NativePrefixPrefetchBudget prefix_prefetch_;
  bool prefix_bootstrap_attempted_=false;
  gpu::LivePrefixSource<Frame,CapturedNativePrefix,FrameCapture::kMaxCommands,
      FrameCapture::kMaxDraws> live_source_;
  std::optional<CapturedNativePrefixQueue::Entry> deferred_live_chunk_;
  std::vector<gpu::NativeSegmentBoundary> live_marks_;
  gpu::LiveCheckpointContinuity live_checkpoint_continuity_;
  size_t live_sent_marks_=0;
  uint64_t live_attempted_through_=0,live_skip_through_=0;
  size_t live_pre_present_submissions_=0,live_pre_present_draws_=0;
  uint32_t live_perspective_=0,live_archive_models_=0;
  bool live_fatal_=false;
  bool retry_live_prefix_=false; // owner thread; re-arm only after older Present
  // Timers are installed by Drain on the existing Vulkan/UI owner,
  // never from the source producer or a GPU/guest callback thread.
  // Protected by g_mutex; one timer per session, no extra render owner.
  UINT_PTR completion_timer_=0;
  DWORD completion_timer_thread_=0;
  static void CALLBACK CompletionTimerProc(HWND,UINT,UINT_PTR,DWORD) noexcept;
  void StopCompletionTimerLocked() noexcept {
    const auto timer=std::exchange(completion_timer_,UINT_PTR{0});
    const auto thread=std::exchange(completion_timer_thread_,DWORD{0});
    if(timer && thread==GetCurrentThreadId())KillTimer(nullptr,timer);
    // A stop from another thread cannot kill a thread timer. The next
    // callback notices the retired/mismatched session and cancels itself.
  }
  void UpdateCompletionTimerLocked() noexcept {
    if(retired || live_fatal_ || !LiveFifoEnabled() ||
       !owner || !owner->native_executor ||
       !owner->native_executor->HasPendingSourceCompletion()) {
      StopCompletionTimerLocked();return;
    }
    if(completion_timer_)return;
    completion_timer_=SetTimer(nullptr,0,10u,&CompletionTimerProc);
    if(completion_timer_)completion_timer_thread_=GetCurrentThreadId();
  }
  static bool LiveFifoEnabled() noexcept {
    static const bool enabled=[] {
      const char* mode=std::getenv("HULK_EOR_LIVE_FIFO");
      return mode && std::strcmp(mode,"1")==0;
    }();
    return enabled;
  }
  uint64_t ActiveLiveFrame() const noexcept {
    return owner && owner->native_executor?owner->native_executor->LiveFrame():0;
  }
  void ResetLiveSource() noexcept {
    live_source_.Reset();live_marks_.clear();live_sent_marks_=0;
    live_checkpoint_continuity_.Reset();
    retry_live_prefix_=false;
    live_pre_present_submissions_=live_pre_present_draws_=0;
    live_perspective_=live_archive_models_=0;
  }
  void RejectLiveOwner(uint64_t sequence,const char* reason,bool touched) noexcept {
    // A partially submitted source epoch must NEVER be replayed as a
    // second complete frame. Preserve resources if device recovery fails.
    if(touched || ActiveLiveFrame())live_skip_through_=(std::max)(live_skip_through_,sequence);
    live_attempted_through_=(std::max)(live_attempted_through_,sequence);
    ReportRejected(sequence,reason);
    if(owner && owner->native_executor) {
      auto& executor=*owner->native_executor;
      if(!executor.AbortLive() || executor.CompletionFailed()) {
        live_fatal_=true;return;
      }
      owner->backend->DiscardUnsubmittedOriginalFontDraws(sequence);
    }
    owner.reset();
    ResetLiveSource();
  }
  void SignalLiveMarks() noexcept {
    const auto sequence=ActiveLiveFrame();
    if(!sequence || live_source_.Sequence()!=sequence ||
       !live_checkpoint_continuity_.CanSignal() ||
       live_sent_marks_>=live_marks_.size())return;
    // No new early signals after the producer closed or invalidated
    // this transport. Earlier submitted GPU work remains owned; FinishLive
    // uses the full authenticated timeline to supply the remaining marks.
    // The lock is never held across the GPU submission itself.
    try {
      std::lock_guard lock(g_mutex);
      if(retired || !g_native_prefixes.Active(sequence)) {
        live_checkpoint_continuity_.Block();return;
      }
    } catch(...) {live_checkpoint_continuity_.Block();return;}
    auto& executor=*owner->native_executor;
    size_t end=live_sent_marks_;
    while(end<live_marks_.size() &&
          live_marks_[end].prefix<=executor.LiveRecordedCommands())++end;
    if(end==live_sent_marks_)return;
    if(executor.SubmitLiveCheckpoints(sequence,
        std::span<const gpu::NativeSegmentBoundary>(live_marks_).subspan(live_sent_marks_,end-live_sent_marks_)))
      live_sent_marks_=end;
    else if(!executor.LiveFrame())
      RejectLiveOwner(sequence,"live native checkpoint submission failed",true);
  }
  bool AppendLiveSource(const Frame& source,uint32_t front=0) noexcept {
    const auto sequence=source.sequence;
    const bool continuation=ActiveLiveFrame()==sequence;
    if(live_fatal_ || !sequence || sequence<=live_skip_through_ ||
       (!continuation && (ActiveLiveFrame() || sequence<=live_attempted_through_ || front)))return false;
    bool owns_attempt=continuation;
    try {
      if(!host || !host->Device() || !host->Context() || !host->SwapChain() ||
         !ValidateOriginalOpenCommandTimeline(source) ||
         std::find_if_not(source.calls.begin(),source.calls.end(),HasRequiredReplaySnapshot)!=source.calls.end())
        return false;
      std::optional<OfflineShaderPack> current;
      {
        std::lock_guard lock(g_mutex);
        if(retired)return false;
        current=g_offline_shader_pack;
      }
      const auto* pack=continuation?&owner->pack:(current?&*current:nullptr);
      if(!pack || !pack->shaders || !pack->effects || !pack->reflection ||
         !pack->samplers || !pack->virtual_ids)return false;
      if(continuation) {
        if(!owner->SameWorkerHandles()) {
          RejectLiveOwner(sequence,"live native device changed",true);return false;
        }
        if(source.commands.size()==owner->native_executor->LiveRecordedCommands())
          return source.calls.size()==owner->native_executor->LiveRecordedDraws();
      } else if(!host->ResizeToClient())return false;
      const auto& swap=host->SwapChain()->GetDesc();
      const native::Size physical{swap.Width,swap.Height};
      const auto plan=OriginalOpenTargetContract(source,physical,*pack,front,
          continuation?owner->contract.output.samples:0u);
      // An undecidable Resolve or an as-yet-uninitialized graph can become
      // admissible when the next authentic source delta arrives.
      if(!plan)return false;
      size_t first=0;
      if(!continuation) {
        live_attempted_through_=sequence;
        const auto update=gpu::SelectNativeResourceUpdate(bool(resources),
            resources && resources->MatchesArchiveDevice(host->Device(),game_data_root),
            resources && resources->MatchesShaderPack(*pack));
        owner.reset();
        owns_attempt=true;
        if(update==gpu::NativeResourceUpdate::Recreate) {
          resources.reset();
          resources=std::make_shared<AutomaticEorResources>(host->Device(),*pack,game_data_root);
        } else if(update==gpu::NativeResourceUpdate::ReplaceShaderPack) {
          resources->shaders.Clear();resources->pack=*pack;
        }
        owner=std::make_unique<AutomaticEorOwner>(
            OriginalFrameGpu{nullptr,host.get()},resources,plan->contract,plan->plan);
        AdvanceOriginalMeshUploads(*resources->source_models,*owner->backend);
      } else {
        first=owner->native_executor->LiveRecordedDraws();
        if(!owner->backend->ExtendLiveOpenReplay(source,plan->plan,plan->contract.format.full_color_overwrites))
          throw std::runtime_error("Live target graph extension rejected");
        owner->contract=plan->contract;
      }
      std::vector<std::shared_ptr<const model::UploadedOriginalModel>> models;
      auto draws=owner->Prepare(source,models,nullptr,first,continuation);
      uint32_t perspective=0,archive_models=0;
      const auto guest=owner->contract.output.original_guest;
      if(guest.width && guest.height) {
        const auto aspect=double(guest.width)/guest.height;
        for(const auto& item:draws) {
          if(item.original_dynamic_font_draw || !item.draw.index_count ||
             item.original_point_list || item.original_line_list || item.original_rect_list ||
             item.draw.original_vertex_only || !item.draw.guest_shader_constants)continue;
          const auto* vertex=owner->pack.shaders->Find(item.vertex_source_sha256,aot::Stage::Vertex);
          const auto* reflected=owner->pack.reflection->Find(item.vertex_source_sha256,aot::Stage::Vertex);
          if(!vertex || !reflected || !aot::IdentifyLiveScalarProjection(*vertex,*reflected,
              *item.draw.guest_shader_constants,aspect))continue;
          ++perspective;
          if(!item.original_runtime_draw && item.original_model_hash &&
             item.original_mesh_header_offset!=SIZE_MAX)++archive_models;
        }
      }
      bool cancelled=false;
      {
        std::lock_guard lock(g_mutex);cancelled=retired;
      }
      if(cancelled)throw std::runtime_error("Live native session retired");
      std::vector<std::shared_ptr<const void>> retained(models.begin(),models.end());
      const auto result=owner->native_executor->AppendLivePrefix(
          owner->contract.output,draws,source,std::move(retained));
      if(result!=gpu::NativePrefixSubmission::Recorded) {
        RejectLiveOwner(sequence,owner->native_executor->LastFailure(),
            continuation || result==gpu::NativePrefixSubmission::FailedAfterGpu);
        return false;
      }
      live_perspective_+=perspective;live_archive_models_+=archive_models;
      {
        std::lock_guard lock(g_mutex);
        if(g_collector.NextFrameSequence()==sequence && !g_collector.HasRecordedPresent()) {
          ++live_pre_present_submissions_;live_pre_present_draws_+=draws.size();
        }
      }
      SignalLiveMarks();
      return ActiveLiveFrame()==sequence;
    } catch(const std::exception& e) {
      if(owns_attempt)RejectLiveOwner(sequence,e.what(),continuation);
      return false;
    } catch(...) {
      if(owns_attempt)RejectLiveOwner(sequence,"live source staging exception",continuation);
      return false;
    }
  }
  // Return true only for an appended data delta. The owner Drain groups
  // consecutive already-available deltas; checkpoints still run in order.
  bool ConsumeLiveChunk(CapturedNativePrefixQueue::Entry& chunk) noexcept {
    if(!LiveFifoEnabled() || live_fatal_ || chunk.range.frame<=live_skip_through_)return false;
    const auto sequence=chunk.range.frame;
    const auto epoch=gpu::SelectLiveChunkEpoch(sequence,live_source_.Sequence(),
        ActiveLiveFrame(),bool(chunk.checkpoint));
    if(epoch==gpu::LiveChunkEpoch::Ignore)return false;
    if(epoch==gpu::LiveChunkEpoch::Begin)ResetLiveSource();
    if(chunk.checkpoint) {
      if(live_source_.Sequence()!=sequence || !live_checkpoint_continuity_.CanSignal() ||
         !chunk.CheckpointCount())return false;
      const auto* assembled=live_source_.Source();
      if(!assembled || assembled->commands.empty()) {
        live_checkpoint_continuity_.Block();return false;
      }
      const auto first_mark=live_marks_.size();
      try {
        for(std::size_t i=0;i<chunk.CheckpointCount();++i) {
          const auto& mark=chunk.CheckpointAt(i);
          if(!live_checkpoint_continuity_.CanSignal() ||
             !live_checkpoint_continuity_.Accept(
                assembled->commands.size(),mark.prefix,mark.device,
                assembled->commands.front().gpr[0],live_marks_.size(),
                gpu::NativeSegmentCompletion::Capacity,true)) {
            live_marks_.resize(first_mark);
            live_checkpoint_continuity_.Block();return false;
          }
          live_marks_.push_back(mark);
          if(!gpu::ValidNativeSegmentBoundaries(live_marks_,assembled->commands.size(),mark.device)) {
            live_marks_.resize(first_mark);
            live_checkpoint_continuity_.Block();return false;
          }
        }
        SignalLiveMarks();
      } catch(...) {
        live_marks_.resize(first_mark);
        live_checkpoint_continuity_.Block();
      }
      return false;
    }
    if(!live_source_.Append(chunk.range,std::move(chunk.payload))) {
      if(ActiveLiveFrame()==sequence)RejectLiveOwner(sequence,"live FIFO delta discontinuity",true);
      return false;
    }
    return true;
  }
  void TryAdmitLiveSource() noexcept {
    retry_live_prefix_=false;
    if(!LiveFifoEnabled() || live_fatal_)return;
    const auto* source=live_source_.Source();
    if(!source || source->commands.back().kind==CommandKind::Present)return;
    const auto sequence=source->sequence;
    auto decision=gpu::LivePrefixStart::Ignore;
    std::shared_ptr<const Frame> rejected_before_prefix;
    try {
      std::lock_guard lock(g_mutex);
      const auto active=ActiveLiveFrame();
      // Discard an older rejected epoch under the same lock as admission.
      if(!retired && !active)
        if(const auto latest=g_frames_for_native.Peek();latest && latest->sequence<sequence)
          rejected_before_prefix=g_frames_for_native.ClaimRejectedIfSequence(latest->sequence);
      const auto latest=g_frames_for_native.Peek();
      decision=gpu::SelectLivePrefixStart(sequence,active,g_collector.NextFrameSequence(),
          latest?latest->sequence:0u,retired,g_collector.HasRecordedPresent(),
          g_native_prefixes.Active(sequence));
    } catch(...) {return;}
    if(rejected_before_prefix)
      ReportRejected(rejected_before_prefix->sequence,"dropped original commands");
    if(decision==gpu::LivePrefixStart::RetryAfterPresent) {
      // FinishDrain must re-arm even if the producer now waits and sends
      // no additional chunk or checkpoint. The assembled prefix owns its
      // original bytes; no duplicate append is necessary.
      retry_live_prefix_=true;
    } else if(decision==gpu::LivePrefixStart::Record)AppendLiveSource(*source);
  }
  void FinishLiveSource(const std::shared_ptr<const Frame>& source) noexcept {
    const auto sequence=source->sequence;
    try {
      if(!live_source_.Extends(*source) || !ValidateOriginalCommandTimeline(*source) ||
         NormalizeOriginalSurfaceEpochsWithProof(source,[&](const Frame& frame) {
           return ProveOriginalFullColorOverwrites(frame,owner->pack);
         },gpu::OriginalFullColorOverwriteState)!=source)
        throw std::runtime_error("Live source final epoch or surface identity changed");
      const auto physical=owner->contract.output.backbuffer;
      const auto closed=OriginalTargetContract(*source,physical,owner->pack,
          nullptr,nullptr,owner->presented_target_content.Get());
      if(!closed)throw std::runtime_error("Live terminal graph not independently proven");
      const auto front=source->commands.back().gpr[1];
      const auto terminal=std::find_if(source->commands.begin(),source->commands.end(),
          [front](const auto& c){return c.kind==CommandKind::Resolve && c.gpr[3]==front;});
      const auto count=static_cast<size_t>(terminal-source->commands.begin());
      const auto recorded=owner->native_executor->LiveRecordedCommands();
      if(terminal==source->commands.end() || count<recorded)
        throw std::runtime_error("Live terminal Resolve overlaps recorded commands");
      if(count>recorded) {
        Frame prefix=*source;
        prefix.commands.resize(count);
        if(!AppendLiveSource(prefix,front)) {
          if(ActiveLiveFrame())RejectLiveOwner(sequence,"live final prefix admission failed",true);
          return;
        }
      }
      if(host->BeginCloudFrameEvidence(sequence))
        host->SetCloudFrameEvidence(live_perspective_,live_archive_models_);
      const auto result=owner->native_executor->FinishLive(*source,closed->format.full_color_overwrites);
      if(result!=gpu::NativeFrameSubmission::Submitted) {
        owner->RecordPresentedTargetContent(false);
        RejectLiveOwner(sequence,owner->native_executor->LastFailure(),true);return;
      }
      owner->contract=*closed;
      owner->RecordPresentedTargetContent(true);
      live_skip_through_=(std::max)(live_skip_through_,sequence);
      last_rejection_.clear();
      {
        std::lock_guard lock(g_mutex);
        if(!retired)hulk::GameWindowPublishNativeViewport(physical.width,physical.height,
            closed->output.original_guest.width,closed->output.original_guest.height);
      }
      try {
        if(!presented_ || sequence%120u==0u)
          REXLOG_INFO("[HULK/EOR-LIVE-FIFO] frame={} commands={} draws={} pre_present_submissions={} pre_present_draws={} presented=true",
              sequence,source->commands.size(),source->calls.size(),
              live_pre_present_submissions_,live_pre_present_draws_);
      } catch(...) {}
      presented_=true;
      ResetLiveSource();
    } catch(const std::exception& e) {RejectLiveOwner(sequence,e.what(),true);}
      catch(...) {RejectLiveOwner(sequence,"live source finalization exception",true);}
  }

  // Use the immutable source shader identities in a received prefix to
  // create available native modules before the complete frame arrives.
  // Never derive pipeline state or admit a Draw from this speculative work.
  void PrewarmNativePrefixShaders(uint64_t sequence,uint32_t first,
      std::span<const RawDraw> calls,size_t& remaining) noexcept {
    try {
      if(!remaining || !resources || !host || !host->Device() ||
         !resources->MatchesArchiveDevice(host->Device(),game_data_root) ||
         !prefix_prefetch_.Begin(sequence))return;
      const auto& pack=resources->pack;
      if(!pack.shaders || !pack.effects || !pack.virtual_ids)return;
      const auto warm=[&](const aot::Digest& digest,aot::Stage stage) {
        if(!remaining || !pack.shaders->Find(digest,stage) ||
           resources->shaders.HasBaseModule(digest,stage) ||
           !prefix_prefetch_.TryShader(static_cast<uint32_t>(stage),digest))return;
        --remaining;
        try {(void)resources->shaders.GetOrCreate(*pack.shaders,digest,stage);}
        catch(...) {} // failed speculative creation remains demand-validated
      };
      for(size_t i=0;i<calls.size() && remaining && !prefix_prefetch_.ShadersFull();++i) {
        const auto ordinal=uint64_t(first)+i;
        if(ordinal>UINT32_MAX)break;
        const auto& call=calls[i];
        if(!call.observed_vs_matrices || !call.observed_live_eor_effect_pass ||
           !call.observed_live_vertex_shader_header || !call.observed_live_pixel_shader_header)continue;
        const auto& live=*call.observed_vs_matrices;
        const auto& effect=*call.observed_live_eor_effect_pass;
        const auto vs=aot::ResolveOriginalLiveXdkShaderSource(*pack.virtual_ids,
            *call.observed_live_vertex_shader_header,live.original_vs_guest_object,
            aot::Stage::Vertex,sequence,static_cast<uint32_t>(ordinal));
        const auto ps=aot::ResolveOriginalLiveXdkShaderSource(*pack.virtual_ids,
            *call.observed_live_pixel_shader_header,live.original_ps_guest_object,
            aot::Stage::Pixel,sequence,static_cast<uint32_t>(ordinal));
        if(!vs || !ps || !pack.effects->HasPair(effect.effect_hash,effect.pass_index,*vs,*ps))continue;
        warm(*vs,aot::Stage::Vertex);
        warm(*ps,aot::Stage::Pixel);
      }
    } catch(...) {}
  }
  // Immutable archive hints use the same provenance prerequisites as the
  // existing mixed-worker prefetch. They are NOT a replacement for the
  // full-frame target, live geometry, or material admission.
  void PrefetchNativePrefix(uint64_t sequence,std::span<const RawDraw> calls) noexcept {
    try {
      if(!prefix_prefetch_.Begin(sequence) || !host || !host->Device())return;
      std::vector<uint32_t> requests;
      for(const auto& call:calls) {
        if(prefix_prefetch_.Full())break;
        const auto& shader=call.original_engine_shader_method;
        if(!shader || !shader->original_shader_method_vtable_verified ||
           !shader->original_pass_vs_ps_xdk_binding_verified ||
           !shader->original_pass_sampler_slots_verified ||
           !shader->original_pass_live_texture_objects_present ||
           !call.observed_live_eor_effect_pass ||
           !call.observed_live_vertex_shader_header ||
           !call.observed_live_pixel_shader_header ||
           !call.observed_live_pixel_shader_header->pixel_sampling ||
           !call.observed_vs_matrices)continue;
        const auto archive=SelectOriginalSampledArchiveKeys(call.original_pixel_texture_keys,
            call.observed_live_pixel_shader_header->pixel_sampling->sampled_slots);
        if(!archive)continue;
        if(!resources) {
          // Bootstrap immutable archive resources at most once from a
          // validated source delta, not a fabricated target contract.
          // Failure leaves the existing complete-frame retry path intact.
          if(prefix_bootstrap_attempted_ || owner)return;
          std::optional<OfflineShaderPack> current;
          {
            std::lock_guard lock(g_mutex);
            if(retired)return;
            current=g_offline_shader_pack;
          }
          if(!current || !current->shaders || !current->effects ||
             !current->reflection || !current->samplers || !current->virtual_ids)return;
          prefix_bootstrap_attempted_=true;
          resources=std::make_shared<AutomaticEorResources>(
              host->Device(),*current,game_data_root);
        }
        // Never retire an existing device, resource generation or target
        // owner because a speculative prefix arrived.
        if(!resources->MatchesArchiveDevice(host->Device(),game_data_root))return;
        if(!prefix_prefetch_.TryTextureSet(archive->mask,archive->keys))continue;
        const auto candidates=resources->candidates->PrefetchLiveSurfaceCandidatesPage(
            archive->keys,archive->mask,static_cast<size_t>(sequence/60u),12);
        for(const auto& surface:candidates) {
          if(prefix_prefetch_.Full())break;
          const auto hash=surface.original_model_hash;
          if(!resources->source_models->ResidentShared(hash) &&
             prefix_prefetch_.TryModel(hash))requests.push_back(hash);
        }
      }
      if(!requests.empty())resources->source_models->RequestSourceVerifiedModels(requests);
    } catch(...) {
      // Speculative I/O must not reject or authorize the actual Draw.
    }
  }
#endif
  static std::string RejectionCategory(const char* reason) {
    const std::string_view detail(reason);
    if(detail.starts_with("Unowned direct XDK texture:"))return "Unowned direct XDK texture";
    if(detail.starts_with("backend cannot replay complete original timeline:"))
      return "backend cannot replay complete original timeline";
    return std::string(detail);
  }
  void SaveRejectedFrame(const Frame& frame,const char* reason,
      const gpu::OriginalTargetFailureWitness* witness) noexcept {
    try {
      if(!qa_directory_checked_) {
        qa_directory_checked_=true;
        wchar_t value[32768]{};
        const DWORD size=GetEnvironmentVariableW(L"HULK_QA_CAPTURE_DIR",value,32768);
        if(size && size<32768 && std::filesystem::is_directory(value))qa_directory_=value;
      }
      if(qa_directory_.empty() || qa_count_>=12u)return;
      // Sample each failure category once. Keep changing resource identities
      // in the witness, not in the deduplication key.
      const auto category=RejectionCategory(reason);
      if(qa_reasons_.contains(category))return;
      const auto file=qa_directory_/("eor-rejected-"+std::to_string(frame.sequence)+".json");
      std::ofstream out(file,std::ios::binary|std::ios::trunc);
      if(!out)return;
      gpu::qa::WriteRejectedFrame(out,frame,reason,witness);
      out.close();
      if(out) {qa_reasons_.insert(category);++qa_count_;}
    } catch(...) {}
  }
  void ReportRejected(uint64_t sequence,const char* reason,const Frame* source=nullptr,
      const gpu::OriginalTargetFailureWitness* witness=nullptr) noexcept {
    if(source)SaveRejectedFrame(*source,reason,witness);
    try {
      // Log transitions, including late first failures; never terminate
      // the noexcept window callback because logging allocated memory.
      const auto category=RejectionCategory(reason);
      if(last_rejection_!=category || sequence<=5 || sequence%120==0) {
        REXLOG_WARN("[HULK/EOR-WIN32] frame={} not presented: {}",sequence,reason);
        last_rejection_=category;
      }
    } catch (...) {}
  }
  void FinishDrain() noexcept {
    try {
      std::lock_guard lock(g_mutex);
      draining=false;
      bool more=std::exchange(pending,false);
#if defined(HULK_EOR_ONLY)
      // A bounded Drain may leave entries accepted during this pass.
      // Re-arm even without another source Draw or ticket notification.
      more=more || !g_native_prefixes.Empty() || bool(deferred_live_chunk_) || retry_live_prefix_;
      UpdateCompletionTimerLocked();
#endif
      if(more && !retired)NotifyLocked();
    } catch (...) {}
  }
  void Drain() noexcept {
    struct Guard {
      ExclusiveEorSession& self;
      bool active=false;
      ~Guard() noexcept {if(active)self.FinishDrain();}
    } guard{*this};
    std::shared_ptr<const Frame> frame;
    try {
      std::lock_guard lock(g_mutex);
      queued=false;
      if(retired)return;
      if(draining){pending=true;return;}
      draining=true;
      guard.active=true;
      // Prefix tasks can arrive well before the original Present.
    } catch (...) {return;}
#if defined(HULK_EOR_ONLY)
    // A rejected completed frame is not an available Present. Remove
    // it BEFORE draining the next epoch's prefix: otherwise Peek() stays
    // nonempty, suppresses live admission and can strand the next frame
    // before its first fence/Present. Keep the rejected immutable witness
    // long enough to abort a partially submitted older native scene.
    std::shared_ptr<const Frame> rejected;
    try {
      std::lock_guard lock(g_mutex);
      if(const auto latest=g_frames_for_native.Peek())
        rejected=g_frames_for_native.ClaimRejectedIfSequence(latest->sequence);
    } catch(...) {return;}
    if(rejected) {
      const auto active=ActiveLiveFrame();
      if(active && active<=rejected->sequence)
        RejectLiveOwner(active,"live source dropped original commands",true);
      ReportRejected(rejected->sequence,"dropped original commands");
    }
    // A game thread can be waiting on a pre-Present fence without
    // publishing another Draw. A timer-driven Drain observes the real
    // host completion even when both source mailboxes are empty.
    // RetireCompleted has no guest memory/IRQ side effects.
    if(LiveFifoEnabled() && owner && owner->native_executor &&
       owner->native_executor->HasPendingSourceCompletion())
      owner->native_executor->RetireCompleted();
    // A saturated native ledger may have postponed an already recorded
    // checkpoint. The source can now be blocked waiting for that label.
    // Retry after the real fence observation, even with no new Draw,
    // checkpoint or Present. SignalLiveMarks advances only on success.
    if(LiveFifoEnabled() && ActiveLiveFrame())SignalLiveMarks();
    // Retry a prefix postponed by a valid older Present, before taking
    // further deltas. A stale/sealed epoch is not retried.
    if(retry_live_prefix_)TryAdmitLiveSource();
    bool received_draw_prefix=false;
    gpu::LivePrefixAdmissionBatch admission;
    const auto admit=[&]() noexcept {
      if(admission.Take())TryAdmitLiveSource();
    };
    size_t shader_attempts=2; // bound driver waits per owner-thread Drain
    // A bounded FIFO drain on the existing exclusive native owner thread.
    // Shader demand and immutable model I/O can start before Present.
    // Do not hold the capture mutex while authenticating or writing hints.
    for(size_t i=0;i<128u;++i) {
      std::optional<CapturedNativePrefixQueue::Entry> chunk;
      try {
        std::lock_guard lock(g_mutex);
        if(retired)return;
        if(deferred_live_chunk_) {chunk=std::move(deferred_live_chunk_);deferred_live_chunk_.reset();}
        else chunk=g_native_prefixes.Take();
      } catch(...) {return;}
      if(!chunk)break;
      // Flush the assembled source BEFORE crossing a checkpoint/epoch
      // or the bounded batch. Admission may create a live owner, so
      // recheck the deferred newer-frame rule after it.
      if(admission.Before(chunk->range.frame,bool(chunk->checkpoint)))admit();
      if(ActiveLiveFrame() && chunk->range.frame>ActiveLiveFrame()) {
        deferred_live_chunk_=std::move(chunk);break;
      }
      if(chunk->checkpoint) {
        // Several exact source tickets at the same command prefix share one
        // transport entry, but retain their complete FIFO chronology. Every
        // label is still independently admitted by LiveCheckpointContinuity.
        bool checkpoint_entry=chunk->range.frame && !chunk->range.command_count &&
            !chunk->range.draw_count && chunk->payload.commands.empty() &&
            chunk->payload.calls.empty() && chunk->CheckpointCount()!=0u;
        for(std::size_t n=0;checkpoint_entry && n<chunk->CheckpointCount();++n) {
          const auto& mark=chunk->CheckpointAt(n);
          checkpoint_entry=mark.device && mark.prefix &&
              mark.prefix==chunk->range.command_begin;
        }
        if(checkpoint_entry) {
          try {
            if(chunk->range.frame<=10u || chunk->range.frame%120u==0u)
              for(std::size_t n=0;n<chunk->CheckpointCount();++n) {
                const auto& mark=chunk->CheckpointAt(n);
                REXLOG_INFO("[HULK/EOR-NATIVE-TICKET] frame={} device={:08X} ticket={:08X} command_prefix={} batch_index={} batch_count={} source_received=true gpu_completed=false",
                    chunk->range.frame,mark.device,mark.ticket,mark.prefix,n,
                    chunk->CheckpointCount());
              }
          } catch(...) {}
          ConsumeLiveChunk(*chunk);
        } else if(LiveFifoEnabled() && live_source_.Sequence()==chunk->range.frame) {
          live_checkpoint_continuity_.Block();
        }
        continue;
      }
      if(ValidateCapturedNativePrefix(chunk->range,chunk->payload)) {
        RecordObservedOriginalAotPairDemand(chunk->range.frame,chunk->payload.calls,
            chunk->range.draw_begin);
        if(!chunk->payload.calls.empty()) {
          received_draw_prefix=true;
          // Prefer a completed frame to speculative archive I/O as well
          // as Vulkan compilation. Never hold the capture lock in either.
          bool waiting_for_present=false;
          try {
            std::lock_guard lock(g_mutex);
            waiting_for_present=!retired && !g_frames_for_native.Peek();
          } catch(...) {waiting_for_present=false;}
          if(waiting_for_present && !ActiveLiveFrame() && !live_fatal_) {
            PrefetchNativePrefix(chunk->range.frame,chunk->payload.calls);
            PrewarmNativePrefixShaders(chunk->range.frame,chunk->range.draw_begin,
                chunk->payload.calls,shader_attempts);
          }
        }
        if(ConsumeLiveChunk(*chunk) && !admission.Append(chunk->range.frame))
          RejectLiveOwner(chunk->range.frame,"live FIFO batch ownership mismatch",bool(ActiveLiveFrame()));
      } else {
        // Do not execute an older buffered prefix of a contradicted epoch
        // after a bad delta. Previously recorded GPU work still aborts.
        if(admission.Frame()==chunk->range.frame) {
          (void)admission.Take();live_source_.Reject();
        }
        if(ActiveLiveFrame()==chunk->range.frame && ActiveLiveFrame())
          RejectLiveOwner(chunk->range.frame,"invalid live FIFO payload",true);
      }
    }
    // The producer may be blocked before publishing another chunk.
    // Never wait for more deltas or Present to admit the current batch.
    admit();
#endif
    try {
      std::lock_guard lock(g_mutex);
      if(retired)return;
      const auto latest=g_frames_for_native.Peek();
      if(latest) {
        if(latest->dropped || latest->dropped_commands) {
          // A dropped Present may have arrived while draining prefixes.
          // Claim it for diagnostics only, not as a native Draw authority.
          frame=g_frames_for_native.ClaimRejectedIfSequence(latest->sequence);
        } else {
          frame=g_frames_for_native.ClaimLatestIndependentIfSequence(latest->sequence);
          if(!frame)ReportRejected(latest->sequence,"source frame not independently claimable");
        }
      }
    } catch (...) {return;}
#if defined(HULK_EOR_ONLY)
    if(live_fatal_)return;
    if(const auto active=ActiveLiveFrame()) {
      if(frame && frame->sequence==active) {FinishLiveSource(frame);return;}
      if((frame && frame->sequence>active) || (!frame && deferred_live_chunk_))
        RejectLiveOwner(active,"live source Present superseded",true);
      else return;
    }
    if(live_fatal_ || (frame && frame->sequence<=live_skip_through_))return;
#endif
    if(frame && (frame->dropped || frame->dropped_commands)) {
      ReportRejected(frame->sequence,"dropped original commands");return;
    }
    if(!frame) {
#if defined(HULK_EOR_ONLY)
      // Upload only on this existing GPU owner thread, with the same
      // persistent uploader used by the complete-frame route. No Draw,
      // Resolve, ticket signal or physical Present is issued here.
      if(received_draw_prefix && owner && resources && owner->resources==resources &&
         owner->backend && host && resources->MatchesArchiveDevice(host->Device(),game_data_root)) {
        try {
          AdvanceOriginalMeshUploads(*resources->source_models,*owner->backend);
          bool still_idle=false;
          {
            std::lock_guard lock(g_mutex);
            still_idle=!retired && !g_frames_for_native.Peek();
          }
          // Continue resident PSO preparation even when this upload batch
          // did not publish a new mesh. Exactly one speculative attempt.
          if(still_idle)(void)owner->backend->PrewarmResidentOriginalPipelines(1);
        } catch(...) {} // existing transactional upload publication retries
      }
#endif
      return;
    }
    // Host replay timings include Vulkan driver waits, not just CPU work.
    // Each phase is measured even when admission throws or returns early.
    struct ReplayProfile {
      EorProfileClock::time_point& last_report;
      uint64_t sequence;
      size_t draw_count;
      EorProfileClock::time_point start=EorProfileClock::now(),phase_start=start;
      std::array<double,6> ms{};
      double native_wait_ms=0.0,native_segment_wait_ms=0.0;
      double native_flush_ms=0.0,native_replay_record_ms=0.0;
      uint32_t native_wait_calls=0,native_segment_wait_calls=0,native_flush_calls=0;
      unsigned phase=0;
      void Mark(unsigned next) noexcept {
        const auto now=EorProfileClock::now();
        ms[phase]+=std::chrono::duration<double,std::milli>(now-phase_start).count();
        phase_start=now;phase=next;
      }
      ~ReplayProfile() noexcept {
        try {
          const auto now=EorProfileClock::now();
          ms[phase]+=std::chrono::duration<double,std::milli>(now-phase_start).count();
          const auto total=std::chrono::duration<double,std::milli>(now-start).count();
          if(sequence<=10u || sequence%120u==0u ||
             (total>=50.0 && (last_report==EorProfileClock::time_point{} ||
                              now-last_report>=std::chrono::seconds(1)))) {
            last_report=now;
            REXLOG_INFO("[HULK/EOR-CONSUMER-TIME] frame={} draws={} total_ms={:.3f} validate_ms={:.3f} target_ms={:.3f} resources_ms={:.3f} prepare_ms={:.3f} submit_ms={:.3f} finish_ms={:.3f} native_wait_ms={:.3f} native_segment_wait_ms={:.3f} native_flush_ms={:.3f} native_replay_record_ms={:.3f} native_wait_calls={} native_segment_wait_calls={} native_flush_calls={} last_phase={}",
                sequence,draw_count,total,ms[0],ms[1],ms[2],ms[3],ms[4],ms[5],
                native_wait_ms,native_segment_wait_ms,native_flush_ms,native_replay_record_ms,
                native_wait_calls,native_segment_wait_calls,native_flush_calls,phase);
          }
        } catch(...) {}
      }
    } profile{last_replay_profile_report_,frame->sequence,frame->calls.size()};
    bool staged=false;
    gpu::OriginalTargetFailureWitness preparation_failure;
    try {
      // Retire GPU-pinned transient glyphs and models even when this
      // source frame is rejected before target planning or Submit.
      // The independent UI-thread host owns this fence and its backend.
      if(owner && owner->native_executor)owner->native_executor->RetireCompleted();
      if(!host || !host->Device() || !host->Context() || !host->SwapChain()) {
        ReportRejected(frame->sequence,"native host device unavailable");
        return;
      }
      RecordObservedOriginalAotPairDemand(*frame);
      AdoptNewPrivateOriginalSpirvIfSafe(frame->sequence,host->Context());
      std::optional<OfflineShaderPack> current;
      {
        std::lock_guard lock(g_mutex);
        current=g_offline_shader_pack;
      }
      if(!current || !current->shaders || !current->effects ||
         !current->reflection || !current->samplers || !current->virtual_ids) {
        ReportRejected(frame->sequence,"verified shader bank or metadata unavailable");
        return;
      }
      // A real Clear-only frame can define the loading/fade image. The
      // target graph and the dedicated preflight must prove its Resolve.
      const auto missing=std::find_if_not(frame->calls.begin(),frame->calls.end(),HasRequiredReplaySnapshot);
      if(missing!=frame->calls.end()) {
        const auto ordinal=static_cast<size_t>(missing-frame->calls.begin());
        const auto reason="incomplete XDK Draw snapshot at ordinal "+std::to_string(ordinal)+
            " of "+std::to_string(frame->calls.size())+" kind="+
            std::to_string(static_cast<unsigned>(missing->kind))+
            (missing->inline_capture_failure?
                std::string(" inline=")+missing->inline_capture_failure:std::string{});
        ReportRejected(frame->sequence,reason.c_str(),frame.get());
        return;
      }
      if(!ValidateOriginalCommandTimeline(*frame)) {
        ReportRejected(frame->sequence,frame->calls.empty() ?
            "no original XDK Draw calls or complete Clear-only timeline" :
            "incomplete original XDK command timeline",frame.get());
        return;
      }
      if(!host->Device() || !host->Context() || !host->SwapChain()) {
        ReportRejected(frame->sequence,"native host device unavailable");
        return;
      }
      if(!host->ResizeToClient()) {
        ReportRejected(frame->sequence,"host swapchain resize unavailable");
        return;
      }
      const auto& swap=host->SwapChain()->GetDesc();
      const native::Size physical{swap.Width,swap.Height};
      // Validate target ownership and live projection before loading any
      // archive catalogue or replacing the current GPU resource generation.
      // A rejected new frame must not retire an otherwise usable owner.
      profile.Mark(1);
      const char* target_rejection=nullptr;
      gpu::OriginalTargetFailureWitness target_witness;
      // Normalize only the native replay copy, after original Draw
      // identity validation and before ALL graph/material/PSO consumers.
      // Keep the original capture intact for the source shader census.
      const auto replay_frame=NormalizeOriginalSurfaceEpochsWithProof(frame,[&](const Frame& source) {
        return ProveOriginalFullColorOverwrites(source,*current);
      },gpu::OriginalFullColorOverwriteState);
      if(!replay_frame) {
        ReportRejected(frame->sequence,"original surface epoch rebind not proven",frame.get());
        return;
      }
      frame=replay_frame;
      const auto update=gpu::SelectNativeResourceUpdate(bool(resources),
          resources && resources->MatchesArchiveDevice(host->Device(),game_data_root),
          resources && resources->MatchesShaderPack(*current));
      const auto* previous_content=(update==gpu::NativeResourceUpdate::Reuse && owner) ?
          owner->presented_target_content.Get():nullptr;
      auto contract=OriginalTargetContract(*frame,physical,*current,
          &target_rejection,&target_witness,previous_content);
      if(!contract) {
        const auto detail=std::string("original target contract incomplete: ")+
            (target_rejection?target_rejection:"unknown");
        // Retail logs must identify the failed original Draw even when
        // private cloud witness capture is disabled. No source bytes.
        if(target_witness.draw<frame->calls.size() &&
           (last_rejection_!=detail || frame->sequence%120==0)) {
          const auto& failed=frame->calls[target_witness.draw];
          const auto& effect=failed.observed_live_eor_effect_pass;
          const auto* live=failed.observed_vs_matrices?&*failed.observed_vs_matrices:nullptr;
          REXLOG_WARN("[HULK/EOR-TARGET-DETAIL] frame={} draw={}/{} phase={} output={}x{} source={}x{} kind={} effect={:08X} pass={} vs={:08X} ps={:08X} rt0={:08X}",
              frame->sequence,target_witness.draw,frame->calls.size(),target_witness.phase,
              physical.width,physical.height,
              live && live->original_color_extent?live->original_color_extent->width:0u,
              live && live->original_color_extent?live->original_color_extent->height:0u,
              static_cast<unsigned>(failed.kind),effect?effect->effect_hash:0u,
              effect?effect->pass_index:0u,live?live->original_vs_guest_object:0u,
              live?live->original_ps_guest_object:0u,target_witness.rt0);
          // Keep the exact admission predicates in the ordinary owner
          // log. Neither guest matrices nor shader bytecode are exported.
          if(const auto& t=target_witness.sampled_target;t.reason) {
            REXLOG_WARN("[HULK/EOR-SAMPLED-TARGET] frame={} draw={} command={} reason={} slot={} object={:08X} sampled_mask={:X} valid_mask={:X} declared={} completed={} fetch={}x{} dimension={} depth={} resolve={}x{}",
                frame->sequence,target_witness.draw,target_witness.command,t.reason,t.slot,t.object,
                t.mask,t.valid,t.declared,t.completed,t.fetch_width,t.fetch_height,t.fetch_dimension,
                t.fetch_depth,t.resolve_width,t.resolve_height);
          }
          if(target_witness.projection) {
            const auto& p=*target_witness.projection;
            for(size_t candidate=0;candidate<p.candidates.size();++candidate) {
              const auto& m=p.candidates[candidate];
              REXLOG_WARN("[HULK/EOR-PROJECTION-DETAIL] frame={} draw={} candidate={} register={}:{} reads_all={} complete={} pixel_space={} perspective={} static_clip={} unit_w_program={} unit_w_geometry={} pixel_ui={} complete_float_banks={}",
                  frame->sequence,target_witness.draw,candidate,m.index,m.count,m.reads_all,
                  m.complete,m.pixel_space,m.perspective_convention,p.static_clip,p.unit_w_program,
                  p.unit_w_geometry,p.pixel_ui,p.complete_float_banks);
            }
          }
          if(live && !live->original_rt0_guest_object) {
            const auto* fixed=failed.observed_shader_constants && failed.observed_shader_constants->fixed_graphics_state ?
                &*failed.observed_shader_constants->fixed_graphics_state:nullptr;
            const auto reg=[&](uint32_t id)->uint64_t {
              if(fixed)if(const auto v=fixed->ReadOriginalXenosRegister(id))return *v;
              return uint64_t(UINT32_MAX)+1u;
            };
            const auto slot=[&](size_t i)->uint32_t {
              return live->original_color_attachments?(*live->original_color_attachments)[i].guest_object:0u;
            };
            REXLOG_WARN("[HULK/EOR-DETACHED-TARGET] frame={} draw={} stage={} full_slots={} rt0={:08X} rt1={:08X} rt2={:08X} rt3={:08X} dsv={:08X} depth_extent={}x{} mask={:X} depth_control={:X} color_control={:X} surface_info={:X} depth_info={:X}",
                frame->sequence,target_witness.draw,static_cast<unsigned>(failed.original_pixel_stage),
                bool(live->original_color_attachments),slot(0),slot(1),slot(2),slot(3),
                live->original_depth_guest_object,
                live->original_depth_extent?live->original_depth_extent->width:0u,
                live->original_depth_extent?live->original_depth_extent->height:0u,
                reg(0x2104u),reg(0x2200u),reg(0x2202u),reg(0x2000u),reg(0x2002u));
          }
        }
        // A Resolve is not a Draw. The earlier Draw-only diagnostic
        // omitted exactly the failing operations in retail run 401.
        if(target_witness.command<frame->commands.size() &&
           (last_rejection_!=detail || frame->sequence%120==0)) {
          const auto& cmd=frame->commands[target_witness.command];
          if(cmd.kind==CommandKind::Resolve) {
            const auto* state=cmd.captured_resolve_targets.get();
            const auto* fixed=cmd.captured_resolve_fixed.get();
            const auto reg=[&](uint32_t id)->uint64_t {
              if(fixed)if(const auto value=fixed->ReadOriginalXenosRegister(id))return *value;
              return uint64_t(UINT32_MAX)+1u;
            };
            REXLOG_WARN("[HULK/EOR-RESOLVE-DETAIL] frame={} command={} phase={} selector={} lr={:08X} rt0={:08X} rt0_ready={} source_color={:08X} dsv={:08X} depth_ready={} destination={:08X} surface={:X} color_info={:X} source_rect_present={} destination_point_present={}",
                frame->sequence,target_witness.command,target_witness.phase,cmd.gpr[1],cmd.lr,
                target_witness.rt0,target_witness.color_ready,cmd.captured_resolve_color_owner,
                target_witness.depth,target_witness.depth_ready,cmd.gpr[3],reg(0x2000u),
                reg(0x2001u),bool(cmd.gpr[2]),bool(cmd.gpr[4]));
            if(state && state->original_color_extent)
              REXLOG_WARN("[HULK/EOR-RESOLVE-EXTENT] frame={} command={} rt0_extent={}x{}",
                  frame->sequence,target_witness.command,state->original_color_extent->width,
                  state->original_color_extent->height);
            if(cmd.captured_resolve)
              REXLOG_WARN("[HULK/EOR-RESOLVE-REGION] frame={} command={} rect={},{},{},{} point={},{}",
                  frame->sequence,target_witness.command,cmd.captured_resolve->source[0],
                  cmd.captured_resolve->source[1],cmd.captured_resolve->source[2],
                  cmd.captured_resolve->source[3],cmd.captured_resolve->destination[0],
                  cmd.captured_resolve->destination[1]);
            // Record the complete short writer chronology for early loading/world
            // failures in the existing owner log, bounded to four per session.
            if(detail=="original target contract incomplete: Resolve requires initialized color target" &&
               early_resolve_prefix_reports_<4u) {
              ++early_resolve_prefix_reports_;
              const size_t begin=target_witness.command<31u?0u:target_witness.command-31u;
              // Preserve the complete source writer history, not merely the
              // last 32 commands. A late Resolve can consume a surface whose
              // initialization Clear occurred much earlier in the same frame.
              // Emit only RT0 selection and ClearF events; no guest payloads.
              size_t writer_rows=0,writer_rows_dropped=0;
              for(size_t i=0;i<target_witness.command;++i) {
                const auto& event=frame->commands[i];
                const bool rt0_selection=event.kind==CommandKind::SetRenderTarget && event.gpr[1]==0u;
                if(event.kind!=CommandKind::ClearF && !rt0_selection)continue;
                if(writer_rows>=96u){++writer_rows_dropped;continue;}
                ++writer_rows;
                const auto observed=xdk::target_epochs::Observe(*frame,event);
                const auto* v=event.captured_clear_targets ?
                    event.captured_clear_targets.get() : observed.targets;
                const auto* fixed=event.captured_clear_fixed ?
                    event.captured_clear_fixed.get() : observed.fixed;
                const auto read=[&](uint32_t id)->uint64_t {
                  if(fixed)if(const auto n=fixed->ReadOriginalXenosRegister(id))return *n;
                  return uint64_t(UINT32_MAX)+1u;
                };
                const auto* clear=event.captured_clear?&*event.captured_clear:nullptr;
                const auto extent=v?v->original_color_extent:std::nullopt;
                const bool full_clear=clear && extent &&
                    xdk::IsOriginalFullTargetClear(*clear,extent->width,extent->height);
                REXLOG_WARN("[HULK/EOR-RESOLVE-WRITER] frame={} command={} kind={} lr={:08X} slot={} selected_rt0={:08X} observed_rt0={:08X} device={:08X} color_extent={}x{} clear_flags={:X} clear_has_rect={} clear_rect={},{},{},{} clear_full={} color_info={:X} color_control={:X} write_mask={:X} depth_control={:X}",
                    frame->sequence,i,static_cast<unsigned>(event.kind),event.lr,
                    event.gpr[1],rt0_selection?event.gpr[2]:0u,
                    v?v->original_rt0_guest_object:0u,
                    v?v->original_guest_device:0u,
                    extent?extent->width:0u,extent?extent->height:0u,
                    clear?clear->flags:0u,clear?clear->has_rect:false,
                    clear?clear->rect[0]:-1,clear?clear->rect[1]:-1,
                    clear?clear->rect[2]:-1,clear?clear->rect[3]:-1,
                    full_clear,read(0x2000u),read(0x2202u),read(0x2104u),read(0x2200u));
              }
              if(writer_rows_dropped)
                REXLOG_WARN("[HULK/EOR-RESOLVE-WRITER] frame={} additional_source_writer_events_omitted={}",
                    frame->sequence,writer_rows_dropped);
              for(size_t i=begin;i<=target_witness.command;++i) {
                const auto& event=frame->commands[i];
                const auto observed=xdk::target_epochs::Observe(*frame,event);
                const auto* v=observed.targets;
                const auto read=[&](uint32_t id)->uint64_t {
                  if(observed.fixed)if(const auto n=observed.fixed->ReadOriginalXenosRegister(id))return *n;
                  return uint64_t(UINT32_MAX)+1u;
                };
                REXLOG_WARN("[HULK/EOR-RESOLVE-PREFIX] frame={} command={} kind={} lr={:08X} args={:08X},{:08X},{:08X} draw={} rt0={:08X} depth={:08X} color_extent={}x{} depth_extent={}x{} clear_flags={:X} clear_rect={} surface={:X} color_info={:X} depth_info={:X} mask={:X} depth_control={:X}",
                    frame->sequence,i,static_cast<unsigned>(event.kind),event.lr,
                    event.gpr[1],event.gpr[2],event.gpr[3],event.draw_ordinal,
                    v?v->original_rt0_guest_object:0u,v?v->original_depth_guest_object:0u,
                    v && v->original_color_extent?v->original_color_extent->width:0u,
                    v && v->original_color_extent?v->original_color_extent->height:0u,
                    v && v->original_depth_extent?v->original_depth_extent->width:0u,
                    v && v->original_depth_extent?v->original_depth_extent->height:0u,
                    event.captured_clear?event.captured_clear->flags:0u,
                    event.captured_clear && event.captured_clear->has_rect,
                    read(0x2000u),read(0x2001u),read(0x2002u),read(0x2104u),read(0x2200u));
              }
            }
          }
        }
        ReportRejected(frame->sequence,detail.c_str(),frame.get(),&target_witness);
        return;
      }
      profile.Mark(2);
      if(update==gpu::NativeResourceUpdate::Recreate) {
        // Destroy the executor before its GPU and archive owners. Resources
        // allocated on a previous VkDevice cannot be reused on a replacement.
        owner.reset();
        resources.reset();
        resources=std::make_shared<AutomaticEorResources>(
            host->Device(),*current,game_data_root);
      } else if(update==gpu::NativeResourceUpdate::ReplaceShaderPack) {
        // Same device and archive: retain immutable meshes/textures only.
        owner.reset();
        resources->shaders.Clear();
        resources->pack=*current;
      }
      if(!owner || !owner->Accepts(*frame,physical,&*contract)) {
        if(owner && !owner->checked_rebuild) {
          ReportRejected(frame->sequence,"existing target owner rejected source frame");
          return;
        }
        // Retained target contents belong to the previous native scene owner.
        // If that owner must be rebuilt, the new scene starts uninitialized.
        if(owner && owner->checked_rebuild && contract->format.inherited_target_content) {
          contract=OriginalTargetContract(*frame,physical,*current,
              &target_rejection,&target_witness,nullptr);
          if(!contract) {
            ReportRejected(frame->sequence,"rebuilt scene cannot prove its initial target contents",frame.get());
            return;
          }
        }
        owner=std::make_unique<AutomaticEorOwner>(
            OriginalFrameGpu{nullptr,host.get()},resources,*contract);
      }
      if(!owner->backend->CanReplayOriginalXdkTimeline(*frame)) {
        const char* detail=owner->backend->LastOriginalTimelineFailure();
        std::string reason="backend cannot replay complete original timeline";
        if(detail && *detail) {reason+=": ";reason+=detail;}
        ReportRejected(frame->sequence,reason.c_str(),frame.get(),
            owner->backend->LastOriginalTimelineWitness());
        return;
      }
      profile.Mark(3);
      AdvanceOriginalMeshUploads(*resources->source_models,*owner->backend);
      std::vector<std::shared_ptr<const model::UploadedOriginalModel>> models;
      staged=true;
      auto draws=owner->Prepare(*frame,models,&preparation_failure);
      bool cancelled=false;
      {
        std::lock_guard lock(g_mutex);
        cancelled=retired;
      }
      // A nested window close can retire the session during preparation.
      // Release unsubmitted staging outside the capture lock.
      if(cancelled) {
        owner->backend->DiscardUnsubmittedOriginalFontDraws(frame->sequence);
        return;
      }
      // Only a sampled QA frame incurs this additional analysis. Tie
      // the actual resolved pixels to the submitted original draw epoch;
      // count archive meshes and live perspective matrices, not UI/movie
      // texture variety. These are evidence, not automatic scene labels.
      if(host->BeginCloudFrameEvidence(frame->sequence)) {
        uint32_t perspective=0,archive_models=0;
        const auto guest=owner->contract.output.original_guest;
        if(guest.width && guest.height) {
          const auto aspect=double(guest.width)/guest.height;
          for(const auto& item:draws) {
            if(item.original_dynamic_font_draw || !item.draw.index_count ||
               item.original_point_list || item.original_line_list || item.original_rect_list || item.draw.original_vertex_only ||
               !item.draw.guest_shader_constants)continue;
            const auto* vertex=current->shaders->Find(item.vertex_source_sha256,aot::Stage::Vertex);
            const auto* reflected=current->reflection->Find(item.vertex_source_sha256,aot::Stage::Vertex);
            if(!vertex || !reflected ||
               !aot::IdentifyLiveScalarProjection(*vertex,*reflected,
                   *item.draw.guest_shader_constants,aspect))continue;
            ++perspective;
            if(!item.original_runtime_draw && item.original_model_hash &&
               item.original_mesh_header_offset!=SIZE_MAX)++archive_models;
          }
        }
        host->SetCloudFrameEvidence(perspective,archive_models);
      }
      std::vector<std::shared_ptr<const void>> retained(models.begin(),models.end());
      profile.Mark(4);
      const auto result=owner->native_executor->Submit(
          owner->contract.output,draws,*frame,std::move(retained));
      owner->RecordPresentedTargetContent(result==gpu::NativeFrameSubmission::Submitted);
      const auto native_timing=owner->native_executor->LastTiming();
      profile.native_wait_ms=native_timing.gpu_wait_ms;
      profile.native_segment_wait_ms=native_timing.segment_wait_ms;
      profile.native_flush_ms=native_timing.gpu_flush_ms;
      profile.native_replay_record_ms=native_timing.replay_record_ms;
      profile.native_wait_calls=native_timing.gpu_wait_calls;
      profile.native_segment_wait_calls=native_timing.segment_wait_calls;
      profile.native_flush_calls=native_timing.gpu_flush_calls;
      profile.Mark(5);
      if(result==gpu::NativeFrameSubmission::Submitted &&
         owner->native_executor->LastUsedOpenReplay() &&
         (!presented_ || frame->sequence%120u==0u))
        REXLOG_INFO("[HULK/EOR-OPEN-REPLAY] frame={} draws={} expanded=true sealed=true presented=true source_complete=true",
            frame->sequence,draws.size());
      staged=result==gpu::NativeFrameSubmission::IncompleteSource;
      if(result!=gpu::NativeFrameSubmission::Submitted) {
        const auto* detail=owner->native_executor->LastFailure();
        ReportRejected(frame->sequence,*detail?detail:
            (staged?"incomplete original GPU source":"native GPU submission failed"),frame.get());
      } else {
        last_rejection_.clear();
        // The exclusive executor owns the actual Present. Publish the
        // full physical viewport only after success, not from a cvar or
        // a merely planned scene. A retired session must not publish.
        std::lock_guard lock(g_mutex);
        if(!retired)hulk::GameWindowPublishNativeViewport(physical.width,physical.height,
            owner->contract.output.original_guest.width,owner->contract.output.original_guest.height);
      }
      if(result==gpu::NativeFrameSubmission::Submitted && !presented_ && !draws.empty()) {
        presented_=true;
        REXLOG_INFO("[HULK/EOR-WIN32] submitted first original frame to swapchain Present: sequence={} draws={} pixels={}x{}",
                    frame->sequence,draws.size(),physical.width,physical.height);
      }
      if(result==gpu::NativeFrameSubmission::FailedAfterGpu)
        g_eor_gpu_failures.fetch_add(1,std::memory_order_relaxed);
    } catch(const std::exception& error) {
      ReportRejected(frame->sequence,error.what(),frame.get(),
          preparation_failure.draw<frame->calls.size()?&preparation_failure:nullptr);
    } catch (...) {
      ReportRejected(frame->sequence,"unknown original frame preparation exception",frame.get(),
          preparation_failure.draw<frame->calls.size()?&preparation_failure:nullptr);
    }
    if(staged && owner && owner->backend)
      owner->backend->DiscardUnsubmittedOriginalFontDraws(frame->sequence);
  }
  EorProfileClock::time_point last_replay_profile_report_{};
  bool presented_=false;
  bool qa_directory_checked_=false;
  uint32_t qa_count_=0;
  uint32_t early_resolve_prefix_reports_=0;
  std::filesystem::path qa_directory_;
  std::set<std::string> qa_reasons_;
  std::string last_rejection_;
};
// Weak ownership survives deregistration until the last executing Drain
// exits. Do not create a competing swapchain while that callback is alive.
std::weak_ptr<ExclusiveEorSession> g_exclusive_session;
#if defined(HULK_EOR_ONLY)
void CALLBACK ExclusiveEorSession::CompletionTimerProc(HWND,UINT,UINT_PTR timer,DWORD) noexcept {
  try {
    std::lock_guard lock(g_mutex);
    const auto session=g_exclusive_session.lock();
    if(!session || session->retired || session->completion_timer_!=timer ||
       session->completion_timer_thread_!=GetCurrentThreadId()) {
      KillTimer(nullptr,timer);return;
    }
    // Only defer work through the existing coalesced owner callback.
    // Never reenter Vulkan from a nested Win32 driver message pump.
    session->NotifyLocked();
  } catch(...) {KillTimer(nullptr,timer);}
}
#endif
#endif
#if !defined(HULK_EOR_ONLY)
std::shared_ptr<const VerifiedWorkerEorOwnerCatalog> BuildAutomaticOriginalOwnerCatalogForFrame(
    native_x_renderer::Device& host,std::shared_ptr<const Frame> source) {
  if(!host.device() || !host.context() || !host.swap_chain())return {};
  OfflineShaderPack pack;
  std::filesystem::path game_data_root;
  std::shared_ptr<const VerifiedWorkerEorOwnerCatalog> previous;
  {
    std::lock_guard lock(g_mutex);
    if(!g_offline_shader_pack)return {};
    pack=*g_offline_shader_pack;
    game_data_root=g_original_game_asset_root;
    if(!source)source=g_frames_for_native.Peek();
    previous=g_worker_owner_catalog;
  }
  const auto game_archives=hulk::eor::source::FindGraphicsArchives(game_data_root);
  if(!source || !pack.shaders || !pack.samplers || !pack.virtual_ids ||
     game_data_root.empty() || !game_archives || game_archives->streams.empty())return {};
  const auto& swap=host.swap_chain()->GetDesc();
  const native::Size backbuffer{swap.Width,swap.Height};
  auto resources=g_automatic_resources.lock();
  // The same window and render extent do not authorize an older bank or
  // archive generation. Verify the actual resource owner before reuse.
  if(previous && previous->device==&host && resources &&
     resources->Matches(host.device(),pack,game_data_root) &&
     previous->source_models.get()==resources->source_models.get() &&
     previous->accepts_live_source &&
     previous->accepts_live_source(*source,backbuffer))return previous;
  const auto contract=OriginalTargetContract(*source,backbuffer,pack);
  if(!contract)return {};
  if(!resources || !resources->Matches(host.device(),pack,game_data_root)) {
    resources=std::make_shared<AutomaticEorResources>(
         host.device(),pack,game_data_root);
  }
  auto owned=std::make_shared<AutomaticEorOwner>(OriginalFrameGpu{&host},resources,*contract);
  if(!owned->backend->CanReplayOriginalXdkTimeline(*source))return {};
  auto catalog=std::make_shared<VerifiedWorkerEorOwnerCatalog>();
  catalog->device=&host;catalog->output=contract->output;
  catalog->direct_gpu=std::shared_ptr<gpu::DiligentEorDirectBackend>(owned,owned->backend.get());
  catalog->gpu=catalog->direct_gpu;
  // A retained stream is an alias of the shared GPU/archive generation,
  // not a separate shared_ptr that could outlive its mesh upload backend.
  catalog->source_models=std::shared_ptr<world::NativeWorldStream>(
      resources,resources->source_models.get());
  catalog->source_material_candidates=owned->candidates;
  catalog->prepare_live_original_draws=[owned](const Frame& frame,
      std::vector<std::shared_ptr<const model::UploadedOriginalModel>>& retained) {
    return owned->Prepare(frame,retained);
  };
  catalog->accepts_live_source=[owned](const Frame& frame,native::Size size) {
    try {return owned->Accepts(frame,size);}
    catch (...) {return false;}
  };
  catalog->needs_target_rebuild=[owned] {return owned->checked_rebuild;};
#ifdef _WIN32
  catalog->execute_original_frame=[owned](const Frame& frame,
      std::span<const aot::BoundIndexedDraw> draws,
      std::span<const std::shared_ptr<const model::UploadedOriginalModel>> models) {
    using Result=native_x_renderer::HulkEorPresentResult;
    if(!owned->SameWorkerHandles())return Result::kNotReady;
    std::vector<std::shared_ptr<const void>> retained;
    retained.reserve(models.size());
    for(const auto& model:models)retained.emplace_back(model);
    const auto submitted=owned->native_executor->Submit(
        owned->contract.output,draws,frame,std::move(retained));
    owned->RecordPresentedTargetContent(submitted==gpu::NativeFrameSubmission::Submitted);
    switch(submitted) {
      case gpu::NativeFrameSubmission::Submitted:return Result::kBackbufferReady;
      case gpu::NativeFrameSubmission::FailedAfterGpu:return Result::kFailedAfterGpu;
      default:return Result::kNotReady;
    }
  };
#else
  catalog->submit_original_gpu_frame=[owned](uint64_t frame) {
    return owned->gpu_completion && owned->gpu_completion->Submit(frame);
  };
#endif
  // The new backend was constructed against this exact source contract.
  owned->checked_sequence=source->sequence;
  owned->checked_size=backbuffer;
  owned->checked_accepts=true;
  g_automatic_resources=resources;
  return catalog;
}
std::shared_ptr<const VerifiedWorkerEorOwnerCatalog> BuildAutomaticOriginalOwnerCatalog(
    native_x_renderer::Device& host) {
  return BuildAutomaticOriginalOwnerCatalogForFrame(host,{});
}

PreparedEorMixedFrame PrepareOriginalMixedDraws(
    const Frame& exact,
    const VerifiedWorkerEorOwnerCatalog& catalog,
    const OfflineShaderPack& pack) {
  if(!exact.sequence || !pack.shaders ||
     !pack.effects || !pack.reflection || !pack.virtual_ids ||
     !catalog.direct_gpu || catalog.gpu.get()!=catalog.direct_gpu.get())
    throw std::invalid_argument("Missing verified mixed EoR Vulkan source owner");
  PreparedEorMixedFrame output;
  // A zero-Draw loading epoch is not a geometry batch. Permit it only
  // on the live source + native executor route, which still performs
  // original target graph and Clear/Resolve/Present preflight. Never
  // pass an empty anonymous batch to the external catalogue path.
  if(exact.calls.empty()) {
    if(!catalog.prepare_live_original_draws || !catalog.accepts_live_source ||
       !catalog.execute_original_frame || !ValidateOriginalCommandTimeline(exact))
      throw std::invalid_argument("Missing verified mixed EoR Clear-only source owner");
    return output;
  }
  if(catalog.prepare_live_original_draws) {
    output.ordered=catalog.prepare_live_original_draws(exact,output.world);
    if(output.ordered.size()!=exact.calls.size())
      throw std::invalid_argument("Live original producer omitted a source Draw");
    return output;
  }
  std::vector<std::optional<aot::BoundIndexedDraw>> slots(exact.calls.size());
  Frame static_frame{};
  static_frame.sequence=exact.sequence;
  std::vector<size_t> static_indices;
  for(size_t i=0;i<exact.calls.size();++i) {
    const auto& call=exact.calls[i];
    const auto& parent=call.original_engine_shader_method;
    const bool original_font=parent &&
        parent->original_shader_method_guest==0x8266A0C0u;
    if(!original_font) {
      static_indices.push_back(i);
      static_frame.calls.push_back(call);
      continue;
    }
    const auto& live=call.observed_vs_matrices;
    if(!live || !call.observed_live_eor_effect_pass)
      throw std::invalid_argument("Original font shader Draw is not source-resident");
    const VerifiedWorkerEorOwnerCatalog::VerifiedFontMaterial* selected=nullptr;
    std::optional<ui::VerifiedFontVertexLayout> selected_layout;
    for(const auto& font:catalog.verified_font_materials) {
      // A startup catalogue cannot know the original game's per-session
      // XDK declaration pointer. Allow its original ABI verifier to resolve
      // the CURRENT live declaration on the worker; never infer offsets
      // from a shader class name, atlas dimensions or stale guest object.
      auto live_layout=call.kind==Kind::EndVertices ?
          ui::ResolveUsaInlineFontLayout(call) : ui::ResolveUsaBufferedFontLayout(call);
      if(!live_layout && (font.resolve_verified_live_vertex_layout ||
                          font.source_vertex_layout.original_vertex_declaration_layout_verified) &&
         call.kind!=Kind::EndVertices &&
         !(call.vertex_declaration && call.vertex_declaration->font_main_elements)) {
        live_layout=font.resolve_verified_live_vertex_layout ? font.resolve_verified_live_vertex_layout(call) :
            std::optional<ui::VerifiedFontVertexLayout>{font.source_vertex_layout};
      }
      if(!live_layout)continue;
      const auto& layout=*live_layout;
      if(!layout.original_vertex_declaration_layout_verified ||
         !layout.original_font_sampler_owner_verified ||
         layout.original_stride<12 || layout.original_stride>192 ||
         layout.original_pixel_texture_slot>=16 ||
         layout.original_font_atlas_hash!=
             font.source_vertex_layout.original_font_atlas_hash ||
         layout.original_pixel_texture_slot!=
             font.source_vertex_layout.original_pixel_texture_slot ||
         (font.source_vertex_layout.original_vertex_declaration_guest &&
          layout.original_vertex_declaration_guest!=
              font.source_vertex_layout.original_vertex_declaration_guest) ||
         live->original_vertex_declaration_guest_object!=
             layout.original_vertex_declaration_guest ||
         call.original_pixel_texture_keys[layout.original_pixel_texture_slot]!=
             layout.original_font_atlas_hash ||
         font.original_effect_hash!=
             call.observed_live_eor_effect_pass->effect_hash ||
         font.original_pass_index!=
             call.observed_live_eor_effect_pass->pass_index)
        continue;
      if(selected)
        throw std::invalid_argument("Ambiguous original font declaration/atlas owner");
      selected=&font;
      selected_layout=layout;
    }
    if(!selected || !selected_layout)
      throw std::invalid_argument("Original EFontShader has no verified material/UV source");
    slots[i]=catalog.direct_gpu->StageVerifiedOriginalFontDraw(
        call,*selected_layout,exact.sequence,
        static_cast<uint32_t>(i),selected->original_font_resource_hash,
        selected->original_surface_ordinal,*pack.virtual_ids);
  }
  if(!static_frame.calls.empty()) {
    const auto resident_lookup=catalog.resident_lookup ?
        catalog.resident_lookup :
        (catalog.source_models ?
          native::VerifiedOriginalResidentLookup{
            [stream=catalog.source_models](uint32_t hash) {
              return stream->ResidentShared(hash);
            }} : native::VerifiedOriginalResidentLookup{});
    if(!resident_lookup || catalog.verified_candidates.empty())
      throw std::invalid_argument("Original world Draw has no material catalog");
    std::map<uint32_t,std::shared_ptr<const model::UploadedOriginalModel>> owners;
    std::vector<native::VerifiedXdkResourceWitness> candidates;
    for(const auto& candidate:catalog.verified_candidates) {
      const auto& template_draw=std::visit([](const auto& link)
          ->const native::VerifiedDrawSource& {return link.native_draw;},
          candidate.original_source_submission);
      const auto& expected=candidate.original_resources;
      const bool possible=std::any_of(static_frame.calls.begin(),
          static_frame.calls.end(),[&](const RawDraw& call) {
            if(!call.observed_vs_matrices)return false;
            const auto actual=native::ResourcesAtDraw(
                *call.observed_vs_matrices);
            return actual.device==expected.device &&
                   actual.vertex_declaration==expected.vertex_declaration &&
                   actual.vertex_shader==expected.vertex_shader &&
                   actual.pixel_shader==expected.pixel_shader &&
                   actual.rt0==expected.rt0 &&
                   actual.depth==expected.depth &&
                   (!call.observed_live_eor_effect_pass ||
                    (call.observed_live_eor_effect_pass->effect_hash==
                       template_draw.original_effect_hash &&
                     call.observed_live_eor_effect_pass->pass_index==
                       template_draw.original_pass_index));
          });
      if(!possible)continue;
      if(!candidate.original_guest_resource_to_material_mapping_verified ||
         !template_draw.original_model_hash)
        throw std::invalid_argument("Unverified original world material owner");
      if(!owners.contains(template_draw.original_model_hash)) {
        auto resident=resident_lookup(template_draw.original_model_hash);
        if(!resident || resident->original_resource_hash!=
             template_draw.original_model_hash ||
           resident->original_identity.platform!=model::Platform::Xbox360)
          throw std::invalid_argument("Verified world model is no longer resident");
        owners.emplace(template_draw.original_model_hash,std::move(resident));
      }
      candidates.push_back(candidate);
    }
    std::vector<const model::UploadedOriginalModel*> borrowed;
    for(const auto& [_,v]:owners) {
      output.world.push_back(v);
      borrowed.push_back(v.get());
    }
    if(candidates.empty() || borrowed.empty())
      throw std::invalid_argument("No matching source world material candidates");
    // Streamed original GPU meshes can become resident after the source
    // Vulkan backend was created; bind their live handles before replay.
    catalog.direct_gpu->AdoptVerifiedResidentWorldMeshes(borrowed);
    auto source=native::ResolveCapturedResourceDraws(
        static_frame,candidates,borrowed);
    native::ValidateLiveOriginalShaderPasses(
        static_frame,source,*pack.effects);
    auto gpu_draws=native::BindVerifiedGeometryDraws(
        source,borrowed,*pack.effects);
    if(gpu_draws.size()!=static_indices.size())
      throw std::invalid_argument("Original world geometry count incomplete");
    for(size_t i=0;i<gpu_draws.size();++i) {
      const size_t original_index=static_indices[i];
      const auto& original=exact.calls[original_index];
      const auto& live=original.observed_vs_matrices;
      const auto& draw=gpu_draws[i];
      if(!live || !original.observed_live_vertex_shader_header ||
         !original.observed_live_pixel_shader_header ||
         !aot::MatchesOriginalLiveXdkShaderSource(
             *pack.virtual_ids,*original.observed_live_vertex_shader_header,
             live->original_vs_guest_object,aot::Stage::Vertex,
             draw.vertex_source_sha256,exact.sequence,
             static_cast<uint32_t>(original_index)) ||
         !aot::MatchesOriginalLiveXdkShaderSource(
             *pack.virtual_ids,*original.observed_live_pixel_shader_header,
             live->original_ps_guest_object,aot::Stage::Pixel,
             draw.pixel_source_sha256,exact.sequence,
             static_cast<uint32_t>(original_index)))
        throw std::invalid_argument("Original world VS/PS source header changed");
      auto source_bound=std::move(gpu_draws[i]);
      source_bound.draw.source_ordinal=static_cast<uint32_t>(original_index);
      slots[original_index]=std::move(source_bound);
    }
  }
  output.ordered.reserve(slots.size());
  for(auto& item:slots) {
    if(!item)
      throw std::invalid_argument("Original Vulkan scene has an unowned source Draw");
    output.ordered.push_back(std::move(*item));
  }
  return output;
}
native_x_renderer::HulkEorPresentResult ReplayVerifiedMixedOriginalFrame(
    native_x_renderer::Device& host,
    std::shared_ptr<const VerifiedWorkerEorOwnerCatalog> owner,
    std::shared_ptr<const Frame> snapshot,uint64_t source_sequence,
    bool independent_claimed=false) noexcept {
  using Result=native_x_renderer::HulkEorPresentResult;
  if(!snapshot || !owner || !owner->direct_gpu || !host.context() ||
     !host.swap_chain() || snapshot->sequence!=source_sequence ||
     owner->device!=&host ||
     !ValidateOriginalCommandTimeline(*snapshot))
    return Result::kNotReady;
  const auto& swap=host.swap_chain()->GetDesc();
  if(swap.Width!=owner->output.backbuffer.width ||
     swap.Height!=owner->output.backbuffer.height)
    return Result::kNotReady;
  OfflineShaderPack pack;
  {
    std::lock_guard lock(g_mutex);
    if(g_worker_owner_catalog!=owner || !g_offline_shader_pack)
      return Result::kNotReady;
    // Reserve this exact complete source Present BEFORE material/PSO staging.
    // Previously a new guest Present during expensive preparation invalidated
    // all work, causing indefinite fallback in an otherwise valid scene.
    if(!independent_claimed) {
      auto claimed=g_frames_for_native.ClaimCleanIfSequence(source_sequence);
      if(!claimed || claimed!=snapshot)return Result::kNotReady;
      snapshot=std::move(claimed);
    } else if(!owner->prepare_live_original_draws || !owner->accepts_live_source) {
      return Result::kNotReady;
    }
    pack=*g_offline_shader_pack;
  }
  // This path does not invoke ResolveCapturedResourceDraws for EFontShader:
  // a transient vertex buffer is NOT a static MODELS.ARC mesh. The exact
  // ordered sequence is reconstructed with mixed source-proven producers.
  // Guard every rejection AFTER staging: an overwritten source Present
  // must not strand one generation of glyph VB/IB allocations indefinitely.
  struct DiscardUnsubmitted {
    gpu::DiligentEorDirectBackend* backend;
    uint64_t frame;
    bool active=true;
    ~DiscardUnsubmitted() {
      if(active && backend)
        backend->DiscardUnsubmittedOriginalFontDraws(frame);
    }
  } staged{owner->direct_gpu.get(),source_sequence};
  bool began_gpu=false;
  try {
    if(!owner->gpu->CanReplayOriginalXdkTimeline(*snapshot))
      return Result::kNotReady;
    auto prepared=PrepareOriginalMixedDraws(*snapshot,*owner,pack);
    if(prepared.ordered.size()!=snapshot->calls.size())
      return Result::kNotReady;
    for(const auto& draw:prepared.ordered)
      if(!pack.shaders->Find(draw.vertex_source_sha256,aot::Stage::Vertex) ||
         (!draw.draw.original_vertex_only && !pack.shaders->Find(draw.pixel_source_sha256,aot::Stage::Pixel)))
        return Result::kNotReady;
    // The claimed source frame is immutable, including all Draw constants
    // and buffer bytes. A newer guest Present belongs to the next worker
    // invocation; it cannot replace any resource in this frame.
    {
      std::lock_guard lock(g_mutex);
      if(g_worker_owner_catalog!=owner || !g_offline_shader_pack ||
         g_offline_shader_pack->shaders!=pack.shaders ||
         g_offline_shader_pack->effects!=pack.effects ||
         g_offline_shader_pack->reflection!=pack.reflection ||
         g_offline_shader_pack->samplers!=pack.samplers ||
         g_offline_shader_pack->virtual_ids!=pack.virtual_ids)
        return Result::kNotReady;
    }
    const auto& current=host.swap_chain()->GetDesc();
    if(current.Width!=owner->output.backbuffer.width ||
       current.Height!=owner->output.backbuffer.height)return Result::kNotReady;
    if(owner->execute_original_frame) {
      const auto result=owner->execute_original_frame(
          *snapshot,prepared.ordered,prepared.world);
      if(result==Result::kBackbufferReady) {
        staged.active=false;
        g_eor_ready_backbuffers.fetch_add(1,std::memory_order_relaxed);
      } else if(result==Result::kFailedAfterGpu) {
        staged.active=false;
        g_eor_gpu_failures.fetch_add(1,std::memory_order_relaxed);
      }
      return result;
    }
    // External catalogue implementations keep their original replay path.
    aot::ReplayAotScene(owner->output,prepared.ordered,
        *pack.shaders,*pack.effects,*pack.reflection,*owner->gpu,
        snapshot.get(),&began_gpu);
    // GPU owns every source-authenticated Draw until the real Diligent
    // fence, not just its CPU Present ordinal. Normal frames enqueue a
    // signal and return immediately; backlog waits for the oldest fence.
    // The old synchronous completion path remains for external catalogue
    // implementations that cannot provide an explicit completion fence.
    staged.active=false;
    if(owner->submit_original_gpu_frame) {
      if(!owner->submit_original_gpu_frame(source_sequence))
        throw std::runtime_error("Original EoR Vulkan frame fence submission failed");
    } else {
      host.context()->Flush();
      host.context()->WaitForIdle();
      owner->direct_gpu->RetireCompletedOriginalFontDraws(source_sequence);
    }
    g_eor_ready_backbuffers.fetch_add(1,std::memory_order_relaxed);
    return Result::kBackbufferReady;
  } catch (...) {
    // Surface the original shader/material/Draw rejection from the mixed
    // world+Font_Main path. Keep it throttled on a high-FPS guest, but do
    // not silently eat the only available cause of a missing first frame.
    if(source_sequence<=5 || source_sequence%120==0) {
      try { throw; }
      catch(const std::exception& error) {
        REXLOG_WARN("[HULK/EOR-MIXED] source frame={} Vulkan replay failed "
                    "(began_gpu={}): {}",source_sequence,began_gpu,error.what());
      } catch (...) {
        REXLOG_WARN("[HULK/EOR-MIXED] source frame={} Vulkan replay failed "
                    "(began_gpu={}, unknown exception)",source_sequence,began_gpu);
      }
    }
    if(began_gpu) {
      staged.active=false;
      try {
        host.context()->Flush();
        host.context()->WaitForIdle();
        owner->direct_gpu->RetireCompletedOriginalFontDraws(source_sequence);
      } catch (...) {
        // Device loss: keep references for backend shutdown, never
        // free in-flight allocations under an unverified GPU fence.
      }
      g_eor_gpu_failures.fetch_add(1,std::memory_order_relaxed);
      return Result::kFailedAfterGpu;
    }
    return Result::kNotReady;
  }
}
#endif // legacy shared worker replay
// Persist ONLY independently observed live original ShaderEffects pairs as
// private AOT compilation demands. This works even before any GPU source
// owner catalogue, so the first real city draw can feed the original
// XenosRecomp/DXC build without scanning/compiling all 5194 programs.
void RecordObservedOriginalAotPairDemand(const Frame& snapshot) noexcept {
  RecordObservedOriginalAotPairDemand(snapshot.sequence,snapshot.calls,0);
}
void RecordObservedOriginalAotPairDemand(uint64_t sequence,std::span<const RawDraw> calls,
    uint32_t first_ordinal) noexcept {
  // This is compilation demand, NOT permission to present a frame.
  // Recorded Draws keep their exact ordinals even if the bounded capture
  // dropped later commands. Each pair is authenticated independently.
  if(!sequence || calls.empty() || uint64_t(first_ordinal)+calls.size()>UINT32_MAX)return;
  try {
  std::shared_ptr<const aot::OriginalVirtualShaderIdentity> identities;
  std::shared_ptr<const aot::EffectCatalog> catalog;
  std::shared_ptr<const aot::ShaderBank> shaders;
  std::vector<std::pair<uint32_t,uint32_t>> requested;
  std::filesystem::path demand_path;
  {
    std::lock_guard lock(g_mutex);
    // A complete authenticated bank needs no more disk-backed AOT hints.
    if(g_original_shader_aot_demand_path.empty() ||
       (g_offline_shader_pack && g_offline_shader_pack->shaders &&
        g_offline_shader_pack->shaders->HasFullArchiveCoverage()))
      return;
    identities=g_original_shader_capture_index;
    catalog=g_original_effect_capture_catalog;
    if(g_offline_shader_pack)shaders=g_offline_shader_pack->shaders;
    demand_path=g_original_shader_aot_demand_path;
    // The set contains only requests successfully flushed to disk.
    // Take one sorted contiguous snapshot, not a lock or tree copy per Draw.
    requested.assign(g_original_shader_aot_requests.begin(),g_original_shader_aot_requests.end());
  }
  if(!identities || !catalog)return;
  std::set<std::pair<uint32_t,uint32_t>> observed;
  const auto already_requested=[&](const std::pair<uint32_t,uint32_t>& key) {
    return observed.contains(key) || std::binary_search(requested.begin(),requested.end(),key);
  };
  for(size_t index=0;index<calls.size();++index) {
    const auto ordinal=uint64_t(first_ordinal)+index;
    const auto& draw=calls[index];
    if(IsOriginalVertexOnlyStage(draw.original_pixel_stage) &&
       !draw.observed_live_pixel_shader_header && !draw.observed_live_eor_effect_pass &&
       draw.observed_live_vertex_shader_header && identities && catalog && ordinal<=UINT32_MAX) {
      const auto& witness=*draw.observed_live_vertex_shader_header;
      if(!witness.alias_paired_vertex_source) {
        const auto vs=aot::ResolveOriginalLiveXdkShaderSource(*identities,witness,
            witness.original_xdk_shader_guest_object,aot::Stage::Vertex,
            sequence,static_cast<uint32_t>(ordinal));
        if(vs&&(!shaders||!shaders->Find(*vs,aot::Stage::Vertex)))
          if(const auto hint=catalog->CompilationPassForVertex(*vs);
             hint && !already_requested({hint->effect_hash,hint->pass_index}))
            observed.emplace(hint->effect_hash,hint->pass_index);
      }
      continue; // compilation hint only; no invented original PS or pass
    }
    if(!draw.observed_live_eor_effect_pass ||
       !draw.observed_live_vertex_shader_header ||
       !draw.observed_live_pixel_shader_header)continue;
    // The identity-only fast path authenticated both live bound shader
    // headers and their effect at this exact Draw ordinal. Its AOT request
    // must survive even without a full matrix/geometry snapshot.
    const auto& effect=*draw.observed_live_eor_effect_pass;
    if(!effect.effect_hash || effect.pass_index==UINT32_MAX || ordinal>UINT32_MAX)continue;
    // An exact effect/pass already queued for offline compilation cannot
    // generate another request. Skip duplicate source hashing ONLY here;
    // native Draw validation still independently checks its live witnesses.
    if(already_requested({effect.effect_hash,effect.pass_index}))continue;
    const auto& v=*draw.observed_live_vertex_shader_header;
    const auto& p=*draw.observed_live_pixel_shader_header;
    const auto vs=aot::ResolveOriginalLiveXdkShaderSource(*identities,v,
        v.original_xdk_shader_guest_object,aot::Stage::Vertex,
        sequence,static_cast<uint32_t>(ordinal));
    const auto ps=aot::ResolveOriginalLiveXdkShaderSource(*identities,p,
        p.original_xdk_shader_guest_object,aot::Stage::Pixel,
        sequence,static_cast<uint32_t>(ordinal));
    if(!vs || !ps || !catalog->HasPair(effect.effect_hash,effect.pass_index,*vs,*ps))continue;
    if(!shaders || !shaders->Find(*vs,aot::Stage::Vertex) ||
                   !shaders->Find(*ps,aot::Stage::Pixel))
      observed.emplace(effect.effect_hash,effect.pass_index);
  }
  if(observed.empty())return;
    std::lock_guard lock(g_mutex);
    if(g_original_shader_aot_demand_path!=demand_path ||
       identities!=g_original_shader_capture_index || catalog!=g_original_effect_capture_catalog)return;
    std::vector<std::pair<uint32_t,uint32_t>> unseen;
    for(const auto& item:observed)
      if(!g_original_shader_aot_requests.contains(item))
        unseen.push_back(item);
    if(unseen.empty())return;
    std::error_code error;
    const auto parent=g_original_shader_aot_demand_path.parent_path();
    std::filesystem::create_directories(parent,error);
    if(error)return;
    std::ofstream private_file(g_original_shader_aot_demand_path,
                               std::ios::out|std::ios::app);
    if(!private_file)return;
    for(const auto& [effect,pass]:unseen)
      private_file<<effect<<":"<<pass<<"\n";
    private_file.flush();
    if(!private_file)return;
    for(const auto& item:unseen)
      g_original_shader_aot_requests.insert(item);
  } catch (...) {
    // Missing disk access must never prevent PPC game logic or Vulkan
    // fallback. The next real source frame can retry this compilation hint.
  }
}
// The Windows AOT compiler atomically replaces hulk_shader_bank.bin while
// the original game continues producing real XDK Draws. Adopt only validated
// new original source VS/PS modules, without restarting the game or touching
// Vulkan GPU pipeline objects. An active GPU owner still requires an
// explicit completion fence before changing its shader generation.
bool AdoptNewPrivateOriginalSpirvIfSafe(
    uint64_t sequence,Diligent::IDeviceContext* context) noexcept {
  if(!sequence)return false;
  try {
    std::filesystem::path root;
    {
      std::lock_guard lock(g_mutex);
      // A source owner may already exist while only the FIRST VS/PS
      // pair was compiled. Requiring an empty owner here made later
      // shader growth permanently impossible without restarting Hulk.
      // Such a generation may change ONLY if its source factory can
      // rebuild every real Vulkan PSO after the GPU completion fence.
      if(g_original_shader_aot_demand_path.empty() ||
         (g_worker_owner_catalog && !g_worker_catalog_factory))
        return false;
      // Cumulative AOT cannot add any further programs after the complete
      // authenticated bank has been installed. Reopening the same bank
      // at the first Present discards valid owners and forces a second
      // source/metadata load for no benefit. Replacing a complete bank
      // now requires a restart (or explicit InstallVerifiedSourceShaderPack).
      if(g_offline_shader_pack && g_offline_shader_pack->shaders &&
         g_offline_shader_pack->shaders->HasFullArchiveCoverage() &&
         g_offline_shader_pack->effects && g_offline_shader_pack->reflection &&
         g_offline_shader_pack->samplers && g_offline_shader_pack->virtual_ids)
        return false;
      // The mailbox coalesces frames. Poll by elapsed source epochs even
      // when the consumer never receives an exact multiple of 120.
      if(sequence>5 && g_last_incremental_spirv_poll &&
         sequence>=g_last_incremental_spirv_poll &&
         sequence-g_last_incremental_spirv_poll<120)return false;
      g_last_incremental_spirv_poll=sequence;
      root=g_original_shader_aot_demand_path.parent_path();
    }
    const auto compiled=root/"hulk_shader_bank.bin";
    const auto alias=root/"HEORSPV1.bin";
    const auto file=std::filesystem::is_regular_file(compiled)?compiled:alias;
    std::error_code ec;
    if(!std::filesystem::is_regular_file(file,ec) || ec)return false;
    const auto size=std::filesystem::file_size(file,ec);
    if(ec || size<16 || size>1024ull*1024ull*1024ull)return false;
    const auto stamp=std::filesystem::last_write_time(file,ec);
    if(ec)return false;
    bool changed=false;
    {
      std::lock_guard lock(g_mutex);
      if(g_worker_owner_catalog && !g_worker_catalog_factory)
        return false;
      changed=file!=g_last_incremental_spirv_file ||
              size!=g_last_incremental_spirv_size ||
              stamp!=g_last_incremental_spirv_write;
    }
    if(!changed)return false;
    // The prior owner can retain live Vulkan PSOs, textures and scene
    // attachments. Source generation changes may destroy those owners
    // ONLY after the SAME host GPU worker has finished its pending draws.
    // Never install a new bank across an in-flight source frame.
    bool has_old_gpu_owner=false;
    {
      std::lock_guard lock(g_mutex);
      has_old_gpu_owner=static_cast<bool>(g_worker_owner_catalog) ||
                         static_cast<bool>(g_verified_worker_frame);
    }
    if(has_old_gpu_owner) {
      if(!context)return false;
      context->Flush();
      context->WaitForIdle();
    }
    // AOT writer installs HEORSPV1 first, then the four authenticated
    // metadata banks. Do NOT mark a partially installed generation as
    // already examined: the next guest frame retries the same source.
    if(InstallVerifiedSourceShaderPackFromDirectory(root)) {
      {
        std::lock_guard lock(g_mutex);
        g_last_incremental_spirv_file=file;
        g_last_incremental_spirv_size=size;
        g_last_incremental_spirv_write=stamp;
      }
      REXLOG_INFO("[HULK/EOR-AOT] admitted newly compiled original "
                  "VS/PS bank; GPU owner PSOs must rebuild on next Present");
      // The caller's locally cached owner/ready pointers belong to the
      // previous shader generation. Do not submit even ONE more stale
      // original Vulkan Draw on this epoch after the bank changed.
      return true;
    }
  } catch(...) {
    // File replacement in progress or source directory unavailable:
    // guest original Present must not be disturbed.
  }
  return false;
}
} // namespace

#ifdef _WIN32
bool StartExclusiveEorFrames(std::unique_ptr<gpu::EorWin32VulkanHost> host,
    std::function<bool(std::function<void()>)> post,
    std::string* failure_reason) noexcept {
  const auto reject=[failure_reason](const char* message) noexcept {
    if(failure_reason)try {*failure_reason=message?message:"unknown exclusive EoR startup failure";} catch(...) {}
    return false;
  };
  if(failure_reason)try {failure_reason->clear();} catch(...) {}
  if(!host)return reject("exclusive EoR frame session received no Vulkan host");
  if(!host->Device())return reject("exclusive EoR frame session has no Vulkan render device");
  if(!host->Context())return reject("exclusive EoR frame session has no Vulkan device context");
  if(!host->SwapChain())return reject("exclusive EoR frame session has no Win32 Vulkan swapchain");
  if(!post)return reject("exclusive EoR frame session has no Win32 window-thread dispatcher");
  try {
    // Report the actual Windows hardware and Vulkan adapter, not XDK
    // guest capabilities. Never infer a supported feature from vendor ID.
    SYSTEM_INFO system{};
    GetNativeSystemInfo(&system);
    MEMORYSTATUSEX memory{};
    memory.dwLength=sizeof(memory);
    const bool has_memory=GlobalMemoryStatusEx(&memory)!=FALSE;
    const auto& adapter=host->Device()->GetAdapterInfo();
    REXLOG_INFO("[HULK/WIN32-PLATFORM] logical_processors={} architecture={} ram_mib={}",
        system.dwNumberOfProcessors,system.wProcessorArchitecture,
        has_memory?uint64_t(memory.ullTotalPhys>>20u):uint64_t{0});
    REXLOG_INFO("[HULK/WIN32-VULKAN] adapter={} vendor=0x{:04X} device=0x{:04X} local_mib={} unified_mib={} max_anisotropy={}",
        static_cast<const char*>(adapter.Description),adapter.VendorId,adapter.DeviceId,
        uint64_t(adapter.Memory.LocalMemory>>20u),uint64_t(adapter.Memory.UnifiedMemory>>20u),
        adapter.Sampler.MaxAnisotropy);
    std::filesystem::path game_data_root;
    {
      std::lock_guard lock(g_mutex);
      if(g_notify_exclusive_frame || !g_exclusive_session.expired())
        return reject("an exclusive EoR frame session is already registered");
      if(!g_original_shader_capture_index)
        return reject("the original USA shader identity catalog was not installed before Vulkan handoff");
      if(!g_original_effect_capture_catalog)
        return reject("the original USA ShaderEffects/effect-pass catalog was not installed before Vulkan handoff");
      game_data_root=g_original_game_asset_root;
    }
    const auto original_archives=source::FindGraphicsArchives(game_data_root);
    if(game_data_root.empty() || !original_archives ||
       original_archives->streams.empty())
      return reject("the complete original USA INDEX.IND/MODELS.ARC/TEXTURES.ARC/TEXSTREAMS.ARC family is missing or incomplete");
    auto session=std::make_shared<ExclusiveEorSession>();
    session->host=std::move(host);
    session->game_data_root=game_data_root;
    // Immutable archive prefetch may start at a verified Draw delta.
    // Scene targets and the executor still require the complete target plan.
    session->post=std::move(post);
    std::lock_guard lock(g_mutex);
    if(g_notify_exclusive_frame || !g_exclusive_session.expired())
      return reject("another exclusive EoR session won the registration race");
    g_native_prefixes.Reset();
    g_notify_exclusive_frame=[session] {session->NotifyLocked();};
    g_exclusive_session=session;
    hulk::GameWindowPublishNativeViewport(0,0,0,0);
    return true;
  } catch (const std::exception& error) {
    try {
      const std::string message=std::string("exception while preparing the exclusive EoR frame session: ")+error.what();
      return reject(message.c_str());
    } catch (...) {
      return reject("exception while preparing the exclusive EoR frame session");
    }
  } catch (...) {
    return reject("unknown exception while preparing the exclusive EoR frame session");
  }
}
void StopExclusiveEorFrames() noexcept {
  // The window thread also owns Drain(). Unregister before disposing any
  // fences or the swapchain. Already posted callbacks hold only weak refs.
  std::function<void()> retired;
  {
    std::lock_guard lock(g_mutex);
    if(auto session=g_exclusive_session.lock())session->RetireLocked();
    hulk::GameWindowPublishNativeViewport(0,0,0,0);
    retired.swap(g_notify_exclusive_frame);
    g_native_prefixes.Reset();
  }
}
#endif
#if !defined(HULK_EOR_ONLY)
native_x_renderer::HulkEorPresentResult TryWorkerEorFrame(
    native_x_renderer::Device& host) noexcept {
  using Result=native_x_renderer::HulkEorPresentResult;
  if(!CaptureEnabled() || !EorReplayEnabled())
    return Result::kNotReady;
  std::shared_ptr<const VerifiedWorkerEorFrame> ready;
  std::shared_ptr<const VerifiedWorkerEorOwnerCatalog> owner_catalog;
  std::shared_ptr<const Frame> source_snapshot;
  uint64_t source_sequence=0;
  bool has_source_catalog_factory=false;
  bool built_in_source=false,independent_claimed=false;
  try {
    std::lock_guard lock(g_mutex);
    ready=g_verified_worker_frame;
    owner_catalog=g_worker_owner_catalog;
    // The shipped game installs its source root and shader pack at startup.
    // Previously the only producer entry was an externally registered
    // callback, but nothing registered one in the actual game.
    if(!g_worker_catalog_factory && !g_worker_owner_catalog &&
       g_offline_shader_pack && !g_original_game_asset_root.empty()) {
      g_worker_catalog_factory=std::make_shared<const VerifiedWorkerEorCatalogFactory>(
          &BuildAutomaticOriginalOwnerCatalog);
      g_worker_catalog_factory_last_attempt=0;
    }
    has_source_catalog_factory=static_cast<bool>(g_worker_catalog_factory);
    if(g_worker_catalog_factory) {
      const auto* producer=g_worker_catalog_factory->target<
          decltype(&BuildAutomaticOriginalOwnerCatalog)>();
      built_in_source=producer && *producer==&BuildAutomaticOriginalOwnerCatalog;
    }
    if(ready && ready->owner_catalog &&
       ready->owner_catalog!=owner_catalog)
      ready.reset(); // last source catalogue was replaced or cleared
    source_snapshot=g_frames_for_native.Peek();
    if(!source_snapshot)return Result::kNotReady;
    source_sequence=source_snapshot->sequence;
    if(built_in_source && !source_snapshot->dropped &&
       !source_snapshot->dropped_commands) {
      // The built-in target graph starts from original per-frame clears
      // and independently owns every native attachment and Resolve. Hold
      // the latest immutable frame BEFORE archive work, target planning,
      // prefetch and PSO creation. A faster PPC producer must not starve it.
      auto claimed=g_frames_for_native.ClaimLatestIndependentIfSequence(source_sequence);
      if(!claimed || claimed!=source_snapshot)return Result::kNotReady;
      source_snapshot=std::move(claimed);
      independent_claimed=true;
    }
    if(!independent_claimed && g_frames_for_native.MissedSinceTake()) {
      // A dropped mailbox epoch is never permitted to touch Vulkan.
      // Discard it atomically while still under the original Present lock,
      // release the temporary preview first, and let the NEXT frame compete.
      source_snapshot.reset();
      if(g_frames_for_native.DiscardIfSequence(source_sequence))
        g_verified_worker_frame.reset(); // require a fresh source-bound bundle
      return Result::kNotReady;
    }
  } catch (...) {
    // The first automatic factory allocation/claim is still CPU-only.
    // TryWorkerEorFrame is noexcept: allocation failure must not terminate
    // the Vulkan worker or invalidate the currently visible NativeX frame.
    return Result::kNotReady;
  }
  if(AdoptNewPrivateOriginalSpirvIfSafe(source_sequence,host.context()))
    return Result::kNotReady; // next source epoch rebuilds matching PSOs
  // The original live ShaderEffects pair is already authenticated by
  // BOTH guest VS/PS XDK ShaderContainer headers and HEORMAT2. Queue its
  // exact VS+PS for private offline AOT even if the full material owner is
  // not yet assembled and the current frame uses the renderer fallback.
  RecordObservedOriginalAotPairDemand(*source_snapshot);
  // Full-frame replay cannot succeed when any Draw has an unresolved
  // program. The authenticated identity/AOT demand above remains intact.
  // Do not build target graphs, upload models or prepare GPU state for a
  // frame already known to require the existing renderer. A verified
  // Clear/Resolve/Present-only epoch has no missing Draw snapshots;
  // ValidateOriginalCommandTimeline and the native graph still gate it.
  if(built_in_source &&
     (source_snapshot->dropped ||
      source_snapshot->dropped_commands ||
      !std::all_of(source_snapshot->calls.begin(),source_snapshot->calls.end(),
          [](const RawDraw& draw) {
            return HasRequiredReplaySnapshot(draw);
          }) ||
      !ValidateOriginalCommandTimeline(*source_snapshot))) {
    // On the next real test report the actual first blocking Draw,
    // separately from missing command chronology. Never relax admission.
    if(source_sequence<=5 || source_sequence%120u==0u) {
      const auto& calls=source_snapshot->calls;
      const auto missing=std::find_if(calls.begin(),calls.end(),
          [](const RawDraw& draw){return !HasRequiredReplaySnapshot(draw);});
      if(missing!=calls.end()) {
        REXLOG_WARN("[HULK/EOR-PRESENT-GATE] frame={} first_draw={} kind={} "
                    "function=0x{:08X} LR=0x{:08X} program={} registers={} "
                    "vertex_bindings={} declaration={} index_binding={} "
                    "index_payload={} font_payload={} font_reason={}",
                    source_sequence,static_cast<size_t>(missing-calls.begin()),
                    static_cast<unsigned>(missing->kind),missing->function,missing->lr,
                    HasOriginalDrawProgram(*missing),HasRequiredReplayRegisters(*missing),
                    missing->captured_vertex_bindings,bool(missing->vertex_declaration),
                    bool(missing->index_binding),bool(missing->source_ib),
                    bool(missing->inline_glyphs),
                    missing->inline_capture_failure ? missing->inline_capture_failure : "none");
      } else {
        REXLOG_WARN("[HULK/EOR-PRESENT-GATE] frame={} draws={} commands={} "
                    "dropped_draws={} dropped_commands={} timeline={}",
                    source_sequence,calls.size(),source_snapshot->commands.size(),
                    source_snapshot->dropped,source_snapshot->dropped_commands,
                    ValidateOriginalCommandTimeline(*source_snapshot));
      }
      // FH1 Native Renderer R0 inspired: use only the immutable original
      // command chronology, never insert packets, skip passes or admit a
      // previously rejected frame. No per-Draw instrumentation.
      if(PassLedgerEnabled()) {
        const auto ordinal=static_cast<uint64_t>(missing-calls.begin());
        const auto ledger=hulk::eor::xdk::SummarizeObservedPasses(
            source_snapshot->commands,
            missing!=calls.end() && ordinal<UINT32_MAX ?
                static_cast<uint32_t>(ordinal) : UINT32_MAX);
        REXLOG_WARN("[HULK/EOR-PASS-LEDGER] frame={} observed_segments={} "
                    "observed_draw_commands={} resolves={} presents={} "
                    "unassigned_draws={} dropped_draws={} dropped_commands={} "
                    "focus_matches={} focus_segment={} focus_first_cmd={} "
                    "focus_last_cmd={} focus_draws={} focus_clears={} focus_target_changes={}",
                    source_sequence,ledger.segments,ledger.draws,ledger.resolves,
                    ledger.presents,ledger.unassigned_draws,source_snapshot->dropped,
                    source_snapshot->dropped_commands,ledger.focus_matches,
                    ledger.focus_segment,ledger.focus.first,ledger.focus.last,
                    ledger.focus.draws,ledger.focus.clears,ledger.focus.target_changes);
      }
    }
    return Result::kNotReady;
  }
  // A valid captured Draw alone is not a complete GPU catalogue.
  // Without a registered source-authenticated material/mesh factory or an
  // already-installed owner, the worker cannot possibly reach Vulkan Present.
  // Report this concrete upstream blocker instead of silently repeating
  // a kNotReady fallback forever. Never invent owners from candidates.
  if(!owner_catalog && !has_source_catalog_factory) {
    if(source_sequence<=5 || source_sequence%120==0)
      REXLOG_WARN("[HULK/EOR-PRESENT] source frame={} has no verified "
                  "material/mesh owner catalog or source factory; "
                  "independent Vulkan replay cannot begin",source_sequence);
    return Result::kNotReady;
  }
  // Material registration is NOT allowed to invent EoR material/mesh
  // ownership from shader names, an index archive candidate, or a PM4
  // pointer. Ask the owner's *source-authenticated* asset loader on the
  // Vulkan worker, using this real device and current completed Present.
  // No source factory => existing renderer remains sole presenter.
  // Recheck generation under lock and never hold the original XDK capture
  // mutex while loading, uploading or compiling any GPU resources.
  bool target_transition=false;
  if(built_in_source && owner_catalog && owner_catalog->device==&host &&
     owner_catalog->accepts_live_source && owner_catalog->needs_target_rebuild &&
     host.swap_chain()) {
    const auto& swap=host.swap_chain()->GetDesc();
    try {
      if(!owner_catalog->accepts_live_source(*source_snapshot,{swap.Width,swap.Height}))
        target_transition=owner_catalog->needs_target_rebuild();
    } catch (...) {}
  }
  std::shared_ptr<const VerifiedWorkerEorCatalogFactory> factory;
  std::optional<OfflineShaderPack> factory_shader_generation;
  {
    std::lock_guard lock(g_mutex);
    // A renderer can stream more original EoR models/materials after the
    // first city/intro frame. Refresh a genuine source catalogue at most
    // once per 60 completed Present epochs in a stable scene. A verified
    // RT-graph change (pause menu, loading, native resize) needs prompt
    // rebuilding, while failed allocations are still bounded to one
    // attempt per four source epochs. A same pointer preserves its PSOs.
    if(g_worker_catalog_factory && g_offline_shader_pack &&
       g_offline_shader_pack->virtual_ids &&
       (!g_worker_catalog_factory_last_attempt ||
        (source_sequence>g_worker_catalog_factory_last_attempt &&
         source_sequence-g_worker_catalog_factory_last_attempt>=
             (target_transition?4u:60u)))) {
      factory=g_worker_catalog_factory;
      factory_shader_generation=*g_offline_shader_pack;
      g_worker_catalog_factory_last_attempt=source_sequence;
    }
  }
  if(factory) {
    try {
      auto verified=built_in_source ?
          BuildAutomaticOriginalOwnerCatalogForFrame(host,source_snapshot) :
          (*factory)(host);
      if(verified && verified->device==&host) {
        // A source Present may advance during GPU asset loading; keep
        // stale-frame detection separate from the atomically checked
        // material factory generation and shader-bank owner.
        {
          std::lock_guard lock(g_mutex);
          // The built-in archive owner is persistent, not a draw witness.
          // Keep it if loading spans a Present; actual replay still requires
          // a fresh source contract and an exact mailbox epoch.
          if(!verified->prepare_live_original_draws &&
             (g_frames_for_native.MissedSinceTake() ||
              !g_frames_for_native.Peek() ||
              g_frames_for_native.Peek()->sequence!=source_sequence))
            verified.reset();
        }
        // If the factory already authenticated the original GPU material
        // and shader/pass ownership, source original Xbox models can now be
        // loaded automatically from the exact user's game installation.
        // The archive reader validates the pinned USA index SHA and models
        // BEFORE starting async I/O. Only model hashes carried by the
        // source-verified owner witnesses will be queued for GPU upload.
        if(verified && !verified->source_models && verified->direct_gpu) {
          // Retain authenticated streamed model buffers when the factory
          // refreshes the source material catalogue on the SAME GPU device.
          if(owner_catalog && owner_catalog->source_models &&
             owner_catalog->direct_gpu==verified->direct_gpu &&
             owner_catalog->source_models->UsesGpuBackend(
                 verified->direct_gpu->OriginalModelUploader())) {
            auto completed=std::make_shared<VerifiedWorkerEorOwnerCatalog>(
                *verified);
            completed->source_models=owner_catalog->source_models;
            verified=std::move(completed);
          }
        }
        if(verified && !verified->source_models && verified->direct_gpu) {
          std::filesystem::path native_root;
          {
            std::lock_guard lock(g_mutex);
            native_root=g_original_game_asset_root;
          }
          if(!native_root.empty()) {
            try {
              const auto archives=source::FindGraphicsArchives(native_root);
              if(!archives || archives->streams.empty())
                throw std::invalid_argument("Original indexed USA ARC family is incomplete");
              auto archive_models=std::make_unique<world::ArchiveModelSource>(
                  archives->index,archives->models);
              auto completed=std::make_shared<VerifiedWorkerEorOwnerCatalog>(*verified);
              if(!completed->source_material_candidates) {
                auto candidates=std::make_shared<world::OriginalMaterialCandidateIndex>();
                candidates->LoadFromOriginalXboxArchive(archives->index,archives->models);
                completed->source_material_candidates=std::move(candidates);
              }
              completed->source_models=std::make_shared<world::NativeWorldStream>(
                  std::move(archive_models),
                  verified->direct_gpu->OriginalModelUploader(),
                  std::vector<world::LodTier>{});
              verified=std::move(completed);
            } catch(const std::exception&) {
              // Reject incomplete/corrupt original ARC data; never substitute a converted cache.
            }
          }
        // Preload a bounded reverse lookup of original MODELS.ARC surface records
        // and indexed source texture hashes. The owner's source
        // index uses an independently verified USA INDEX layout: Models
        // (4174) and Textures (6669) resource hashes, offsets and sizes
        // match the independently SHA-pinned USA index used by
        // ArchiveModelSource. It is a prefetch HINT, not a Draw witness.
        if(verified && verified->source_models &&
           !verified->source_material_candidates) {
          if(owner_catalog && owner_catalog->source_material_candidates &&
             owner_catalog->source_models==verified->source_models &&
             owner_catalog->direct_gpu==verified->direct_gpu) {
            auto completed=std::make_shared<VerifiedWorkerEorOwnerCatalog>(*verified);
            completed->source_material_candidates=owner_catalog->source_material_candidates;
            verified=std::move(completed);
          }
          else {
            std::filesystem::path native_root;
            {
              std::lock_guard lock(g_mutex);
              native_root=g_original_game_asset_root;
            }
            if(!native_root.empty()) {
              try {
                const auto archives=source::FindGraphicsArchives(native_root);
                if(!archives || archives->streams.empty())
                  throw std::invalid_argument("Original indexed USA ARC family is incomplete");
                auto candidates=std::make_shared<world::OriginalMaterialCandidateIndex>();
                candidates->LoadFromOriginalXboxArchive(archives->index,archives->models);
                auto completed=std::make_shared<VerifiedWorkerEorOwnerCatalog>(*verified);
                completed->source_material_candidates=std::move(candidates);
                verified=std::move(completed);
              } catch(const std::exception&) {
                // Incomplete original archive metadata cannot authorize a Draw.
              }
            }
          }
        }
        // A source loader may return the same immutable catalogue on
        // successive 60-frame polls: do not discard expensive Vulkan PSOs
        // unless real owner/LOD/texture residency changed. Otherwise
        // publish only if the previously observed catalogue generation
        // has not been replaced while our factory compiled resources.
        if(verified && verified!=owner_catalog) {
          // World shaders/texture SRVs and their Diligent PSOs can still
          // be referenced by the prior async Vulkan frame. The factory's
          // updated private asset catalogue is NOT a Vulkan completion
          // fence. Flush and wait on this exact original shared worker
          // device before allowing replacement to release any old
          // shader/mesh/texture generations. If the device is lost,
          // retain the old source owner rather than risk a use-after-free.
          if(owner_catalog) {
            if(!host.context())return Result::kNotReady;
            host.context()->Flush();
            host.context()->WaitForIdle();
          }
        }
        if(verified && verified!=owner_catalog &&
           InstallVerifiedWorkerEorOwnerCatalogInternal(
               std::move(verified),&factory,
               &*factory_shader_generation,&owner_catalog)) {
          std::lock_guard lock(g_mutex);
          if(g_worker_catalog_factory==factory &&
             g_offline_shader_pack &&
             g_offline_shader_pack->shaders==factory_shader_generation->shaders &&
             g_offline_shader_pack->effects==factory_shader_generation->effects &&
             g_offline_shader_pack->reflection==factory_shader_generation->reflection &&
             g_offline_shader_pack->samplers==factory_shader_generation->samplers &&
             g_offline_shader_pack->virtual_ids==factory_shader_generation->virtual_ids)
            owner_catalog=g_worker_owner_catalog;
        }
      }
    } catch (...) {
      // A failed original archive/material resolver cannot bring down
      // the PPC guest or submit a partial world-only Vulkan image.
    }
  }
  // Source-derived texture hashes independently identify potential
  // archived mesh/material SURFACES even before a complete GPU witness
  // exists. Request only a narrowly bounded candidate set per live
  // original EoR Draw; all subsequent guest VB/IB/effect/PSO validation
  // remains unchanged. This unblocks on-demand city-model I/O instead of
  // requiring a manually installed list of thousands of model hashes.
  if(owner_catalog && owner_catalog->source_models &&
     owner_catalog->source_material_candidates &&
     owner_catalog->direct_gpu &&
     owner_catalog->source_models->UsesGpuBackend(
         owner_catalog->direct_gpu->OriginalModelUploader())) {
    try {
      std::set<uint32_t> candidate_hashes;
      using PrefetchKey=std::pair<uint16_t,std::array<uint32_t,16>>;
      std::set<PrefetchKey> seen_texture_sets;
      for(const auto& call:source_snapshot->calls) {
        const auto& shader=call.original_engine_shader_method;
        if(!shader || !shader->original_shader_method_vtable_verified ||
           !shader->original_pass_vs_ps_xdk_binding_verified ||
           !shader->original_pass_sampler_slots_verified ||
           !shader->original_pass_live_texture_objects_present ||
           !call.observed_live_eor_effect_pass ||
           !call.observed_live_vertex_shader_header ||
           !call.observed_live_pixel_shader_header ||
           !call.observed_live_pixel_shader_header->pixel_sampling ||
           !call.observed_vs_matrices)
          continue;
        // Unique material *ownership* still requires full source evidence,
        // but an ambiguous shared city texture is permitted to prefetch
        // a small, rotating batch of REAL original model archive records.
        // Do not starve first-frame GPU mesh residency when >12 models
        // share exactly the same texture(s).
        // Prefetch only complete archive identities for actual shader
        // sampled slots. This optional hint cannot authorize a Draw.
        // Runtime images and unresolved keys still require the live path.
        const auto archive=SelectOriginalSampledArchiveKeys(call.original_pixel_texture_keys,
            call.observed_live_pixel_shader_header->pixel_sampling->sampled_slots);
        if(!archive)continue;
        const auto& keys=archive->keys;
        const auto mask=archive->mask;
        // The original archive lookup is immutable; repeated texture sets
        // on adjacent depth/color/material passes must not repeat the same
        // rotating page search. Keep all original page and owner limits.
        if(!seen_texture_sets.emplace(mask,keys).second)continue;
        const auto candidates=
            owner_catalog->source_material_candidates->
                PrefetchLiveSurfaceCandidatesPage(
                    keys,mask,static_cast<size_t>(source_sequence/60u),12);
        for(const auto& candidate:candidates) {
          if(candidate_hashes.size()>=96)break;
          candidate_hashes.insert(candidate.original_model_hash);
        }
        if(candidate_hashes.size()>=96)break;
      }
      if(candidate_hashes.size()<=96 && !candidate_hashes.empty()) {
        const std::vector<uint32_t> requests(
            candidate_hashes.begin(),candidate_hashes.end());
        owner_catalog->source_models->RequestSourceVerifiedModels(requests);
      }
    } catch (...) {
      // An optional original archive texture prefetch hint cannot
      // authorize or reject a genuine shader/material GPU Draw.
    }
  }
  // Request authentic world-model GPU residency for ONLY those source
  // catalog owners whose original XDK device/shader/declaration/target
  // bindings agree with this Present. The request is asynchronous: an
  // unavailable model never authorizes a partial Vulkan image, but can
  // become resident before a later exact Draw. Do NOT request every one
  // of the original 4174 world models on each frame.
  if(owner_catalog &&
     (owner_catalog->request_source_models || owner_catalog->source_models) &&
     !owner_catalog->verified_candidates.empty()) {
    try {
      // One indexed lookup per source Draw instead of O(catalog * Draws)
      // repeated scanning during every original 60/165-FPS Present.
      // Without an exact live effect/pass, shader objects alone are not
      // sufficient to select resident model candidates.
      using SourcePassKey=std::array<uint32_t,8>;
      std::set<SourcePassKey> active_source_passes;
      for(const auto& call:source_snapshot->calls) {
        if(!call.observed_vs_matrices ||
           !call.observed_live_eor_effect_pass)continue;
        const auto x=native::ResourcesAtDraw(*call.observed_vs_matrices);
        active_source_passes.insert(SourcePassKey{
            x.device,x.vertex_declaration,x.vertex_shader,x.pixel_shader,
            x.rt0,x.depth,call.observed_live_eor_effect_pass->effect_hash,
            call.observed_live_eor_effect_pass->pass_index});
      }
      std::vector<uint32_t> relevant;
      relevant.reserve(owner_catalog->verified_candidates.size());
      for(const auto& candidate:owner_catalog->verified_candidates) {
        if(!candidate.original_guest_resource_to_material_mapping_verified)
          continue;
        const auto& original=std::visit([](const auto& sub)
            ->const native::VerifiedDrawSource& {return sub.native_draw;},
            candidate.original_source_submission);
        if(!original.original_model_hash ||
           !original.engine_draw_verified ||
           !original.mesh_material_verified)
          continue;
        const auto& expected=candidate.original_resources;
        if(active_source_passes.contains(SourcePassKey{
               expected.device,expected.vertex_declaration,
               expected.vertex_shader,expected.pixel_shader,
               expected.rt0,expected.depth,original.original_effect_hash,
               original.original_pass_index}))
          relevant.push_back(original.original_model_hash);
      }
      std::sort(relevant.begin(),relevant.end());
      relevant.erase(std::unique(relevant.begin(),relevant.end()),relevant.end());
      if(!relevant.empty()) {
        if(owner_catalog->source_models) {
          if(!owner_catalog->direct_gpu ||
             !owner_catalog->source_models->UsesGpuBackend(
                 owner_catalog->direct_gpu->OriginalModelUploader()))
            return Result::kNotReady;
          owner_catalog->source_models->RequestSourceVerifiedModels(relevant,true);
        } else owner_catalog->request_source_models(relevant);
      }
    } catch (...) {
      return Result::kNotReady; // a failed source I/O request is not a Draw
    }
  }
  // Advance real source model GPU uploads on this sole Vulkan worker.
  // Merely queueing model hashes on an I/O thread never creates resident
  // position/index/attribute buffers needed by DrawIndexed.
  if(owner_catalog) {
    try {
      if(owner_catalog->source_models) {
        if(!owner_catalog->direct_gpu)return Result::kNotReady;
        AdvanceOriginalMeshUploads(*owner_catalog->source_models,*owner_catalog->direct_gpu);
      } else if(owner_catalog->advance_source_model_uploads)
        owner_catalog->advance_source_model_uploads();
    } catch (...) {return Result::kNotReady;}
  }
  // Source-verified GPU models are uploaded and adopted above. Build real
  // original Vulkan ShaderEffects materials only NOW, after the current
  // frame's stream tick; otherwise the material producer sees an empty
  // GPU residency table and first world Draw can never become eligible.
  // Populate newly source-authenticated material passes directly into
  // the SAME production Vulkan backend before this frame's DrawIndexed.
  // The original game can stream city textures and ShaderEffects after
  // the GPU backend is first constructed, without rebuilding the window.
  if(owner_catalog && owner_catalog->publish_original_material_passes) {
    if(!owner_catalog->direct_gpu ||
       owner_catalog->gpu.get()!=owner_catalog->direct_gpu.get())
      return Result::kNotReady;
    try {
      owner_catalog->publish_original_material_passes(
          *owner_catalog->direct_gpu,*source_snapshot);
    } catch (...) {
      return Result::kNotReady;
    }
  }
  // A source-only bootstrap deliberately has no verified material
  // owner yet. The real model I/O and GPU attribute uploads above MUST
  // run, but calling the expensive all-Draw witness resolver against an
  // empty catalog cannot produce a real scene. A later source factory
  // refresh may supply verified owners after residency and ShaderEffects
  // are ready; until then the existing renderer keeps ownership of Present.
  if(owner_catalog && owner_catalog->prepare_live_original_draws) {
    // The final source-target contract may allocate and query Vulkan.
    // This is still before mixed replay submits any Draw. Handle a failed
    // allocation or device query here rather than terminating the noexcept
    // worker. The compatibility presenter is still safe at this boundary.
    try {
      if(!host.swap_chain() || !owner_catalog->accepts_live_source)return Result::kNotReady;
      const auto& swap=host.swap_chain()->GetDesc();
      if(!owner_catalog->accepts_live_source(*source_snapshot,{swap.Width,swap.Height}))
        return Result::kNotReady;
    } catch (...) {return Result::kNotReady;}
    return ReplayVerifiedMixedOriginalFrame(host,std::move(owner_catalog),
        std::move(source_snapshot),source_sequence,independent_claimed);
  }
  if(owner_catalog && owner_catalog->verified_candidates.empty() &&
     owner_catalog->verified_font_materials.empty())
    return Result::kNotReady;
  // Original EFontShader geometry is transient by design. Route the
  // ENTIRE original Present through the mixed native Vulkan batch rather
  // than trying to disguise font glyphs as archived world-model meshes.
  const bool contains_original_font=std::any_of(
      source_snapshot->calls.begin(),source_snapshot->calls.end(),
      [](const RawDraw& call) {
        return call.original_engine_shader_method &&
          call.original_engine_shader_method->original_shader_method_guest==
              0x8266A0C0u;
      });
  if(contains_original_font) {
    if(!owner_catalog || !owner_catalog->direct_gpu ||
       owner_catalog->verified_font_materials.empty())
      return Result::kNotReady; // preserve NativeX display, never drop UI
    return ReplayVerifiedMixedOriginalFrame(
        host,std::move(owner_catalog),std::move(source_snapshot),
        source_sequence);
  }
  if(owner_catalog &&
     (!ready || ready->original_frame_sequence!=source_sequence)) {
    // The render worker, not the guest PPC Present thread, performs the
    // source-bound witness selection and retains current GPU residents.
    // This is a real new per-frame producer; no cached guest shader
    // instance from the preceding frame can be reused as an authority.
    if(owner_catalog->device!=&host || !host.swap_chain())
      return Result::kNotReady;
    const auto resident_lookup=owner_catalog->resident_lookup ?
        owner_catalog->resident_lookup :
        (owner_catalog->source_models ?
          native::VerifiedOriginalResidentLookup{
            [stream=owner_catalog->source_models](uint32_t hash) {
              return stream->ResidentShared(hash);
            }} : native::VerifiedOriginalResidentLookup{});
    if(!resident_lookup)return Result::kNotReady;
    try {
      auto frame=std::make_shared<VerifiedWorkerEorFrame>();
      frame->original_frame_sequence=source_sequence;
      frame->device=owner_catalog->device;
      frame->output=owner_catalog->output;
      frame->witnesses=owner_catalog->verified_candidates;
      frame->gpu=owner_catalog->gpu;
      frame->owner_catalog=owner_catalog;
      if(!InstallVerifiedWorkerEorFrameWithResidents(
             std::move(frame),resident_lookup))
        return Result::kNotReady;
    } catch (...) {
      return Result::kNotReady; // no Vulkan state touched
    }
    {
      std::lock_guard lock(g_mutex);
      ready=g_verified_worker_frame;
      const auto latest=g_frames_for_native.Peek();
      if(!ready || !latest || latest->sequence!=source_sequence ||
         ready->original_frame_sequence!=source_sequence ||
         ready->owner_catalog!=owner_catalog ||
         g_worker_owner_catalog!=owner_catalog ||
         g_frames_for_native.MissedSinceTake()!=0)
        return Result::kNotReady;
    }
  }
  if(!ready || source_sequence!=ready->original_frame_sequence ||
     ready->device!=&host || !host.swap_chain())
    return Result::kNotReady;
  const auto& desc=host.swap_chain()->GetDesc();
  if(desc.Width!=ready->output.backbuffer.width ||
     desc.Height!=ready->output.backbuffer.height)
    return Result::kNotReady; // resize requires a fresh exact source frame
  std::vector<const model::UploadedOriginalModel*> residents;
  try {
    residents.reserve(ready->residents.size());
    for(const auto& model:ready->residents)residents.push_back(model.get());
    if(ready->owner_catalog && ready->owner_catalog->direct_gpu &&
       ready->gpu.get()==ready->owner_catalog->direct_gpu.get())
      ready->owner_catalog->direct_gpu->AdoptVerifiedResidentWorldMeshes(residents);
    // Verify the ACTUAL original Draw -> guest resource -> native mesh/surface
    // correspondence, paired shader effects and real original SPIR-V BEFORE
    // the worker opens a Vulkan render target. This does not infer an EoR
    // model from LR, a shader hash or an adjacent XDK texture.
    if(!ValidateOriginalCommandTimeline(*source_snapshot) ||
       !ready->gpu->CanReplayOriginalXdkTimeline(*source_snapshot))
      return Result::kNotReady;
    const auto source=native::ResolveCapturedResourceDraws(
        *source_snapshot,ready->witnesses,residents);
    if(source.size()!=source_snapshot->calls.size())
      return Result::kNotReady;
    // HEORVRT1 is a real source-program bank, NOT automatically a
    // live XDK shader-object identity. Refuse any Draw without TWO exact
    // original ShaderContainer header proofs, obtained from a separately
    // source-verified object->header ABI and sampled at this Draw.
    // Comparison is performed before creating any host GPU state.
    if(ready->virtual_ids) {
      for(size_t i=0;i<source.size();++i) {
        const auto& guest=source_snapshot->calls[i];
        const auto& draw=source[i];
        if(!guest.observed_vs_matrices ||
           !draw.original_live_vertex_shader_header ||
           !draw.original_live_pixel_shader_header)
          return Result::kNotReady;
        const auto& live=*guest.observed_vs_matrices;
        const auto recovered_effect=aot::ResolveOriginalLiveEorEffectPass(
            *ready->virtual_ids,*ready->effects,
            *draw.original_live_vertex_shader_header,
            *draw.original_live_pixel_shader_header,
            live.original_vs_guest_object,live.original_ps_guest_object,
            source_snapshot->sequence,static_cast<uint32_t>(i));
        if(!recovered_effect || !guest.observed_live_eor_effect_pass ||
           guest.observed_live_eor_effect_pass->effect_hash!=
               recovered_effect->effect_hash ||
           guest.observed_live_eor_effect_pass->pass_index!=
               recovered_effect->pass_index ||
           recovered_effect->effect_hash!=draw.original_effect_hash ||
           recovered_effect->pass_index!=draw.original_pass_index ||
           !aot::MatchesOriginalLiveXdkShaderSource(
                *ready->virtual_ids,*draw.original_live_vertex_shader_header,
                live.original_vs_guest_object,aot::Stage::Vertex,
                draw.vertex_source_sha256,source_snapshot->sequence,
                static_cast<uint32_t>(i)) ||
           !aot::MatchesOriginalLiveXdkShaderSource(
                *ready->virtual_ids,*draw.original_live_pixel_shader_header,
                live.original_ps_guest_object,aot::Stage::Pixel,
                draw.pixel_source_sha256,source_snapshot->sequence,
                static_cast<uint32_t>(i)))
          return Result::kNotReady;
      }
    }
    const auto bound=native::BindVerifiedGeometryDraws(
        source,residents,*ready->effects);
    if(bound.size()!=source.size())return Result::kNotReady;
    for(const auto& draw:bound) {
      if(!ready->shaders->Find(draw.vertex_source_sha256,aot::Stage::Vertex) ||
         !ready->shaders->Find(draw.pixel_source_sha256,aot::Stage::Pixel))
        return Result::kNotReady;
      // Both stages must refer to genuine original USA source program
      // identities when the independently archived HEORSMP1 is loaded.
      // Zero-sampler originals have explicit sentinel records; absence
      // never means that the host may bind an invented blank texture.
      // This validates original source identity without equating an
      // EoR XDK register to an unrelated Xenos fetch constant.
      if(ready->samplers &&
         (!ready->samplers->Find(draw.vertex_source_sha256,
                               aot::Stage::Vertex) ||
          !ready->samplers->Find(draw.pixel_source_sha256,
                               aot::Stage::Pixel)))
        return Result::kNotReady;
    }
  } catch (...) {
    // Pure source/ownership preflight has not touched Diligent.
    // Preserve the normally visible NativeX presentation on rejection.
    return Result::kNotReady;
  }
  // Release the read-only preview so the completed mailbox's exact
  // sequence Take can move the original frame without extra ownership.
  source_snapshot.reset();
  try {
    // This is the REAL sole Vulkan render worker. The final exact-sequence
    // claim is repeated atomically inside ReplayNextVerifiedPpcFrame; a
    // racing newer guest Present can never render with this old EoR owner.
    bool reached_gpu=false;
    const bool submitted=ReplayNextVerifiedPpcFrame(
        ready->witnesses,ready->output,residents,
        *ready->shaders,*ready->effects,*ready->reflection,*ready->gpu,
        source_sequence,&reached_gpu);
    // Safe preflight loss, disabled capture and a newer mailbox frame
    // MUST preserve the visible NativeX frame. Never black-screen a
    // clean rejection; only suppress fallback if native GPU work began.
    if(submitted) {
      g_eor_ready_backbuffers.fetch_add(1,std::memory_order_relaxed);
      return Result::kBackbufferReady;
    }
    if(reached_gpu) {
      g_eor_gpu_failures.fetch_add(1,std::memory_order_relaxed);
      return Result::kFailedAfterGpu;
    }
    return Result::kNotReady;
  } catch (...) {
    // An exception after potential GPU state changes cannot fall back to
    // a competing NativeX composite on the same Vulkan backbuffer.
    g_eor_gpu_failures.fetch_add(1,std::memory_order_relaxed);
    return Result::kFailedAfterGpu;
  }
}
#endif // legacy shared worker callback
}  // namespace hulk::eor::xdk
