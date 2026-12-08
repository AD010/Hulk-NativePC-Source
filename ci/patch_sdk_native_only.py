#!/usr/bin/env python3
"""Configure the cloned ReXGlue SDL3 for Vulkan windowing and no physical joystick.

This patches the *vendored SDK source*: SDL_RENDER and SDL_VULKAN are forced
OFF by ReXGlue thirdparty/CMakeLists.txt, so passing -D flags is insufficient.
The guest title's XInput ABI stays present: Hulk maps Win32 keyboard/mouse to
guest XINPUT_STATE without requiring a physical SDL joystick.
"""
from pathlib import Path
import sys
import patch_sdk_hulk_thread_probe as thread_probe
import patch_sdk_hulk_world_stream_trace as stream_trace
import patch_sdk_hulk_native_signals as native_signals
from patch_sdk_hulk_fps_probe import patch_native_sync_swap_pacing

def patch_sdk(path: Path) -> None:
    source = path.read_text(encoding="utf-8-sig")
    changes = (
        ('set(SDL_RENDER OFF CACHE BOOL "" FORCE)',
         'set(SDL_RENDER ON CACHE BOOL "" FORCE)\n'
         'set(SDL_JOYSTICK OFF CACHE BOOL "" FORCE)\n'
         'set(SDL_GAMEPAD OFF CACHE BOOL "" FORCE)'),
        ('    # Linux picks X11 or Wayland at runtime, so the surface has to come from\n'
         '    # whichever driver SDL chose. Windows presenters go straight from the HWND.\n'
         '    if(UNIX)\n'
         '        set(SDL_VULKAN ON CACHE BOOL "" FORCE)\n'
         '    else()\n'
         '        set(SDL_VULKAN OFF CACHE BOOL "" FORCE)\n'
         '    endif()',
         '    # Native Vulkan on Windows and Linux; no SDL physical joystick backend.\n'
         '    set(SDL_VULKAN ON CACHE BOOL "" FORCE)'),
        ('# Video provides the windowing/event layer; presenters create their own\n'
         '# D3D12/Vulkan surfaces from native handles, so SDL_RENDER stays off.',
         '# SDL video and 2D renderer are enabled; the actual Hulk 3D path is\n'
         '# NativeXRenderer/DiligentCore Vulkan, not SDL_Renderer.'),
    )
    for before, after in changes:
        if source.count(before) == 1:
            source = source.replace(before, after)
        elif source.count(after) == 1:
            # Already updated in an SDK checkout or build-cache restoration.
            continue
        else:
            raise ValueError(f"unexpected upstream SDL config (missing/duplicated {before[:75]})")
    path.write_text(source, encoding="utf-8", newline="\n")

def patch_native_input_factory(sdk: Path) -> None:
    """Do not instantiate a driver for the SDL subsystems compiled out of this SDK."""
    path = sdk / "src" / "input" / "input_system.cpp"
    source = path.read_text(encoding="utf-8-sig")
    changes = (
        ("REXCVAR_DEFINE_STRING(input_backend, \"sdl\", \"Input\", \"Input backend: sdl, xinput\")\n    .allowed({\"sdl\", \"xinput\"});", "REXCVAR_DEFINE_STRING(input_backend, \"native\", \"Input\",\n                      \"Input backend: native, xinput (legacy sdl selects native)\")\n    .allowed({\"native\", \"xinput\", \"sdl\"});"),
        ("    if (REXCVAR_GET(input_backend) == \"sdl\") {\n      auto sdl_driver = std::make_unique<sdl::SDLInputDriver>(nullptr, 0);\n      if (sdl_driver->Setup() == X_STATUS_SUCCESS) {\n        input->AddDriver(std::move(sdl_driver));\n      }\n    }", "    // Hulk native-only SDK: SDL_JOYSTICK and SDL_GAMEPAD are disabled.\n    // Do not construct the SDL gamepad driver, even for an old \"sdl\" setting.\n    // Win32 XInput remains opt-in; the separate native keyboard/mouse path is unchanged."),
    )
    for before, after in changes:
        if source.count(before) == 1 and after not in source:
            source = source.replace(before, after)
        elif source.count(after) == 1 and before not in source:
            continue
        else:
            raise ValueError("unexpected upstream native input factory")
    # Write only after both anchors are verified; a changed SDK must fail closed.
    path.write_text(source, encoding="utf-8", newline="\n")


def patch_presenter_ownership(sdk: Path) -> None:
    # Honor the same explicit renderer choice before either SDK presenter
    # is allocated. No hidden environment variable and no competing swapchain.
    exclusive = ('(rex::cvar::Query<bool>("hulk_eor_exclusive_vulkan") ||\n'
                 '       (rex::cvar::Query<bool>("hulk_eor_vulkan_replay") &&\n'
                 '        !rex::cvar::Query<bool>("native_x_renderer")))')
    changes = (
        ("src/ui/rex_app.cpp", "if (config_.graphics) {\n    X_STATUS status = config_.graphics->SetupPresentation",
         'if (config_.graphics && !' + exclusive + ') {\n'
         '    X_STATUS status = config_.graphics->SetupPresentation'),
        ("src/system/runtime.cpp", "bool with_presentation = (app_context_ != nullptr);",
         'bool with_presentation = app_context_ != nullptr &&\n'
         '        !' + exclusive + ';'),
    )
    old_patches = {
        "src/ui/rex_app.cpp":
            'if (config_.graphics && !rex::cvar::Query<bool>("hulk_eor_exclusive_vulkan")) {\n'
            '    X_STATUS status = config_.graphics->SetupPresentation',
        "src/system/runtime.cpp":
            'bool with_presentation = app_context_ != nullptr &&\n'
            '        !rex::cvar::Query<bool>("hulk_eor_exclusive_vulkan");',
    }
    guarded_patches = {
        "src/ui/rex_app.cpp":
            'const char* hulk_exclusive_opt_in = std::getenv("HULK_EXPERIMENTAL_EXCLUSIVE_VULKAN");\n'
            '  if (config_.graphics && (!rex::cvar::Query<bool>("hulk_eor_exclusive_vulkan") ||\n'
            '      !hulk_exclusive_opt_in || hulk_exclusive_opt_in[0] != \'1\' || hulk_exclusive_opt_in[1] != \'\\0\')) {\n'
            '    X_STATUS status = config_.graphics->SetupPresentation',
        "src/system/runtime.cpp":
            'const char* hulk_exclusive_opt_in = std::getenv("HULK_EXPERIMENTAL_EXCLUSIVE_VULKAN");\n'
            '    bool with_presentation = app_context_ != nullptr &&\n'
            '        (!rex::cvar::Query<bool>("hulk_eor_exclusive_vulkan") ||\n'
            '         !hulk_exclusive_opt_in || hulk_exclusive_opt_in[0] != \'1\' || hulk_exclusive_opt_in[1] != \'\\0\');',
    }
    pending = []
    for name, before, after in changes:
        path = sdk / name
        source = path.read_text(encoding="utf-8")
        if source.count(after) == 1 and before not in source:
            continue
        candidates = [anchor for anchor in (before, old_patches[name], guarded_patches[name])
                      if source.count(anchor) == 1]
        if len(candidates) != 1 or after in source:
            raise ValueError(f"unexpected presenter initialization in {name}")
        updated = source.replace(candidates[0], after)
        if "#include <cstdlib>" not in updated:
            updated = "#include <cstdlib>\n" + updated
        pending.append((path, updated))
    for path, source in pending:
        path.write_text(source, encoding="utf-8", newline="\n")

def patch_headless_provider_guard(sdk: Path) -> None:
    """Guard the pinned SDK's null provider before command processor construction."""
    path = sdk / "src/graphics/graphics_system.cpp"
    source = path.read_text(encoding="utf-8")
    before = "  // Headless path: no one set up presentation, so build a no-presentation\n  // provider just for the command processor.\n  if (!provider_) {\n    CreateProvider(false);\n    provider_supports_presentation_ = false;\n  }\n\n  // Create command processor. This will spin up a thread to process all\n  // incoming ringbuffer packets.\n  command_processor_ = CreateCommandProcessor();\n  if (!command_processor_->Initialize()) {"
    after = "  // Headless path: no one set up presentation, so build a no-presentation\n  // provider just for the command processor.\n  if (!provider_) {\n    CreateProvider(false);\n    provider_supports_presentation_ = false;\n  }\n  // VulkanCommandProcessor dereferences provider() in its constructor.\n  // A software or hardware adapter missing the legacy backend's required\n  // features must return a setup error, not an access violation.\n  if (!provider_) {\n    REXGPU_ERROR(\"Unable to create headless graphics provider\");\n    return X_STATUS_UNSUCCESSFUL;\n  }\n\n  // Create command processor. This will spin up a thread to process all\n  // incoming ringbuffer packets.\n  command_processor_ = CreateCommandProcessor();\n  if (!command_processor_ || !command_processor_->Initialize()) {"
    if source.count(after) == 1 and before not in source:
        return
    # Cached SDK may already have the subsequent native lifetime patch.
    if (before not in source and source.count('REXGPU_ERROR("Unable to create headless graphics provider")') == 1
            and source.count('if (!command_processor_ || !command_processor_->Initialize())') == 1
            and source.count('command_processor_->SetHostRendering(false);') == 1):
        return
    if source.count(before) != 1 or after in source:
        raise ValueError("unexpected headless graphics provider initialization")
    path.write_text(source.replace(before, after), encoding="utf-8", newline="\n")

def patch_native_gpu_lifetime(sdk: Path) -> None:
    """Select sync-only ownership before worker startup and join before deletion."""
    path = sdk / "src/graphics/graphics_system.cpp"
    source = path.read_text(encoding="utf-8")
    changes = (
        ("  command_processor_ = CreateCommandProcessor();\n  if (!command_processor_ || !command_processor_->Initialize()) {", "  command_processor_ = CreateCommandProcessor();\n  // In native EoR mode the SDK owns guest synchronization only.\n  // Establish that contract BEFORE the command worker starts.\n  if (command_processor_ &&\n      (rex::cvar::Query<bool>(\"hulk_eor_exclusive_vulkan\") ||\n       (rex::cvar::Query<bool>(\"hulk_eor_vulkan_replay\") &&\n        !rex::cvar::Query<bool>(\"native_x_renderer\")))) {\n    command_processor_->SetHostRendering(false);\n  }\n  if (!command_processor_ || !command_processor_->Initialize()) {"),
        ("void GraphicsSystem::Shutdown() {\n  if (command_processor_) {\n    command_processor_->Shutdown();\n    command_processor_.reset();\n  }\n\n  if (vsync_worker_thread_) {\n    vsync_worker_running_ = false;\n    vsync_worker_thread_->Wait(0, 0, 0, nullptr);\n    vsync_worker_thread_.reset();\n  }\n\n  if (presenter_) {", "void GraphicsSystem::Shutdown() {\n  // Keep the command processor alive while the vblank thread can still\n  // call MarkVblank. Let pending GPU waits complete before stopping vblank.\n  if (command_processor_) {\n    command_processor_->Shutdown();\n  }\n\n  if (vsync_worker_thread_) {\n    vsync_worker_running_ = false;\n    vsync_worker_thread_->Wait(0, 0, 0, nullptr);\n    vsync_worker_thread_.reset();\n  }\n  command_processor_.reset();\n\n  if (presenter_) {"),
    )
    updated = source
    for before, after in changes:
        if updated.count(after) == 1 and before not in updated:
            continue
        if updated.count(before) != 1 or after in updated:
            raise ValueError("unexpected native GPU worker lifetime")
        updated = updated.replace(before, after)
    if updated != source:
        path.write_text(updated, encoding="utf-8", newline="\n")

def patch_guest_vblank_clock(sdk: Path) -> None:
    """Keep guest video cadence independent of the host swapchain VSync."""
    path = sdk / "src/graphics/graphics_system.cpp"
    source = path.read_text(encoding="utf-8")
    changes = (
        ("        uint64_t no_vsync_interval_ticks = std::max(uint64_t(1), guest_tick_frequency / 1000);\n", "        // Guest video timing must not accelerate when host VSync is disabled.\n"),
        ("          uint64_t interval_ticks =\n              REXCVAR_GET(vsync) ? vsync_interval_ticks : no_vsync_interval_ticks;", "          const uint64_t interval_ticks = vsync_interval_ticks;"),
        ("          if (!REXCVAR_GET(vsync) || next <= current_time) {\n            rex::thread::Sleep(std::chrono::milliseconds(REXCVAR_GET(vsync) ? 0 : 1));", "          if (next <= current_time) {\n            rex::thread::Sleep(std::chrono::milliseconds(0));"),
    )
    fresh = all(source.count(before) == 1 and after not in source
                for before, after in changes)
    patched = all(source.count(after) == 1 and before not in source
                  for before, after in changes)
    if not (fresh or patched):
        raise ValueError("unexpected or partially patched guest vblank clock")
    updated = source
    if fresh:
        for before, after in changes:
            updated = updated.replace(before, after)
    if ("no_vsync_interval_ticks" in updated or
            updated.count("const uint64_t interval_ticks = vsync_interval_ticks;") != 1):
        raise ValueError("unpaced guest vblank path remains")
    if updated != source:
        path.write_text(updated, encoding="utf-8", newline="\n")


def patch_sync_only_optional_features(sdk: Path) -> None:
    """Do not require optional rasterization features in the sole EoR sync path.

    Release 208: SwiftShader supports the real EoR host but the headless
    compatibility device was rejected solely on geometryShader. Preserve
    all mandatory Vulkan features, SDK drawing requirements, and the
    independent renderer's own device/PSO checks.
    """
    changes = (
        ("src/ui/vulkan/vulkan_device.cpp", "    if (REXCVAR_GET(vulkan_require_geometry_shader) && !supported_features.geometryShader) {", "    // Hulk's exclusive EoR presenter owns all host drawing. This headless\n    // SDK device remains for guest synchronization, not primitive rendering.\n    const bool hulk_sync_only = !with_swapchain &&\n        (rex::cvar::Query<bool>(\"hulk_eor_exclusive_vulkan\") ||\n         (rex::cvar::Query<bool>(\"hulk_eor_vulkan_replay\") &&\n          !rex::cvar::Query<bool>(\"native_x_renderer\")));\n    if (!hulk_sync_only && REXCVAR_GET(vulkan_require_geometry_shader) &&\n        !supported_features.geometryShader) {"),
        ("src/ui/vulkan/vulkan_device.cpp", "    if (REXCVAR_GET(vulkan_require_fill_mode_non_solid) && !supported_features.fillModeNonSolid) {", "    if (!hulk_sync_only && REXCVAR_GET(vulkan_require_fill_mode_non_solid) &&\n        !supported_features.fillModeNonSolid) {"),
        ("src/graphics/vulkan/command_processor.cpp", "    if (REXCVAR_GET(vulkan_require_geometry_shader)) {", "    if (host_rendering() && REXCVAR_GET(vulkan_require_geometry_shader)) {"),
        ("src/graphics/vulkan/command_processor.cpp", "    if (REXCVAR_GET(vulkan_require_fill_mode_non_solid)) {", "    if (host_rendering() && REXCVAR_GET(vulkan_require_fill_mode_non_solid)) {"),
    )
    originals = {}
    pending = {}
    for name, before, after in changes:
        path = sdk / name
        if path not in originals:
            originals[path] = path.read_text(encoding="utf-8")
            pending[path] = originals[path]
        current = pending[path]
        if current.count(after) == 1 and before not in current:
            continue
        if current.count(before) != 1 or after in current:
            raise ValueError(f"unexpected optional Vulkan feature guard in {name}")
        pending[path] = current.replace(before, after)
    for path, updated in pending.items():
        if updated != originals[path]:
            path.write_text(updated, encoding="utf-8", newline="\n")

def patch_sync_only_shader_storage(sdk: Path) -> None:
    """Leave legacy persistent shader storage out of exclusive EoR startup."""
    path = sdk / "src/graphics/graphics_system.cpp"
    source = path.read_text(encoding="utf-8")
    before = "void GraphicsSystem::InitializeShaderStorage(const std::filesystem::path& cache_root,\n                                             uint32_t title_id, bool blocking) {\n  if (!REXCVAR_GET(store_shaders)) {"
    after = "void GraphicsSystem::InitializeShaderStorage(const std::filesystem::path& cache_root,\n                                             uint32_t title_id, bool blocking) {\n  // A sole EoR presenter loads its verified offline shader bank itself.\n  // The command processor still owns guest synchronization and live shader\n  // observations, but it must not block launch on legacy shader storage.\n  if (command_processor_ && !command_processor_->host_rendering() &&\n      (rex::cvar::Query<bool>(\"hulk_eor_exclusive_vulkan\") ||\n       (rex::cvar::Query<bool>(\"hulk_eor_vulkan_replay\") &&\n        !rex::cvar::Query<bool>(\"native_x_renderer\")))) {\n    return;\n  }\n  if (!REXCVAR_GET(store_shaders)) {"
    if source.count(after) == 1 and before not in source:
        return
    if source.count(before) != 1 or after in source:
        raise ValueError("unexpected legacy shader storage initialization")
    path.write_text(source.replace(before, after), encoding="utf-8", newline="\n")

def patch_provider_free_eor_sync(sdk: Path) -> None:
    """Use the existing CPU guest command processor without a second GPU."""
    changes = (
        ("src/graphics/graphics_system.cpp", "  // Headless path: no one set up presentation, so build a no-presentation\n  // provider just for the command processor.\n  if (!provider_) {\n    CreateProvider(false);\n    provider_supports_presentation_ = false;\n  }\n  // VulkanCommandProcessor dereferences provider() in its constructor.\n  // A software or hardware adapter missing the legacy backend's required\n  // features must return a setup error, not an access violation.\n  if (!provider_) {", "  // Only the Vulkan plugin has a provider-free command processor.\n  // The game's independent EoR host is the sole GPU renderer.\n  const bool hulk_provider_free = name() == \"Vulkan\" && !provider_ &&\n      (rex::cvar::Query<bool>(\"hulk_eor_exclusive_vulkan\") ||\n       (rex::cvar::Query<bool>(\"hulk_eor_vulkan_replay\") &&\n        !rex::cvar::Query<bool>(\"native_x_renderer\")));\n  if (!provider_ && !hulk_provider_free) {\n    CreateProvider(false);\n    provider_supports_presentation_ = false;\n  }\n  if (!provider_ && !hulk_provider_free) {"),
        ("src/graphics/graphics_system.cpp", "bool GraphicsSystem::SetHostRendering(bool enabled) {\n  if (!command_processor_) {", "bool GraphicsSystem::SetHostRendering(bool enabled) {\n  // A provider-free backend cannot be switched into SDK rasterization.\n  if (enabled && !provider_) {\n    return false;\n  }\n  if (!command_processor_) {"),
        ("src/graphics/vulkan/graphics_system.cpp", "#include <rex/graphics/vulkan/command_processor.h>", "#include <algorithm>\n#include <bit>\n#include <map>\n#include <rex/hash.h>\n#include <rex/math.h>\n#include <rex/logging.h>\n#include <rex/graphics/pipeline/shader/shader.h>\n#include <rex/graphics/vulkan/command_processor.h>"),
        ("src/graphics/vulkan/graphics_system.cpp", "std::unique_ptr<CommandProcessor> VulkanGraphicsSystem::CreateCommandProcessor() {\n  return std::make_unique<VulkanCommandProcessor>(this, kernel_state_);\n}", "namespace {\n// This processor uses the SDK's existing ring, register, interrupt, gamma\n// and fence implementation. It owns no VkDevice, EDRAM, pipeline cache or\n// swapchain. Real draws are owned by the separate EoR XDK/Vulkan path.\nclass HulkSyncCommandProcessor final : public CommandProcessor {\n public:\n  HulkSyncCommandProcessor(GraphicsSystem* graphics, system::KernelState* kernel)\n      : CommandProcessor(graphics, kernel) {\n    SetHostRendering(false);\n  }\n  void IssueSwap(uint32_t, uint32_t, uint32_t) override {\n    // Base packet handler still advances the guest swap count and observer.\n  }\n protected:\n  bool SetupContext() override { return CommandProcessor::SetupContext(); }\n  void ShutdownContext() override { CommandProcessor::ShutdownContext(); }\n  bool IssueDraw(xenos::PrimitiveType, uint32_t, IndexBufferInfo*, bool) override {\n    return false; // No false claim of rasterization in the sync processor.\n  }\n  bool IssueCopy() override { return false; }\n  Shader* LoadShader(xenos::ShaderType type, uint32_t, const uint32_t* code,\n                     uint32_t count) override {\n    if (!code || !count ||\n        (type != xenos::ShaderType::kVertex && type != xenos::ShaderType::kPixel))\n      return nullptr;\n    // Retain exact live shader identity for base draw observers, without\n    // instantiating VulkanShader or running a legacy shader translator.\n    const auto hash = XXH3_64bits(code, size_t(count) * sizeof(uint32_t));\n    const auto key = std::make_pair(type, hash);\n    auto range = shaders_.equal_range(key);\n    for (auto it = range.first; it != range.second; ++it) {\n      const auto& data = it->second->ucode_data();\n      if (data.size() == count &&\n          std::equal(data.begin(), data.end(), code, [](uint32_t decoded, uint32_t raw) {\n            if constexpr (std::endian::native == std::endian::little)\n              return decoded == rex::byte_swap(raw);\n            return decoded == raw;\n          }))\n        return it->second.get();\n    }\n    auto shader = std::make_unique<Shader>(type, hash, code, count);\n    auto* result = shader.get();\n    shaders_.emplace(key, std::move(shader));\n    return result;\n  }\n private:\n  // Objects remain alive as long as base active/pending shader references\n  // may use them, matching the existing command processor lifetime.\n  std::multimap<std::pair<xenos::ShaderType, uint64_t>, std::unique_ptr<Shader>> shaders_;\n};\n} // namespace\n\nstd::unique_ptr<CommandProcessor> VulkanGraphicsSystem::CreateCommandProcessor() {\n  if (!provider()) {\n    REXGPU_INFO(\"Hulk EoR: provider-free guest synchronization processor\");\n    return std::make_unique<HulkSyncCommandProcessor>(this, kernel_state_);\n  }\n  return std::make_unique<VulkanCommandProcessor>(this, kernel_state_);\n}"),
    )
    originals = {}
    pending = {}
    for name, before, after in changes:
        path = sdk / name
        if path not in originals:
            originals[path] = path.read_text(encoding="utf-8")
            pending[path] = originals[path]
        current = pending[path]
        if current.count(after) == 1:
            continue
        if current.count(before) != 1 or after in current:
            raise ValueError(f"unexpected provider-free sync anchor in {name}")
        pending[path] = current.replace(before, after)
    for path, updated in pending.items():
        if updated != originals[path]:
            path.write_text(updated, encoding="utf-8", newline="\n")

def remove_retired_developer_probes(sdk: Path) -> None:
    """Reverse only previously applied, exact diagnostic-only edits in cached SDK."""
    changes = (
        (thread_probe.SOURCE, thread_probe.MARKER, (
            (thread_probe.DECL, ""),
            (thread_probe.CREATE_REPLACEMENT, thread_probe.CREATE),
            (thread_probe.AFFINITY_REPLACEMENT, thread_probe.AFFINITY),
        )),
        ("src/filesystem/devices/host_path_file.cpp", "HULK/STREAM-LIFETIME", (
            (stream_trace.NEW_INCLUDES, stream_trace.INCLUDES),
            (stream_trace.NEW_READ, stream_trace.OLD_READ),
        )),
    )
    pending = []
    for name, marker, edits in changes:
        path = sdk / name
        original = path.read_text(encoding="utf-8-sig")
        if marker not in original:
            if any(old in original for old, _ in edits):
                raise ValueError(f"partial retired probe in {name}")
            continue
        updated = original
        for old, new in edits:
            if updated.count(old) != 1:
                raise ValueError(f"unexpected cached developer probe in {name}")
            updated = updated.replace(old, new)
        if marker in updated:
            raise ValueError(f"retired developer probe remains in {name}")
        pending.append((path, updated))
    for path, updated in pending:
        path.write_text(updated, encoding="utf-8", newline="\n")

def patch_guest_memory_protection(sdk: Path) -> None:
    """Return original XDK protection bits rather than internal heap flags."""
    path = sdk / "src/kernel/xboxkrnl/xboxkrnl_memory.cpp"
    source = path.read_text(encoding="utf-8")
    begin = "u32 NtProtectVirtualMemory_entry("
    end = "\nu32 NtFreeVirtualMemory_entry("
    if (source.count(begin) != 1 or source.count(end) != 1 or
            source.count("uint32_t ToXdkProtectFlags(uint32_t protect) {") != 1):
        raise ValueError("unexpected guest memory protection ABI")
    prefix, rest = source.split(begin, 1)
    if end not in rest:
        raise ValueError("unexpected guest memory protection order")
    body, suffix = rest.split(end, 1)
    changes = (
        ("    *old_protect = tmp_old_protect;", "    *old_protect = ToXdkProtectFlags(tmp_old_protect);"),
        ("  if (heap->heap_type() != memory::HeapType::kGuestVirtual) {", "  if (!heap || heap->heap_type() != memory::HeapType::kGuestVirtual) {"),
    )
    fresh = all(body.count(old) == 1 and new not in body for old, new in changes)
    patched = all(body.count(new) == 1 and old not in body for old, new in changes)
    if not (fresh or patched):
        raise ValueError("unexpected or partially patched guest memory protection")
    if fresh:
        for old, new in changes:
            body = body.replace(old, new, 1)
        path.write_text(prefix + begin + body + end + suffix, encoding="utf-8", newline="\n")


def main() -> int:
    if len(sys.argv) != 2:
        print("Usage: patch_sdk_native_only.py PATH_TO_REXGLUE_SDK", file=sys.stderr)
        return 2
    sdk = Path(sys.argv[1])
    path = sdk / "thirdparty" / "CMakeLists.txt"
    if not path.is_file():
        print(f"Missing vendored SDL configuration: {path}", file=sys.stderr)
        return 1
    try:
        remove_retired_developer_probes(sdk)
        patch_headless_provider_guard(sdk)
        patch_native_gpu_lifetime(sdk)
        patch_guest_vblank_clock(sdk)
        patch_native_sync_swap_pacing(sdk)
        patch_sync_only_optional_features(sdk)
        patch_sync_only_shader_storage(sdk)
        patch_provider_free_eor_sync(sdk)
        native_signals.patch(sdk)
        patch_presenter_ownership(sdk)
        patch_sdk(path)
        patch_native_input_factory(sdk)
        patch_guest_memory_protection(sdk)
    except (OSError, ValueError) as exc:
        print(f"Refusing to silently ignore SDK configuration: {exc}", file=sys.stderr)
        return 1
    print("ReXGlue SDK: SDL_RENDER ON; SDL_JOYSTICK OFF; SDL_GAMEPAD OFF; SDL_VULKAN ON")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
