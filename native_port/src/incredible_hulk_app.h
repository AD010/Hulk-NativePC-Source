// incredible_hulk - ReXGlue Recompiled Project
//
// Customize your app by overriding virtual hooks from rex::ReXApp.

#pragma once

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <stdexcept>

#include "assets_locator.h"
#include "eor_spirv_bank.h"
#include "eor_source_pack_paths.h"
#include "eor_xdk_hook_bridge.h"
#include "eor_effect_catalog.h"
#include "eor_shader_reflection.h"
#include "eor_live_projection.h"
#include "eor_original_shader_samplers.h"
#include "eor_original_virtual_shader_identity.h"
#include "native_pc_save_path.h"
#include "native_pc_options_store.h"
#include "native_pc_save_format.h"
#include "native_pc_save_recovery.h"
#include "native_gpu_autodiag.h"
#if !defined(HULK_EOR_ONLY)
#include "pc_menu.h"
#endif

#include <rex/rex_app.h>
#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/system/xmemory.h>
#if defined(HULK_EOR_EMBEDDED_GUEST_SYNC)
#include <windows.h>
extern "C" rex::system::IGraphicsSystem* hulk_create_embedded_guest_sync();
#endif

namespace hulk {
void InstallCrashReport();  // crash_report.cpp
const char* BuildSourceRevision() noexcept; // main.cpp owns the revision macro
#if defined(HULK_NATIVE_X_LINKED)
#if defined(HULK_EOR_ONLY)
bool EorInitialize(rex::system::IGraphicsSystem* graphics, rex::ui::Window* window,
                       const std::filesystem::path& cache,
                       const std::filesystem::path& source_root);
#else
bool NativeXInitialize(rex::system::IGraphicsSystem* graphics, rex::ui::Window* window,
                       const std::filesystem::path& cache,
                       const std::filesystem::path& source_root);
#endif
#endif
}  // namespace hulk

class IncredibleHulkApp : public rex::ReXApp {
 public:
  using rex::ReXApp::ReXApp;

  static std::unique_ptr<rex::ui::WindowedApp> Create(
      rex::ui::WindowedAppContext& ctx) {
    return std::unique_ptr<IncredibleHulkApp>(new IncredibleHulkApp(ctx, "incredible_hulk",
        PPCImageConfig));
  }

  // Override virtual hooks for customization:
  // void OnPostInitLogging() override {}
  // ReXGlue's Xenos plugin supplies GPU command synchronization and fences.
  // When NativeXRenderer validates the Hulk profile, Vulkan owns host drawing.
  void OnPreSetup(rex::RuntimeConfig& config) override {
    REXLOG_INFO("[HULK/BUILD] source={}",hulk::BuildSourceRevision());
#ifdef _WIN32
    // Capture startup exceptions before the SDK constructs the runtime.
    // OnPostSetup reinstalls the filter after SDK exception initialization.
    hulk::InstallCrashReport();
#endif
#if defined(_WIN32) && defined(HULK_NATIVE_X_LINKED)
    // SDK SetupPresentation calls OnPreSetup BEFORE OnFinalizePaths.
    // Choose the sole native renderer before the SDK can allocate its own
    // presentation resources, including with stale user configuration.
    rex::cvar::SetFlagByName("hulk_eor_vulkan_replay","true");
    rex::cvar::SetFlagByName("hulk_eor_exclusive_vulkan","true");
#if !defined(HULK_EOR_ONLY)
    rex::cvar::SetFlagByName("native_x_renderer","false");
#endif
#endif
#if defined(HULK_EOR_EMBEDDED_GUEST_SYNC)
    config.graphics.reset(hulk_create_embedded_guest_sync());
    config.gpu_plugin.clear();
#elif defined(HULK_EOR_ONLY)
    // A stale configuration must not select another GPU plugin while
    // the EoR host is the sole renderer. The pinned xenos plugin is
    // used only for provider-free guest synchronization.
    config.gpu_plugin = "xenos";
#else
    if (config.gpu_plugin.empty()) config.gpu_plugin = "xenos";
#endif
  }
  // This is a directly launchable Windows game, not a PowerShell project.
  // The one TOML is loaded in SetupEnvironment before OnFinalizePaths runs.
  // A user-specified game_data_root therefore overrides portable discovery.
  std::optional<rex::PathConfig> OnFinalizePaths(
      const rex::PathConfig& defaults,
      std::function<void(rex::PathConfig)> resume) override {
    (void)resume;
    auto paths = defaults;
#if defined(_WIN32) && defined(HULK_NATIVE_X_LINKED)
    // Retail Windows starts only the independent EoR presenter. Old
    // installed TOMLs may still request the compatibility renderer;
    // enforce the new policy BEFORE either SDK presenter is created.
    rex::cvar::SetFlagByName("hulk_eor_vulkan_replay","true");
    rex::cvar::SetFlagByName("hulk_eor_exclusive_vulkan","true");
#if !defined(HULK_EOR_ONLY)
    rex::cvar::SetFlagByName("native_x_renderer","false");
#endif
    if(!rex::cvar::Query<bool>("hulk_eor_vulkan_replay") ||
       !rex::cvar::Query<bool>("hulk_eor_exclusive_vulkan")
#if !defined(HULK_EOR_ONLY)
       || rex::cvar::Query<bool>("native_x_renderer")
#endif
       ) {
      REXLOG_ERROR("[HULK/EOR-STARTUP] independent Windows renderer policy rejected");
      app_context().RequestDeferredQuit();
      return std::nullopt;
    }
#if !defined(HULK_EOR_ONLY)
    const bool replay=rex::cvar::Query<bool>("hulk_eor_vulkan_replay");
    const bool exclusive=rex::cvar::Query<bool>("hulk_eor_exclusive_vulkan") ||
        (replay && !rex::cvar::Query<bool>("native_x_renderer"));
    if(exclusive) {
      if(!replay) {
        REXLOG_ERROR("[HULK/EOR-STARTUP] exclusive Vulkan requires EoR replay");
        app_context().RequestDeferredQuit();
        return std::nullopt;
      }
      rex::cvar::SetFlagByName("hulk_eor_exclusive_vulkan","true");
      rex::cvar::SetFlagByName("native_x_renderer","false");
      if(!rex::cvar::Query<bool>("hulk_eor_exclusive_vulkan") ||
         rex::cvar::Query<bool>("native_x_renderer")) {
        REXLOG_ERROR("[HULK/EOR-STARTUP] cannot honor explicit independent renderer selection");
        app_context().RequestDeferredQuit();
        return std::nullopt;
      }
      REXLOG_WARN("[HULK/EOR-STARTUP] explicit independent Vulkan; no NativeX presentation fallback; full frame not yet verified");
    }
#endif // legacy compatibility selection
#endif
#ifdef _WIN32
    // Windows Documents is the only retail Hulk save namespace.
    // Ignore the retired compatibility preference from old configurations.
    {
      rex::cvar::SetFlagByName("hulk_native_pc_saves","true");
      try {
        const auto folder=hulk::save::WindowsSaveFolder();
        if (!folder || folder->empty())
          throw std::runtime_error("Windows Documents folder unavailable");
        const auto root=*folder/"NativePC"/"SavedGames";
        std::error_code ec;
        std::filesystem::create_directories(root,ec);
        if (ec || !std::filesystem::is_directory(root,ec) || ec)
          throw std::runtime_error("Native Documents save directory unavailable");
      } catch(const std::exception& error) {
        REXLOG_ERROR("[HULK/SAVE-ROOT] startup refused; native save location unavailable: {}",error.what());
        app_context().RequestDeferredQuit();
        return std::nullopt;
      }
    }
#endif
    // Use the actual resolved config path, not a guessed executable folder.
    native_pc_config_ = paths.config_path;
    hulk::options::SetLiveConfigPath(native_pc_config_);
#if defined(HULK_EOR_ONLY)
    // Older installations must not keep the retired 720p / upscaling
    // switches. The SDK has already loaded them; native startup ignores
    // the retired presentation path, and the next launch sees clean TOML.
    std::error_code migration_error;
    if(std::filesystem::is_regular_file(native_pc_config_,migration_error) &&
       !hulk::options::RemoveRetiredDisplayOptions(native_pc_config_)) {
      REXLOG_WARN("[HULK/CONFIG] unable to safely migrate existing renderer keys; original TOML preserved");
    }
#endif
    // HULK/PCMENU-CONFIG-LATE: F10 may already exist when this callback
    // runs. The dialog now holds a live reference to this resolved path.
    std::error_code config_error;
    REXLOG_INFO("[HULK/PCMENU-CONFIG] final_path_ready={} regular={}",
                !native_pc_config_.empty(),
                std::filesystem::is_regular_file(native_pc_config_, config_error));
    // The SDK has loaded incredible_hulk.toml by this point. If its asset
    // path is absent or stale, Windows opens the native file picker once.
    const auto configured_root=rex::cvar::Query<std::string>("game_data_root");
    const std::filesystem::path configured_path(
        std::u8string(configured_root.begin(),configured_root.end()));
    const hulk::assets::AssetDiscoveryServices asset_services{
      [](std::string_view name,std::string_view value) {
        return rex::cvar::SetFlagByName(name,value);
      },
      [](bool warning,std::string_view message) {
        if(warning) { REXLOG_WARN("{}",message); }
        else { REXLOG_INFO("{}",message); }
      }};
    const auto game = hulk::assets::LocateOrSelectGameData(
        configured_path,paths.game_data_root,paths.config_path,asset_services);
    if (!game) {
      // Canceling the system file picker exits normally, rather than showing
      // the misleading "--game_data_root was not provided" ReXGlue error.
      app_context().RequestDeferredQuit();
      return std::nullopt;
    }
    paths.game_data_root = *game;
#ifdef _WIN32
    {
      try {
        const auto folder=hulk::save::WindowsSaveFolder();
        if(!folder)throw std::runtime_error("Windows Documents unavailable");
        const auto save_root=*folder/"NativePC"/"SavedGames";
        // Only explicit recovery of this port's own native Documents slot.
        // Never scan profile_root, Xenia user_data_root or game archives
        // for progress. A new installation starts with a new game.
        if(const char* restore=std::getenv("HULK_RESTORE_NATIVE_PROGRESS");
           restore && restore[0]=='1' && restore[1]=='\0') {
          const auto result=hulk::save::format::RecoverNativeXboxSlot(save_root);
          REXLOG_INFO("[HULK/SAVE-RECOVERY] pre-mount explicit native recovery result={}",
                      static_cast<unsigned>(result));
        }
        REXLOG_INFO("[HULK/SAVE-ROOT] native Documents only; no automatic legacy import");
      } catch(const std::exception& error) {
        REXLOG_ERROR("[HULK/SAVE-ROOT] {}",error.what());
        app_context().RequestDeferredQuit();
        return std::nullopt;
      }
    }
#endif
    eor_original_game_root_=*game;
    return paths;
  }
  // void OnLoadXexImage(std::string& xex_image) override {}
  // Developer aid (not in release builds): HULK_DUMP_IMAGE=<file> writes the loaded game image (from image_base) to that file, for
  // tools/find_missing_funcs.py, which looks for functions reached only through pointers.
  void OnPostLoadXexImage() override {
#if defined(HULK_DEV_TOOLS)
    const char* out = std::getenv("HULK_DUMP_IMAGE");
    if (!out || !*out) return;
    const uint8_t* image = runtime()->memory()->TranslateVirtual(PPCImageConfig.image_base);
    if (FILE* f = std::fopen(out, "wb")) {
      std::fwrite(image, 1, PPCImageConfig.image_size, f);
      std::fclose(f);
    }
#endif
  }
#if defined(_WIN32) && defined(HULK_NATIVE_X_LINKED)
  bool ConstructRuntime(const rex::PathConfig& paths) override {
    // The SDK calls OnPostSetup before LaunchModule. Return its normal setup
    // failure here so guest code cannot start on a different presenter.
    if(!rex::ReXApp::ConstructRuntime(paths) || exclusive_start_failed_)return false;
#if defined(HULK_EOR_EMBEDDED_GUEST_SYNC)
    // Check the actual process after SDK setup, not just PE imports or
    // archive filenames. A stale DLL on PATH must not silently rescue
    // the experimental provider-free synchronization path.
    if(GetModuleHandleW(L"rexgpu-xenos.dll") ||
       GetModuleHandleW(L"rexgpu-xenosd.dll") ||
       GetModuleHandleW(L"rexgpu-xenosrd.dll")) {
      REXLOG_ERROR("[HULK/EMBEDDED-SYNC] unexpected legacy GPU module loaded");
      return false;
    }
    REXLOG_INFO("[HULK/EMBEDDED-SYNC] runtime setup completed without legacy GPU DLL");
#endif
    return true;
  }
#endif
  // After the runtime's own exception handlers are in place (crash_report.cpp).
  void OnPostSetup() override {
    hulk::InstallCrashReport();
    hulk::InstallAutomaticGpuDiagnostics();
#if defined(_WIN32) && defined(HULK_NATIVE_X_LINKED)
#if defined(HULK_EOR_ONLY)
    // Native event voices are prepared by default. They remain muted
    // unless the original output confirms sustained silence; its first
    // real PCM buffer takes ownership back synchronously.
    native_fmod_service_=hulk::eor::xdk::StartNativeFmodUpdateService();
    REXLOG_INFO("[HULK/FMOD-NATIVE] verified event mixer ready={}",native_fmod_service_);
#else
    if(const char* opt=std::getenv("HULK_EXPERIMENTAL_NATIVE_FMOD");
       opt&&opt[0]=='1'&&opt[1]=='\0'){
      native_fmod_service_=hulk::eor::xdk::StartNativeFmodUpdateService();
      REXLOG_INFO("[HULK/FMOD-NATIVE] experimental mixer ready={}",native_fmod_service_);
    }
#endif
#endif
    // Retail PC saves are reference inputs for offline format analysis only.
    // Do not open another game's save file during normal Windows startup.
    // Load only OWNER-generated original USA ShaderEffects inputs.
    // Three independent source artifacts are needed by ReplayAotScene:
    // SPIR-V source digests, actual effect/pass ownership, and full VS/PS
    // constant layouts. Loading one does NOT authorize rendering.
    // Existing private converters accept --private-output; the paths below
    // are the local cache destinations, never files published in source.
    if (runtime()) {
      const auto offline = hulk::eor::source::ResolvePackRoot(
          runtime()->cache_root(),native_pc_config_.parent_path());
      eor_source_pack_root_=offline;
      REXLOG_INFO("[HULK/EOR-SOURCE-PACK] selected={} complete_files={}",
                  offline.string(),hulk::eor::source::HasCompletePack(offline));
      // Accept both the established private runtime filenames and the
      // exact HEOR* filenames in the owner's archived metadata ZIP.
      // The file parsers verify binary magic, count and unique SHA IDs.
      // Keep the canonical generated name authoritative if both exist.
      const auto source_file=[&](const char* canonical,
                                 const char* archived) {
        const auto original=offline/canonical;
        std::error_code ec;
        if(std::filesystem::is_regular_file(original,ec) && !ec)
          return original;
        return offline/archived;
      };
      const auto private_bank=source_file(
          "hulk_shader_bank.bin","HEORSPV1.bin");
      const auto private_effects=source_file(
          "hulk_effect_ledger.bin","HEORMAT2.bin");
      const auto private_reflection=source_file(
          "hulk_shader_reflection.bin","HEORREF1.bin");
      const auto private_samplers=source_file(
          "hulk_sampler_bank.bin","HEORSMP1.bin");
      const auto private_virtual=source_file(
          "hulk_shader_virtual_fingerprints.bin","HEORVRT1.bin");
      std::error_code error;
      if (std::filesystem::is_regular_file(private_bank, error) && !error) {
        try {
          auto bank = std::make_shared<hulk::eor::aot::ShaderBank>();
          bank->Load(private_bank);
          const bool have_effects =
              std::filesystem::is_regular_file(private_effects, error) && !error;
          const bool have_reflection =
              std::filesystem::is_regular_file(private_reflection, error) && !error;
          if (have_effects && have_reflection) {
            auto effects = std::make_shared<hulk::eor::aot::EffectCatalog>();
            auto reflection = std::make_shared<hulk::eor::aot::ReflectionBank>();
            effects->Load(private_effects);
            reflection->Load(private_reflection);
            const bool have_samplers =
                std::filesystem::is_regular_file(private_samplers, error) &&
                !error;
            std::shared_ptr<hulk::eor::aot::OriginalXdkShaderSamplers>
                original_samplers;
            if(have_samplers) {
              original_samplers =
                  std::make_shared<hulk::eor::aot::OriginalXdkShaderSamplers>();
              original_samplers->Load(private_samplers);
              if(original_samplers->ShaderCount()!=bank->expected())
                throw std::invalid_argument(
                    "Original USA XDK sampler corpus does not match full "
                    "ShaderEffects source digest count");
            }
            // A partial compiled shader bank is useful for the FIRST
            // verified draw, but its ORIGINAL archive identities must
            // still equal both complete effect and reflection indexes.
            if (!effects->EffectCount() ||
                effects->ShaderCount() != bank->expected() ||
                reflection->size() != bank->expected())
              throw std::invalid_argument(
                  "Original USA EoR effect/shader/reflection identity mismatch");
            // Commit all verified dependencies together: no mixed generations
            // of private ShaderEffects are allowed in a live material pass.
            eor_effects_ = std::move(effects);
            eor_reflection_ = std::move(reflection);
            eor_samplers_ = std::move(original_samplers);
            const bool have_virtual =
                std::filesystem::is_regular_file(private_virtual,error) &&
                !error;
            if(have_virtual) {
              auto virtual_ids =
                  std::make_shared<hulk::eor::aot::OriginalVirtualShaderIdentity>();
              virtual_ids->Load(private_virtual);
              if(virtual_ids->size()!=bank->expected())
                throw std::invalid_argument(
                    "Original virtual shader identity bank does not match "
                    "complete USA ShaderEffects source digest count");
              eor_virtual_ids_ = std::move(virtual_ids);
              REXLOG_INFO("[HULK/EOR-ORIGINAL-VIRTUAL-ID] {} source keys "
                          "loaded; live guest XDK ShaderObject header "
                          "ownership not yet proven",
                          eor_virtual_ids_->size());
            }
            REXLOG_INFO("[HULK/EOR-XDK-SAMPLERS] original source shaders={} "
                        "complete={} (real XDK texture fetch owner still "
                        "requires exact engine Draw proof)",
                        eor_samplers_ ? eor_samplers_->ShaderCount() : 0u,
                        static_cast<bool>(eor_samplers_));
            REXLOG_INFO("[HULK/EOR-AOT] original pass catalog={} "
                        "shader identities={} reflection={} coherent; "
                        "live engine Draw ownership and Vulkan not enabled",
                        eor_effects_->EffectCount(), bank->expected(),
                        eor_reflection_->size());
          } else {
            REXLOG_INFO("[HULK/EOR-AOT] private effect ledger/reflection "
                        "absent; shader-only diagnostic, no native EoR Draw");
          }
          // The normal retail startup installs this preloaded bank directly,
          // bypassing InstallVerifiedSourceShaderPackFromDirectory(). Apply
          // the same source-validated clip-position authorization BEFORE the
          // immutable ShaderBank is handed to the Vulkan replay worker.
          // Without it, genuine 35507B65/pass 1 draws fail 16:10 admission
          // despite the executable proof already covered by the private test.
          if (eor_effects_ && eor_reflection_) {
            const bool scroll_projection = hulk::eor::aot::AuthorizeScrollProjection(
                *bank, *eor_effects_, *eor_reflection_);
            REXLOG_INFO("[HULK/EOR-SCROLL-PROJECTION] source=initial_load "
                        "effect=35507B65 pass=1 verified_position_program={}",
                        scroll_projection);
            const bool gameplay_projection = hulk::eor::aot::AuthorizeGameplayProjection395(
                *bank, *eor_effects_, *eor_reflection_);
            REXLOG_INFO("[HULK/EOR-GAMEPLAY-PROJECTION] effect=FDCBCFAC pass=1 verified_position_program={}",
                        gameplay_projection);
            const auto audit = hulk::eor::aot::AuthorizeOriginalCatalogProjection(
                *bank, *eor_effects_, *eor_reflection_);
            REXLOG_INFO("[HULK/EOR-PROJECTION-CATALOG] candidates={} verified={}",
                        audit.candidates, audit.verified);
          }
          eor_aot_ = std::move(bank);
          REXLOG_INFO("[HULK/EOR-AOT] verified private SPIR-V blobs={}/{} "
                      "archive_coverage={} driver_PSO=false",
                      eor_aot_->size(), eor_aot_->expected(),
                      eor_aot_->HasFullArchiveCoverage());
        } catch (const std::exception& e) {
          // Atomic source generation: a broken new catalog must not leave
          // stale shader/reflection identities eligible for GPU replay.
          eor_aot_.reset();
          eor_effects_.reset();
          eor_reflection_.reset();
          eor_samplers_.reset();
          eor_virtual_ids_.reset();
          REXLOG_WARN("[HULK/EOR-AOT] rejected private EoR source pack: {}",
                      e.what());
        }
      }
      // An AOT shader compiler is not required just to identify the
      // original live USA XDK VS/PS ShaderObject. HEORVRT1 is an
      // independently SHA-verified private metadata index; permit the
      // read-only Xenos observer to use it without any HEORSPV1, PSO,
      // uploaded model, or guess about guest->archive material ownership.
      // The worker remains locked out until the full shader pack exists.
      if(!eor_virtual_ids_) {
        // Same validated pathname selection as the complete AOT path.
        const auto private_virtual=source_file(
            "hulk_shader_virtual_fingerprints.bin","HEORVRT1.bin");
        std::error_code metadata_error;
        if(std::filesystem::is_regular_file(private_virtual,metadata_error) &&
           !metadata_error) {
          try {
            auto original =
                std::make_shared<hulk::eor::aot::OriginalVirtualShaderIdentity>();
            original->Load(private_virtual);
            if(original->size()!=5194u)
              throw std::invalid_argument(
                  "Incomplete USA HEORVRT1 original shader source census");
            eor_virtual_ids_=std::move(original);
            REXLOG_INFO("[HULK/EOR-OBSERVER] {} original USA Xenos virtual "
                        "shader identities available without SPIR-V; "
                        "no independent Vulkan Draw implied",
                        eor_virtual_ids_->size());
          } catch (const std::exception& e) {
            REXLOG_WARN("[HULK/EOR-OBSERVER] read-only private "
                        "ShaderContainer identities rejected: {}",e.what());
          }
        }
      }
      // A separate source-only HEORMAT2 catalog resolves the current
      // authentic VS+PS pair to its original ShaderEffects effect and
      // ordered pass, without requiring 5194 Vulkan modules to compile.
      // Material surfaces/texture GPU identity remain independently gated.
      if(eor_virtual_ids_ && !eor_effects_) {
        const auto original_effects=source_file(
            "hulk_effect_ledger.bin","HEORMAT2.bin");
        std::error_code ledger_error;
        if(std::filesystem::is_regular_file(original_effects,ledger_error) &&
           !ledger_error) {
          try {
            auto effects=std::make_shared<hulk::eor::aot::EffectCatalog>();
            effects->Load(original_effects);
            if(effects->PairCount()!=2597u ||
               effects->ShaderCount()!=eor_virtual_ids_->size())
              throw std::invalid_argument(
                  "USA ShaderEffects source-only original pass corpus incomplete");
            eor_effects_=std::move(effects);
            REXLOG_INFO("[HULK/EOR-OBSERVER] {} original effects ready "
                        "for live VS/PS -> effect/pass source recovery",
                        eor_effects_->EffectCount());
          } catch(const std::exception& e) {
            REXLOG_WARN("[HULK/EOR-OBSERVER] original "
                        "ShaderEffects effect catalog rejected: {}",e.what());
          }
        }
      }
    }
#if defined(HULK_NATIVE_X_LINKED)
    // Make the user's existing authentic Xbox asset root available to the
    // sole Vulkan worker; no manual model archive path/sidecar is needed.
    hulk::eor::xdk::InstallOriginalEorGameAssetRoot(eor_original_game_root_);
    if(native_fmod_service_)hulk::eor::xdk::ConfigureNativeFmodSource(eor_original_game_root_);
    // HEORCND1 is the pinned archive-only model/surface/texture prefetch
    // candidate index. Its parent is also the private AOT runtime directory:
    // the live XDK Draw observer appends only source-authenticated
    // effect:pass requests to HEORREQ1.txt there. This enables the existing
    // cumulative XenosRecomp/DXC watcher without inventing shader programs.
    const auto private_candidate_index=eor_source_pack_root_/"HEORCND1.bin";
    std::error_code candidate_index_error;
    if(std::filesystem::is_regular_file(private_candidate_index,candidate_index_error) &&
       !candidate_index_error) {
      hulk::eor::xdk::InstallOriginalEorMaterialCandidateIndexPath(
          private_candidate_index);
      REXLOG_INFO("[HULK/EOR-AOT-DEMAND] HEORCND1 authenticated path installed; "
                  "HEORREQ1={} full_archive_coverage={}",
                  (eor_source_pack_root_/"HEORREQ1.txt").string(),
                  eor_aot_ && eor_aot_->HasFullArchiveCoverage());
    } else {
      hulk::eor::xdk::InstallOriginalEorMaterialCandidateIndexPath({});
      REXLOG_WARN("[HULK/EOR-AOT-DEMAND] private HEORCND1 missing; "
                  "live incremental shader requests disabled");
    }
    if(eor_virtual_ids_) {
      const auto aliases=eor_virtual_ids_->LoadOriginalPixelDebugAliases(eor_original_game_root_);
      REXLOG_INFO("[HULK/EOR-PS-ALIASES] same_size={} relocated_or_removed_debug={} exact physical-code/metadata candidates from private USA SHADEREF.ARC",
                  aliases,eor_virtual_ids_->PixelMetadataAliasCount());
    }
    if(eor_virtual_ids_ &&
       !hulk::eor::xdk::InstallOriginalShaderCaptureIndex(
           eor_virtual_ids_,eor_effects_))
      REXLOG_WARN("[HULK/EOR-OBSERVER] USA original shader "
                  "capture index rejected at PPC Draw observer");
    // These are authentic private ShaderEffects inputs already verified
    // against matching source digest counts, not synthetic GPU material
    // bindings. Keep them resident for the sole Vulkan worker.
    if(eor_aot_ && eor_effects_ && eor_reflection_ &&
       !hulk::eor::xdk::InstallVerifiedSourceShaderPack(
           eor_aot_,eor_effects_,eor_reflection_,eor_samplers_,
           eor_virtual_ids_))
      REXLOG_WARN("[HULK/EOR-AOT] coherent private source pack rejected "
                  "at Vulkan worker handoff");
#if defined(HULK_EOR_ONLY)
    const bool vulkan_active = hulk::EorInitialize(
#else
    const bool vulkan_active = hulk::NativeXInitialize(
#endif
        runtime() ? runtime()->graphics_system() : nullptr,
        window(), runtime() ? runtime()->cache_root() : std::filesystem::path{},
        eor_source_pack_root_);
    if (!vulkan_active) {
#ifdef _WIN32
      if(rex::cvar::Query<bool>("hulk_eor_exclusive_vulkan")) {
        REXLOG_ERROR("[HULK/EOR-WIN32] exclusive renderer unavailable; cancelling game startup");
        exclusive_start_failed_=true;
        return;
      }
#endif
      if (const char* strict = std::getenv("HULK_REQUIRE_NATIVE_GPU");
          strict && strict[0] == '1') {
        // Native-only launches fail instead of silently reverting to EDRAM/Xenos.
        std::exit(EXIT_FAILURE);
      }
    }
#endif
  }
  // SDL3 emits window focus/minimized/restored events, but upstream ReXApp's
  // default lifecycle hooks are empty. Explicitly request a new frame after
  // Alt+Tab so an exposed window doesn't remain stuck showing the prior image.
  // This does NOT claim recovery from Vulkan DEVICE_LOST or a dead guest thread.
  void OnWindowFocusChanged(bool focused) override {
    REXLOG_INFO("[HULK/WINDOW] focus={}", focused ? "gained" : "lost");
    if (focused && window()) window()->RequestPaint();
  }
  void OnWindowMinimized() override {
    REXLOG_INFO("[HULK/WINDOW] minimized");
  }
  void OnWindowRestored() override {
    REXLOG_INFO("[HULK/WINDOW] restored; requesting host repaint");
    if (window()) window()->RequestPaint();
  }
  void OnCreateDialogs(rex::ui::ImGuiDrawer* drawer) override {
#if defined(HULK_EOR_ONLY)
    (void)drawer;
    return; // independent release uses the original EoR interface only
#else
    if(!hulk::PcDebugOverlayEnabled())return;
    pc_menu_ = hulk::CreatePcMenu(drawer, window(), native_pc_config_, [this] {
      if (window()) window()->RequestClose();
    });
    REXLOG_INFO("[HULK/PCMENU] PC settings registered on F10");
#endif
  }
  void OnShutdown() override {
#if defined(_WIN32) && defined(HULK_NATIVE_X_LINKED)
    if(native_fmod_service_){hulk::eor::xdk::StopNativeFmodUpdateService();native_fmod_service_=false;}
#endif
    // Stop new worker callbacks and discard frame ownership before the
    // original offline AOT sources are released; GPU fences remain owned by
    // the active renderer, not by the guest PPC mailbox.
#if defined(HULK_NATIVE_X_LINKED)
#ifdef _WIN32
    hulk::eor::xdk::StopExclusiveEorFrames();
#endif
#if !defined(HULK_EOR_ONLY)
    native_x_renderer::SetHulkEorPresentCallback(nullptr);
#endif
    hulk::eor::xdk::ClearVerifiedWorkerEorFrame();
    hulk::eor::xdk::ClearVerifiedSourceShaderPack();
    hulk::eor::xdk::ClearOriginalEorGameAssetRoot();
    hulk::eor::xdk::ClearOriginalShaderCaptureIndex();
#endif
    hulk::ReportAutomaticGpuDiagnostics();
    eor_reflection_.reset();
    eor_samplers_.reset();
    eor_virtual_ids_.reset();
    eor_effects_.reset();
    eor_aot_.reset();
#if !defined(HULK_EOR_ONLY)
    pc_menu_.reset();
#endif
  }
  // std::unique_ptr<rex::ui::ImGuiDialog> CreateAchievementsOverlay() override;
  // std::unique_ptr<rex::ui::AchievementNotificationDialog>
  // CreateAchievementNotificationDialog() override;
  // void OnShutdown() override {}
  // void OnConfigurePaths(rex::PathConfig& paths) override {}
 private:
#if defined(_WIN32) && defined(HULK_NATIVE_X_LINKED)
  bool exclusive_start_failed_=false;
  bool native_fmod_service_=false;
#endif
  std::shared_ptr<hulk::eor::aot::ShaderBank> eor_aot_;
  std::shared_ptr<hulk::eor::aot::EffectCatalog> eor_effects_;
  std::shared_ptr<hulk::eor::aot::ReflectionBank> eor_reflection_;
  std::shared_ptr<hulk::eor::aot::OriginalXdkShaderSamplers> eor_samplers_;
  std::shared_ptr<hulk::eor::aot::OriginalVirtualShaderIdentity> eor_virtual_ids_;
  std::filesystem::path native_pc_config_;
  std::filesystem::path eor_original_game_root_;
  std::filesystem::path eor_source_pack_root_;
#if !defined(HULK_EOR_ONLY)
  std::unique_ptr<rex::ui::ImGuiDialog> pc_menu_;
#endif
};
