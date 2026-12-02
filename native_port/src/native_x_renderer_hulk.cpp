
#if !defined(HULK_EOR_ONLY)
#include "native_x_hulk_profile.h"
#endif
#include "eor_xdk_hook_bridge.h"
#include "eor_source_pack_paths.h"

#if !defined(HULK_EOR_ONLY)
#include <native_x_renderer/native_x_renderer.h>
#endif
#include <rex/logging.h>
#include <rex/cvar.h>
#include <rex/ui/window.h>

#include <cstdlib>
#include <cmath>
#include <filesystem>
#include <memory>
#include <string>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include "eor_win32_vulkan_host.h"
#include <rex/system/interfaces/graphics.h>
#include <rex/ui/windowed_app_context.h>
#endif

// Independent GPU register observer can run while Xenos still draws a
// visible scene. This isolates XDK 6534 register/texture-state mismatches
// from native renderer output and never takes ownership of the swap chain.
#if !defined(HULK_EOR_ONLY)
REXCVAR_DEFINE_BOOL(hulk_native_x_verify_only, false, "Hulk",
                    "Use NativeX Trace/Observer while Xenos still renders (no NativeX Vulkan display)");
#endif

#ifdef _WIN32
REXCVAR_DEFINE_BOOL(hulk_eor_exclusive_vulkan,false,"Hulk/Graphics",
                    "Start with the independent Win32 EoR Vulkan presenter (requires restart)");
#endif

// HULK/GUEST-FPS-CAP: register one unique cvar in the Hulk executable.
// The SDK kernel VdSwap module must only query its current value.
REXCVAR_DEFINE_INT32(hulk_guest_swap_fps_cap, 0, "Hulk/Performance",
                     "Maximum XDK VdSwap rate, 0 means no additional pacing");

namespace hulk {
#ifdef _WIN32
void GameWindowRegisterNativeWindow(void* handle) noexcept;
#endif
#if defined(HULK_EOR_ONLY)
// The SDK still provides the original PPC/XDK synchronization ABI, but
// the game never instantiates a NativeX profile, device, worker or callback.
bool NativeXInitialize(rex::system::IGraphicsSystem* graphics,
    rex::ui::Window* window,const std::filesystem::path& cache,
    const std::filesystem::path& source_root) {
  if(!graphics || !window || graphics->has_presentation() || graphics->presenter() ||
     graphics->provider()) {
    REXLOG_ERROR("[HULK/EOR-WIN32] independent host requires provider-free guest sync and sole presentation ownership");
    return false;
  }
  using namespace eor::xdk;
  if(CompiledSourceCall(0x82880778u)!=OriginalSourceCall::Present ||
     CompiledSourceCall(0x82888C40u)!=OriginalSourceCall::ClearF ||
     CompiledSourceCall(0x8288E318u)!=OriginalSourceCall::DrawIndexedVertices) {
    REXLOG_ERROR("[HULK/EOR-WIN32] missing compiled original Draw roles");
    return false;
  }
  const auto root=source_root.empty()?eor::source::ResolvePackRoot(cache,{}):source_root;
  if(!HasVerifiedSourceShaderPack() &&
     !InstallVerifiedSourceShaderPackFromDirectory(root) &&
     !HasVerifiedOriginalShaderCaptureIndex()) {
    REXLOG_ERROR("[HULK/EOR-WIN32] startup failed: original shader identity bank unavailable");
    return false;
  }
  rex::cvar::SetFlagByName("hulk_eor_xdk_capture","true");
  if(!CaptureEnabled()) {
    REXLOG_ERROR("[HULK/EOR-WIN32] startup failed: original Draw capture disabled");
    return false;
  }
  InstallOriginalEorMaterialCandidateIndexPath(root/"HEORCND1.bin");
  auto* hwnd=window->GetNativeWindowHandle();
  if(!hwnd) {
    REXLOG_ERROR("[HULK/EOR-WIN32] startup failed: native HWND missing");
    return false;
  }
  if(!graphics->SetHostRendering(false)) {
    REXLOG_ERROR("[HULK/EOR-WIN32] startup failed: SDK synchronization-only mode rejected");
    return false;
  }
  auto host=std::make_unique<eor::gpu::EorWin32VulkanHost>();
  if(!host->Create(hwnd)) {
    REXLOG_ERROR("[HULK/EOR-WIN32] startup failed: independent Vulkan device or swapchain creation");
    return false;
  }
  auto& ui=window->app_context();
  if(!StartExclusiveEorFrames(std::move(host),[&ui](std::function<void()> task) {
       return ui.CallInUIThreadDeferred(std::move(task));
     }))return false;
  GameWindowRegisterNativeWindow(hwnd);
  REXLOG_INFO("[HULK/EOR-WIN32] independent Vulkan host initialized without NativeX renderer linkage; awaiting original frame");
  return true;
}
#else
namespace {

std::unique_ptr<nx::GameProfile> g_profile;
bool g_initialized = false;
bool g_exclusive_eor = false;

// Resource 3001 is compiled from native_port/hulk_native_x_profile.ini.
// The official standalone ZIP intentionally has no sidecar INI.
#ifdef _WIN32
std::string_view EmbeddedProfile() {
  const HMODULE module = GetModuleHandleW(nullptr);
  const HRSRC entry = module ? FindResourceW(module, MAKEINTRESOURCEW(3001), MAKEINTRESOURCEW(10)) : nullptr;
  if (!entry) return {};
  const DWORD size = SizeofResource(module, entry);
  const HGLOBAL resource = LoadResource(module, entry);
  const auto* data = resource ? static_cast<const char*>(LockResource(resource)) : nullptr;
  return data && size ? std::string_view(data, size) : std::string_view{};
}
#endif

bool ValidateProfile(const nx::GameProfile& profile) {
  if (profile.version != "2.0.6534") {
    REXLOG_ERROR(
        "[HULK/VULKAN] Unsupported XDK version: {}",
        profile.version);
    return false;
  }

  if (profile.calls.empty()) {
    REXLOG_ERROR(
        "[HULK/VULKAN] No guest GPU hooks configured");
    return false;
  }

  for (const auto& [guest, call] : profile.calls) {
    if (!nx::IsCompiledHook(guest)) {
      REXLOG_ERROR(
          "[HULK/VULKAN] Missing compiled hook "
          "0x{:08X}: {}",
          guest,
          native_x_renderer::CallName(call));
      return false;
    }
  }

  return true;
}

} // namespace

bool NativeXInitialize(
    rex::system::IGraphicsSystem* graphics,
    rex::ui::Window* window,
    const std::filesystem::path& cache,
    const std::filesystem::path& source_root) {

  if (g_initialized)
    return g_exclusive_eor || native_x_renderer::Renders();

  // A shipped release with an unverified 6534 GPU layout must not silently
  // take over the display or demand an experimental INI sidecar.
  // Keep renderer code compiled; opt in only when a validated profile exists.
  // The compatibility path may borrow the existing NativeX Vulkan worker.
  // Previously selecting only the F10 "Direct EoR Vulkan" option returned
  // here before installing any worker or Vulkan backbuffer. Keep the
  // source-gated EoR worker separate from the NativeX compatibility
  // fallback; no guest XDK memory or material proof is invented.
  const auto original_source_root=source_root.empty() ?
      hulk::eor::source::ResolvePackRoot(cache,{}) : source_root;
  bool direct_eor_requested =
      rex::cvar::Query<bool>("hulk_eor_vulkan_replay");
#ifdef _WIN32
  const bool exclusive_requested=rex::cvar::Query<bool>("hulk_eor_exclusive_vulkan");
  if(exclusive_requested && !direct_eor_requested) {
    REXLOG_ERROR("[HULK/EOR-WIN32] exclusive mode requires hulk_eor_vulkan_replay");
    return false;
  }
#endif
  if(direct_eor_requested) {
    // Reuse the app's authenticated immutable shader pack. Only attempt a
    // directory reload when startup did not already register all five banks.
    const bool available=hulk::eor::xdk::HasVerifiedSourceShaderPack() ||
        hulk::eor::xdk::InstallVerifiedSourceShaderPackFromDirectory(original_source_root);
    if(!available) {
#ifdef _WIN32
      if(exclusive_requested && !hulk::eor::xdk::HasVerifiedOriginalShaderCaptureIndex()) {
        REXLOG_ERROR("[HULK/EOR-WIN32] original shader identities unavailable for exclusive replay");
        return false;
      }
#endif
      // The app installs authentic HEORVRT1/HEORMAT2 even before DXC
      // produces its first pair. Keep the worker and source capture alive
      // so real Draws can feed HEORREQ1 and hot-adopt the resulting bank.
      // TryWorkerEorFrame still refuses all GPU replay without a verified
      // compiled pack and exact material/target ownership.
      if(hulk::eor::xdk::HasVerifiedOriginalShaderCaptureIndex()) {
        REXLOG_INFO("[HULK/EOR-WORKER] original shader identities ready; "
                    "waiting for first source-observed compiled VS/PS");
      } else {
        rex::cvar::SetFlagByName("hulk_eor_vulkan_replay","false");
        direct_eor_requested=false;
        REXLOG_WARN("[HULK/EOR-WORKER] original shader identities unavailable; "
                    "direct replay disabled for this session");
      }
    }
  }
  bool native_requested = rex::cvar::Query<bool>("native_x_renderer");
  if(!direct_eor_requested && !native_requested &&
     !rex::cvar::Query<bool>("hulk_native_x_verify_only") &&
     !rex::cvar::Query<bool>("hulk_eor_xdk_capture"))return false;

  if (!graphics || !window) {
    REXLOG_ERROR(
        "[HULK/VULKAN] Graphics system or window missing");
    return false;
  }

#ifdef _WIN32
  // This choice is made on the window thread before guest execution or
  // NativeX worker startup. Preserve the compatibility mode in existing configs.
  if(exclusive_requested) {
    using Call=native_x_renderer::Call;
    if(nx::CompiledEorCall(0x82880778u)!=Call::kPresent ||
       nx::CompiledEorCall(0x82888C40u)!=Call::kClearF ||
       nx::CompiledEorCall(0x8288E318u)!=Call::kDrawIndexedVertices) {
      REXLOG_ERROR("[HULK/EOR-WIN32] compiled source Draw roles unavailable");
      return false;
    }
    if(graphics->has_presentation() || graphics->presenter()) {
      REXLOG_ERROR("[HULK/EOR-WIN32] SDK already owns presentation; exclusive startup rejected");
      return false;
    }
    rex::cvar::SetFlagByName("hulk_eor_xdk_capture","true");
    eor::xdk::InstallOriginalEorMaterialCandidateIndexPath(original_source_root/"HEORCND1.bin");
    auto* hwnd=window->GetNativeWindowHandle();
    if(!hwnd || !eor::xdk::CaptureEnabled()) {
      REXLOG_ERROR("[HULK/EOR-WIN32] missing game window or original Draw capture");
      return false;
    }
    auto host=std::make_unique<eor::gpu::EorWin32VulkanHost>();
    if(!graphics->SetHostRendering(false) || !host->Create(hwnd)) {
      REXLOG_ERROR("[HULK/EOR-WIN32] could not start sync-only guest GPU and native swapchain");
      return false;
    }
    auto& ui=window->app_context();
    if(!eor::xdk::StartExclusiveEorFrames(std::move(host),[&ui](std::function<void()> task) {
         return ui.CallInUIThreadDeferred(std::move(task));
       })) {
      REXLOG_ERROR("[HULK/EOR-WIN32] could not bind original resources to the exclusive host");
      return false;
    }
    // Direct capture uses the generated, pinned XDK roles only. Do not
    // create or install a compatibility renderer profile in this mode.
    GameWindowRegisterNativeWindow(hwnd);
    nx::SetDirectEorHookRouting(true);
    g_exclusive_eor=true;
    g_initialized=true;
    REXLOG_INFO("[HULK/EOR-WIN32] exclusive Vulkan host initialized; awaiting original Draw sequence");
    return true;
  }
#endif

  auto candidate = std::make_unique<nx::GameProfile>();
  bool loaded = false;

  // Override only for developers analysing a specific legal XEX. The game
  // release uses its built-in, version-specific profile and needs no INI.
  if (const char* override_path = std::getenv("HULK_NATIVE_X_PROFILE");
      override_path && *override_path) {
    loaded = nx::LoadGameProfile(std::filesystem::path(override_path), *candidate);
  } else {
#ifdef _WIN32
    const auto profile_text = EmbeddedProfile();
    loaded = !profile_text.empty() &&
             nx::LoadGameProfileFromText(profile_text, *candidate);
    if (profile_text.empty()) candidate->error = "embedded RCDATA profile 3001 missing";
#else
    candidate->error = "embedded profile currently supported on Windows only";
#endif
  }

  if (!loaded) {
    REXLOG_ERROR(
        "[HULK/VULKAN] Profile validation failed: {}",
        candidate->error);
    return false;
  }

  if (!ValidateProfile(*candidate)) {
    // HULK/NATIVEX-FALLBACK-EXPLICIT: the config may request NativeX while
    // the executable lacks one of the actual PPC wrappers (build #68 Clear).
    // Do not let GPU-MODE NativeX=true be mistaken for active native drawing.
    REXLOG_ERROR(
        "[HULK/GPU-MODE] NativeX NOT ACTIVE: compiled XDK hook validation "
        "failed before renderer startup");
    return false;
  }

  if(direct_eor_requested && !native_requested) {
    // Explicit native_x_renderer=false must not silently activate the
    // compatibility renderer. The exclusive branch above is the only
    // independent Windows presentation path.
    REXLOG_ERROR("[HULK/EOR-WORKER] independent renderer requested but exclusive host not selected; refusing NativeX fallback");
    return false;
  }
  const bool verify_only = rex::cvar::Query<bool>("hulk_native_x_verify_only") &&
                           !native_requested;
  // Allow high-level XDK call capture while the known Xenos path still
  // renders: no competing Vulkan surface or PM4 redirection is installed.
  const bool eor_observer_only =
      rex::cvar::Query<bool>("hulk_eor_xdk_capture") &&
      !native_requested && !verify_only;
  if (!native_requested && !verify_only && !eor_observer_only) {
    REXLOG_INFO("[HULK/GPU-MODE] Xenos selected; optional XDK observer disabled");
    return false;
  }
  REXLOG_INFO("[HULK/GPU-MODE] NativeX={} verify_only={}",
              rex::cvar::Query<bool>("native_x_renderer"), verify_only);

  // AOT migration oracle: run exactly the verified USA XDK draw hooks while
  // Xenos remains the sole presenter. Hook raw arguments but never enter
  // NativeXRenderer, allocate host RTs, or alter the guest instruction path.
  if (eor_observer_only) {
    g_profile = std::move(candidate);
    nx::Install(g_profile.get());
    g_initialized = true;
    REXLOG_INFO("[HULK/EOR-XDK-OBSERVER] enabled for {} verified USA hooks;"
                " Xenos remains presenter, native Vulkan GPU not started",
                g_profile->calls.size());
    return false;
  }
  std::error_code error;
  std::filesystem::create_directories(cache, error);

  if (error) {
    REXLOG_ERROR(
        "[HULK/VULKAN] Cache directory error: {}",
        error.message());
    return false;
  }

  // D140's EnterLean/LeaveLean bypass StateTracker::Enter, where Hulk's
  // PM4 gap patches capture packets emitted between hooked XDK calls.
  // Keep those boundaries even with trace/observer disabled. Override old
  // user configs too; enabling diagnostics must not change command coverage.
  // Always override the on-disk value, including old user TOMLs.
  // This is a correctness requirement, not an optional performance preset.
  rex::cvar::SetFlagByName("native_x_renderer_lean_setters", "false");
  if (rex::cvar::Query<bool>("native_x_renderer_lean_setters")) {
    // Do not silently display partially captured PM4 commands if a future
    // cvar/runtime revision rejects the override. Leave Xenos as fallback.
    REXLOG_ERROR("[HULK/PM4] Unsafe D140 lean setters remain enabled; "
                 "refusing native renderer initialization");
    return false;
  }
  REXLOG_INFO("[HULK/PM4] Full setter PM4 gap capture enforced (lean OFF)");

  // HULK/EFFECTIVE-QUALITY-203: the owner log203 ran with scaling="smaa",
  // 16x AF and full CAS despite the shipped TOML asking for bilinear, 8x
  // and conservative CAS. A pre-existing user settings override may be active.
  // Only repair a renderer-invalid filter; preserve valid user choices.
  const std::string requested_scaling =
      rex::cvar::Query<std::string>("native_x_renderer_scaling");
  if (requested_scaling != "bilinear" && requested_scaling != "fsr" &&
      requested_scaling != "nis") {
    REXLOG_WARN("[HULK/QUALITY-203] Unsupported presentation scaling '{}' "
                "(SMAA is antialiasing, not a scaling filter); using bilinear",
                requested_scaling);
    rex::cvar::SetFlagByName("native_x_renderer_scaling", "bilinear");
  }
  const auto effective_post_aa =
      rex::cvar::Query<std::string>("native_x_renderer_antialiasing");
  REXLOG_INFO("[HULK/GPU-SAMPLE-BUDGET] additional post-AA={} "
              "(guest 4x MSAA unchanged; this is not a GPU load metric)",
              effective_post_aa);
  const auto effective_scaling =
      rex::cvar::Query<std::string>("native_x_renderer_scaling");
  // HULK/QUALITY-211-CAS: #211 launched with a persisted 0.90 CAS value
  // despite the official one-TOML settings UI and writer only accepting
  // 0.00..0.50. Normalize the *runtime* value BEFORE NativeX Initialize.
  // This does not mutate the user's TOML and cannot fix missing texture mips.
  const double requested_sharpness =
      rex::cvar::Query<double>("native_x_renderer_sharpness");
  if (!std::isfinite(requested_sharpness) ||
      requested_sharpness < 0.0 || requested_sharpness > 0.5) {
    const char* replacement = std::isfinite(requested_sharpness) &&
                              requested_sharpness > 0.5 ? "0.5" : "0.0";
    const bool accepted = rex::cvar::SetFlagByName(
        "native_x_renderer_sharpness", replacement);
    REXLOG_WARN("[HULK/QUALITY-211-CAS] out-of-range CAS value {}, "
                "runtime normalization requested={} accepted={}",
                requested_sharpness, replacement, accepted);
  }
  const double effective_sharpness =
      rex::cvar::Query<double>("native_x_renderer_sharpness");
  if (!std::isfinite(effective_sharpness) ||
      effective_sharpness < 0.0 || effective_sharpness > 0.5) {
    // CAS is only a presentation filter. An unmodifiable legacy CVar must
    // NEVER disable the working Vulkan renderer or force an Xenos fallback.
    REXLOG_WARN("[HULK/QUALITY-211-CAS] legacy CAS value {} remains; "
                "normalization was not accepted; keeping Vulkan active",
                effective_sharpness);
  }
  const int32_t effective_af =
      rex::cvar::Query<int32_t>("anisotropic_override");
  const int32_t effective_upload_ahead =
      rex::cvar::Query<int32_t>("native_x_renderer_upload_ahead");
  REXLOG_INFO("[HULK/QUALITY-203] effective scaling={} sharpness={:.2f} "
              "AF_override={} upload_ahead={} scene_pipeline_wait={} "
              "mip_probe={}",
              effective_scaling, effective_sharpness, effective_af,
              effective_upload_ahead,
              rex::cvar::Query<bool>("native_x_renderer_hulk_wait_scene_pipelines"),
              rex::cvar::Query<bool>("native_x_renderer_hulk_mip_probe"));
  if (effective_scaling == "bilinear" && effective_sharpness > 0.5) {
    REXLOG_WARN("[HULK/QUALITY-203] Strong full-screen CAS sharpening={} "
                "can amplify edge ringing; the packaged default is 0.18",
                effective_sharpness);
  }

  // HULK/WIDESCREEN-GUARD: NativeX can draw a different host aspect,
  // but only a verified guest camera/projection hook may widen the 3D
  // view. Hulk has no such PPC camera hook yet. Never stretch the 16:9
  // HUD, and never rewrite the game's 1280x720 output descriptors.
  if (!candidate->profile.widens_cameras &&
      rex::cvar::Query<bool>("native_x_renderer_fill_screen")) {
    rex::cvar::SetFlagByName("native_x_renderer_fill_screen", "false");
    REXLOG_WARN("[HULK/WIDESCREEN-GUARD] fill_screen disabled: Hulk USA "
                "camera/projection hook not validated; safe 16:9 fit");
  }
  REXLOG_INFO("[HULK/HOST-PIXELS] NativeX physical output render scale={} "
              "(0=auto from Vulkan swapchain); widescreen_camera_hook={}",
              rex::cvar::Query<double>("native_x_renderer_resolution_scale"),
              candidate->profile.widens_cameras);
  // The profile and its string storage must remain alive
  // while renderer worker threads are active.
  g_profile = std::move(candidate);
  nx::Install(g_profile.get());

  // HULK/PIPELINE-CACHE-203: report the real startup setting and
  // availability of a durable cache root without leaking user paths.
  // Cached shader/PSO records may eliminate repeat-visit compilation,
  // but an empty cache root deliberately falls back to normal rendering.
  REXLOG_INFO("[HULK/PIPELINE-CACHE-203] enabled={} cache_root_available={}",
              rex::cvar::Query<bool>("native_x_renderer_pipeline_storage"),
              !cache.empty());
  // NativeXRenderer owns Vulkan instance/device/surface
  // initialization through the ReXGlue host window.
  // Do not create a competing VkSurfaceKHR here.
  // The packaged Hulk defaults intentionally use guest swap pacing.
  // Direct EoR owns an entire physical frame, so this staging path must
  // use NativeX's single immediate Present (not a queued guest-swap image).
  // Keep normal NativeX pacing UNCHANGED unless the owner explicitly opts
  // into native EoR Vulkan replay in its single incredible_hulk.toml.
  const bool requested_eor = rex::cvar::Query<bool>("hulk_eor_vulkan_replay");
  if(requested_eor) {
    rex::cvar::SetFlagByName("hulk_eor_xdk_capture","true");
    rex::cvar::SetFlagByName("native_x_renderer_present_with_swaps","false");
    // The user-owned private source folder is independent of the shipped
    // binary and must contain the REAL compiled HEORSPV1, plus all four
    // authenticated USA metadata banks. A metadata-only archive is not
    // an executable shader library. Never claim native graphics readiness
    // until the complete digest-matched source pack is installed.
    // The app already installs its authenticated original HEORMAT/REF/SMP/
    // VRT catalog under eor_offline. Reuse THAT SAME private directory by
    // default: writing HEORREQ1 to eor_source while the compiler/metadata
    // lived under eor_offline silently stranded genuine game Draw requests.
    REXLOG_INFO("[HULK/EOR-WORKER] runtime source root={} complete_files={}",
                original_source_root.string(),
                hulk::eor::source::HasCompletePack(original_source_root));
    // This PRIVATE original model/surface candidate index is loaded on
    // the same Vulkan worker. It only shortlists streamed models; it is
    // never used to synthesize EoR material/PSO ownership.
    hulk::eor::xdk::InstallOriginalEorMaterialCandidateIndexPath(
        original_source_root/"HEORCND1.bin");
    if(hulk::eor::xdk::HasVerifiedSourceShaderPack())
      REXLOG_INFO("[HULK/EOR-WORKER] source-authenticated HEORSPV1 "
                  "compiled VS/PS subset and four complete original "
                  "identity metadata banks loaded; individual frames "
                  "still require 100% original Draw shader coverage");
    else
      REXLOG_WARN("[HULK/EOR-WORKER] complete original AOT shader bank "
                  "unavailable; independent EoR Draws remain gated");
  }
  const bool eor_worker_allowed = requested_eor && direct_eor_requested &&
      rex::cvar::Query<bool>("hulk_eor_xdk_capture") &&
      !rex::cvar::Query<bool>("native_x_renderer_present_with_swaps");
  if(requested_eor && !eor_worker_allowed)
    REXLOG_WARN("[HULK/EOR-WORKER] replay disabled: PPC capture or "
                "sole immediate Vulkan Present could not be selected");

  // Actual EoR source-to-native-worker rendezvous; without a verified
  // EoR material/mesh/PSO/frame bundle this is a zero-GPU fallback.
  // Must be installed BEFORE renderer worker startup and only on this
  // existing Vulkan device/swapchain (no competing presenter).
  native_x_renderer::SetHulkEorPresentCallback(
      eor_worker_allowed ? &hulk::eor::xdk::TryWorkerEorFrame : nullptr);
  native_x_renderer::Initialize(
      g_profile->profile,
      graphics,
      window,
      cache);

  // In observer-only mode NativeX's Vulkan device intentionally stays OFF.
  // Keep the PPC hooks and register tracker alive so the SDK Xenos GPU can
  // execute normal draws while Observer compares actual PM4 state.
  if (verify_only && !native_x_renderer::Renders()) {
    g_initialized = true;
    REXLOG_INFO("[HULK/VERIFY] Xenos visible, NativeX draw observer active; "
                "guest XDK={}, hook count={}; F9 trace, F11 verify",
                g_profile->version, g_profile->calls.size());
    return false;
  }

  if (!native_x_renderer::Renders()) {
    nx::Install(nullptr);
    g_profile.reset();

    REXLOG_ERROR(
        "[HULK/VULKAN] Native renderer initialization "
        "did not activate rendering");
    return false;
  }

  g_initialized = true;

  REXLOG_INFO(
      "[HULK/VULKAN] NativeXRenderer active; "
      "XDK={}, guest hooks={}",
      g_profile->version,
      g_profile->calls.size());

  if (g_profile->experimental) {
    REXLOG_INFO(
        "[HULK/VULKAN] Experimental XDK device layout; "
        "runtime correctness is not yet verified");
  }

  return true;
}

#endif // independent/legacy initialization
} // namespace hulk
