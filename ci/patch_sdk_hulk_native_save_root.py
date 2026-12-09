#!/usr/bin/env python3
"""Prepare title-specific native Windows save roots without XUID folders.

Mandatory for Windows Hulk; never fall back to a legacy XUID namespace.
Retail PC HULK.sav is never opened/written/deleted. The original game
serializer still writes opaque source-format progress in an isolated
Windows Documents/SEGA/.../NativePC namespace. DLC and other titles are
untouched. No new workflows, no original game/source bytes.
"""
from pathlib import Path
import sys

SOURCE = "src/system/xam/content_manager.cpp"
RUNTIME_SOURCE = "src/system/runtime.cpp"
HEADER_PATH = "include/rex/system/xam/hulk_native_save_root.h"
INCLUDE_ANCHOR = "#include <rex/system/xam/content_manager.h>\n"
INCLUDE_NEW = "#include <rex/cvar.h>\n#include <rex/system/xam/hulk_native_save_root.h>\n" + INCLUDE_ANCHOR
NS_ANCHOR = "namespace rex {\nnamespace system {\nnamespace xam {\n"
NS_NEW = (
    'REXCVAR_DEFINE_BOOL(hulk_native_pc_saves, true, "Hulk/Storage",\n'
    '  "Reserved native Windows Hulk storage policy; always enabled on Windows");\n\n'
    + NS_ANCHOR
)
ROOT_OLD = """std::filesystem::path ContentManager::ResolvePackageRoot(uint64_t xuid, XContentType content_type,
                                                         uint32_t title_id) {
  if (title_id == kCurrentlyRunningTitleId) {
    title_id = kernel_state_->title_id();
  }
  auto xuid_str = fmt::format("{:016X}", xuid);"""
ROOT_NEW = """std::filesystem::path ContentManager::ResolvePackageRoot(uint64_t xuid, XContentType content_type,
                                                         uint32_t title_id) {
  if (title_id == kCurrentlyRunningTitleId) {
    title_id = kernel_state_->title_id();
  }
  // HULK/NATIVE-PC-SAVE-ROOT: only saved games for this exact USA title.
  // Package name remains the original guest leaf; content files stay opaque.
  // No XUID/TITLE_ID/CONTENT_TYPE folders and no collisions with retail PC.
  if (auto native = hulk::native_save::WindowsRoot(
          title_id, uint32_t(content_type),
          REXCVAR_GET(hulk_native_pc_saves)); !native.empty()) {
    return native;
  }
  auto xuid_str = fmt::format("{:016X}", xuid);"""
HEADER_OLD = """std::filesystem::path ContentManager::ResolvePackageHeaderPath(const std::string_view file_name,
                                                               uint64_t xuid, uint32_t title_id,
                                                               XContentType content_type) const {
  if (title_id == kCurrentlyRunningTitleId) {
    title_id = kernel_state_->title_id();
  }

  if (content_type == XContentType::kMarketplaceContent) {"""
HEADER_NEW = """std::filesystem::path ContentManager::ResolvePackageHeaderPath(const std::string_view file_name,
                                                               uint64_t xuid, uint32_t title_id,
                                                               XContentType content_type) const {
  if (title_id == kCurrentlyRunningTitleId) {
    title_id = kernel_state_->title_id();
  }

  // HULK/NATIVE-PC-SAVE-HEADER: enumeration and reopen must resolve the
  // SAME isolated package namespace; never overwrite retail HULK.sav.
  if (auto native = hulk::native_save::WindowsRoot(
          title_id, uint32_t(content_type),
          REXCVAR_GET(hulk_native_pc_saves)); !native.empty()) {
    return native / "Headers" /
           rex::to_path(std::string(file_name) + ".header");
  }

  if (content_type == XContentType::kMarketplaceContent) {"""


LIST_OLD = """  auto file_infos = rex::filesystem::ListFiles(package_root);
  for (const auto& file_info : file_infos) {"""
LIST_NEW = """  const bool hulk_native_root = !hulk::native_save::WindowsRoot(
      title_id, uint32_t(content_type), REXCVAR_GET(hulk_native_pc_saves)).empty();
  auto file_infos = rex::filesystem::ListFiles(package_root);
  for (const auto& file_info : file_infos) {
    // Headers is metadata, not a save package. Do not manufacture a fallback
    // XCONTENT entry when its nonexistent package header cannot be read.
    if (hulk::native_save::IsMetadataDirectory(file_info.name, hulk_native_root)) continue;"""


def replace_once(s: str, old: str, new: str) -> str:
    count = s.count(old)
    if count != 1:
        raise ValueError(f"Unknown ReXGlue ContentManager source anchor ({count}): {old[:65]}")
    return s.replace(old, new, 1)


def patch_cpp(s: str) -> tuple[str, bool]:
    ready = all(part in s for part in
                (INCLUDE_NEW, NS_NEW, ROOT_NEW, HEADER_NEW, LIST_NEW))
    if ready:
        return s, False
    if any(part in s for part in
           (INCLUDE_NEW, NS_NEW, ROOT_NEW, HEADER_NEW, LIST_NEW)) or "HULK/NATIVE-PC-SAVE-" in s:
        raise ValueError("Partial native save root install")
    for old,new in ((INCLUDE_ANCHOR,INCLUDE_NEW),(NS_ANCHOR,NS_NEW),
                    (ROOT_OLD,ROOT_NEW),(HEADER_OLD,HEADER_NEW),(LIST_OLD,LIST_NEW)):
        s = replace_once(s, old, new)
    return s, True


RUNTIME_INCLUDE = "#include <rex/system/kernel_state.h>\n"
RUNTIME_INCLUDE_NEW = RUNTIME_INCLUDE + "#include <rex/system/xam/hulk_native_save_root.h>\n"
RUNTIME_OLD = "  // Initialize SEH exception support for hardware exception handling"
RUNTIME_NEW = """  // HULK/NATIVE-SAVE-SESSION: establish the Documents owner before any
  // kernel content manager or original game thread can open a save.
  // Never silently fall back to a different XUID namespace on failure.
#ifdef _WIN32
  if (!config.tool_mode && !hulk::native_save::PrepareWindowsRoot(true)) {
#else
  if (!config.tool_mode && !hulk::native_save::PrepareWindowsRoot(
          rex::cvar::Query<bool>("hulk_native_pc_saves"))) {
#endif
    return fail(X_STATUS_UNSUCCESSFUL, "native Windows saved-game root unavailable");
  }

""" + RUNTIME_OLD


def patch_runtime(source: str) -> tuple[str, bool]:
    if RUNTIME_INCLUDE_NEW in source and RUNTIME_NEW in source:
        return source, False
    if RUNTIME_INCLUDE_NEW in source or "HULK/NATIVE-SAVE-SESSION" in source:
        raise ValueError("Partial native save session patch")
    return replace_once(replace_once(source, RUNTIME_INCLUDE, RUNTIME_INCLUDE_NEW),
                        RUNTIME_OLD, RUNTIME_NEW), True


# The pinned SDK otherwise supplies a synthetic HDD and optical disk.
# Scope the native selection to the authenticated title and saved-game
# type. Direct HDD queries for that title use the same physical volume.
DEVICE_SOURCE = "src/kernel/xam/xam_content_device.cpp"
UI_SOURCE = "src/kernel/xam/xam_ui.cpp"
DEVICE_INCLUDE = "#include <rex/system/xam/content_device.h>\n"
DEVICE_HELPER_ANCHOR = "u32 XamContentGetDeviceName_entry("
DEVICE_HELPER = """// Hulk Windows saved-game volume. No shared mutable dummy descriptor.
static std::optional<DummyDeviceInfo> HulkCurrentDeviceInfo(uint32_t device_id) {
  const auto root = hulk::native_save::WindowsRoot(REX_KERNEL_STATE()->title_id(),
      hulk::native_save::kSavedGame, true);
  if (!root.empty() && device_id == static_cast<uint32_t>(DummyDeviceId::HDD)) {
    const auto volume = hulk::native_save::QuerySaveVolume(root);
    if (!volume) return {};
    return DummyDeviceInfo{DummyDeviceId::HDD, DeviceType::HDD,
        volume->capacity, volume->available, u"Windows Documents"};
  }
  const auto* device = GetDummyDeviceInfo(device_id);
  return device ? std::optional<DummyDeviceInfo>(*device) : std::nullopt;
}

"""
DEVICE_QUERY_OLD = "  auto device_info = GetDummyDeviceInfo(device_id);\n  if (device_info == nullptr) {"
DEVICE_QUERY_NEW = "  auto device_info = HulkCurrentDeviceInfo(device_id);\n  if (!device_info) {"
DEVICE_ENUM_OLD = """  for (const auto& device_info : dummy_device_infos_) {
    // Copy our dummy device into the enumerator"""
DEVICE_ENUM_NEW = """  const auto root = hulk::native_save::WindowsRoot(REX_KERNEL_STATE()->title_id(),
      uint32_t(content_type), true);
  // The saved-game namespace has exactly one physical Windows owner.
  // Other content types retain the SDK's original enumeration.
  const auto native = root.empty() ? std::optional<DummyDeviceInfo>{} :
      HulkCurrentDeviceInfo(static_cast<uint32_t>(DummyDeviceId::HDD));
  if (!root.empty() && !native) return X_ERROR_DEVICE_NOT_CONNECTED;
  const auto append = [&](const DummyDeviceInfo* device_info) {
    // Copy the selected device into the enumerator"""
DEVICE_ENUM_END_OLD = """                                            rex::countof(device_data->name_chars));
    }
  }

  *handle_out = e->handle();"""
DEVICE_ENUM_END_NEW = """                                            rex::countof(device_data->name_chars));
    }
  };
  if (native) {
    if (max_count) append(&*native);
  } else {
    for (const auto* device_info : dummy_device_infos_) append(device_info);
  }

  *handle_out = e->handle();"""
DEVICE_PAIRS = ((DEVICE_INCLUDE, DEVICE_INCLUDE + "#include <rex/system/xam/hulk_native_save_root.h>\n"),
                (DEVICE_HELPER_ANCHOR, DEVICE_HELPER + DEVICE_HELPER_ANCHOR),
                (DEVICE_QUERY_OLD, DEVICE_QUERY_NEW),
                (DEVICE_ENUM_OLD, DEVICE_ENUM_NEW),
                (DEVICE_ENUM_END_OLD, DEVICE_ENUM_END_NEW))
UI_INCLUDE = "#include <rex/system/kernel_state.h>\n"
UI_SELECT_OLD = """  return xeXamDispatchHeadless(
      [device_id_ptr]() -> X_RESULT {
        // NOTE: 0x00000001 is our dummy device ID from xam_content.cc"""
UI_SELECT_NEW = """  const auto root = hulk::native_save::WindowsRoot(REX_KERNEL_STATE()->title_id(),
      uint32_t(content_type), true);
  if (!root.empty()) {
    // Preserve the original overlapped completion convention. On Windows
    // the only saved-game owner is Documents; do not invent free space.
    return xeXamDispatchHeadless(
        [root, device_id_ptr, requested = uint64_t(total_requested)]() -> X_RESULT {
          if (!device_id_ptr) return X_ERROR_INVALID_PARAMETER;
          const auto volume = hulk::native_save::QuerySaveVolume(root);
          if (!volume) return X_ERROR_DEVICE_NOT_CONNECTED;
          if (requested > volume->available) return X_RESULT_FROM_WIN32(0x70L);
          *device_id_ptr = 0x00000001; // existing in-memory ABI only
          return X_ERROR_SUCCESS;
        }, overlapped.guest_address());
  }
""" + UI_SELECT_OLD
UI_PAIRS = ((UI_INCLUDE, UI_INCLUDE + "#include <rex/system/xam/hulk_native_save_root.h>\n"),
            (UI_SELECT_OLD, UI_SELECT_NEW))


def patch_volume(source, pairs, repetitions=()):
    counts = dict(repetitions)
    expected = [counts.get(old, 1) for old, new in pairs]
    if all(source.count(new) == n for (old, new), n in zip(pairs, expected)):
        return source, False
    if any(new in source for old, new in pairs):
        raise ValueError("Partial native storage volume patch")
    if any(source.count(old) != n for (old, new), n in zip(pairs, expected)):
        raise ValueError("Native storage volume source anchor drift")
    for (old, new), n in zip(pairs, expected):
        source = source.replace(old, new, n)
    return source, True


def patch_device(source):
    return patch_volume(source, DEVICE_PAIRS, ((DEVICE_QUERY_OLD, 3),))


def patch_ui(source):
    return patch_volume(source, UI_PAIRS)


def main() -> None:
    if len(sys.argv) != 2:
        raise SystemExit("Usage: patch_sdk_hulk_native_save_root.py SDK_ROOT")
    root = Path(sys.argv[1])
    source = root / SOURCE
    before = source.read_text(encoding="utf-8")
    after, changed = patch_cpp(before)
    runtime = root / RUNTIME_SOURCE
    runtime_after, runtime_changed = patch_runtime(runtime.read_text(encoding="utf-8"))
    device = root / DEVICE_SOURCE
    device_after, device_changed = patch_device(device.read_text(encoding="utf-8"))
    ui = root / UI_SOURCE
    ui_after, ui_changed = patch_ui(ui.read_text(encoding="utf-8"))
    helper = Path(__file__).resolve().parents[1]/"native_port/src/native_windows_save_root.h"
    output = root / HEADER_PATH
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text(helper.read_text(encoding="utf-8"),encoding="utf-8",newline="\n")
    if changed:
        source.write_text(after,encoding="utf-8",newline="\n")
    if runtime_changed:
        runtime.write_text(runtime_after,encoding="utf-8",newline="\n")
    if device_changed:
        device.write_text(device_after,encoding="utf-8",newline="\n")
    if ui_changed:
        ui.write_text(ui_after,encoding="utf-8",newline="\n")
    print("Hulk title-scoped Windows saved-game storage:",
          "installed (native default)" if changed or runtime_changed or device_changed or ui_changed
          else "already installed (native default)")


if __name__=="__main__":
    main()
