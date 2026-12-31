#!/usr/bin/env python3
"""Install native Documents storage for the pinned direct XEXRecomp USA slot."""
from pathlib import Path
import re
import sys
from patch_sdk_6534 import blob_hash
from patch_sdk_nativepc_boot_preflight import (
    MARKER as BOOT_PREFLIGHT_MARKER,
    NEW as BOOT_PREFLIGHT_NEW,
    OLD as BOOT_PREFLIGHT_OLD,
    patch_source as patch_boot_preflight_source,
)
PIN = "644a9fabb9f5f12a8c3d0173d385df920359f93c"
# Avoid the Windows.h UNICODE macro remapping this SDK-internal name to
# kernel::CreateSymbolicLinkW in callers while the definition remains unsuffixed.
SYMBOLIC_LINK_OLD = "CreateSymbolicLink"
SYMBOLIC_LINK_NEW = "CreateKernelSymbolicLink"
SYMBOLIC_LINK_OLD_RE = re.compile(r"(?<![A-Za-z0-9_])CreateSymbolicLink(?![A-Za-z0-9_])")
SYMBOLIC_LINK_NEW_RE = re.compile(r"(?<![A-Za-z0-9_])CreateKernelSymbolicLink(?![A-Za-z0-9_])")
SYMBOLIC_LINK_FILES = {
    "runtime/kernel/files.cpp": 2,   # helper definition and ObCreateSymbolicLink call
    "runtime/kernel/kernel.h": 1,    # helper declaration
    "runtime/xam/content.cpp": 1,    # normal XAM content mount call
}
BOOT_PIN = "e49987a56c2984d49b6d9963f4facdd90d049d88"
BOOT_UNDEF_OLD = "#undef CreateSymbolicLink  // windows.h's would rename kernel::CreateSymbolicLink"
BOOT_UNDEF_NEW = "// The kernel's symbolic-link helper is distinct from the Win32 API."

def normalize_symbolic_link_name(source):
    old_count = len(SYMBOLIC_LINK_OLD_RE.findall(source))
    new_count = len(SYMBOLIC_LINK_NEW_RE.findall(source))
    if old_count and new_count:
        raise ValueError("Mixed old/new kernel symbolic-link helper names")
    return SYMBOLIC_LINK_NEW_RE.sub(SYMBOLIC_LINK_OLD, source)

SYMBOLIC_LINK_CALL_OLD_RE = re.compile(r"(?<![A-Za-z0-9_])CreateSymbolicLink(?=\\s*\\()")
SYMBOLIC_LINK_CALL_NEW_RE = re.compile(r"(?<![A-Za-z0-9_])CreateKernelSymbolicLink(?=\\s*\\()")


def patch_boot(source):
    """Install the save-safe Win32 symbolic-link name without breaking reconfigure.

    The old implementation ran normalize_symbolic_link_name() over the whole
    file before checking the upstream hash. That also rewrote the #undef line,
    destroying the exact anchor it then required. Validate the pristine or
    fully patched state first, reverse only our exact downstream changes, and
    hash the reconstructed upstream source before applying the patch again.
    """
    source = source.replace("\\r\\n", "\\n").replace("\\r", "\\n")

    # The AV-pack preflight is applied after this patcher by CMake. Reverse only
    # its exact complete edit so this earlier patch can revalidate its source.
    original = source
    if BOOT_PREFLIGHT_MARKER in original:
        if patch_boot_preflight_source(original) != original:
            raise ValueError("Unexpected or non-idempotent USA boot preflight patch")
        if original.count(BOOT_PREFLIGHT_NEW) != 1:
            raise ValueError("Unexpected USA boot preflight block count")
        original = original.replace(BOOT_PREFLIGHT_NEW, BOOT_PREFLIGHT_OLD, 1)
    elif BOOT_PREFLIGHT_NEW in original:
        raise ValueError("USA boot preflight block exists without its marker")

    undef_old = original.count(BOOT_UNDEF_OLD)
    undef_new = original.count(BOOT_UNDEF_NEW)
    call_old = len(SYMBOLIC_LINK_CALL_OLD_RE.findall(original))
    call_new = len(SYMBOLIC_LINK_CALL_NEW_RE.findall(original))

    if (undef_old, undef_new, call_old, call_new) == (1, 0, 1, 0):
        pristine = original
    elif (undef_old, undef_new, call_old, call_new) == (0, 1, 0, 1):
        pristine = original.replace(BOOT_UNDEF_NEW, BOOT_UNDEF_OLD, 1)
        pristine = SYMBOLIC_LINK_CALL_NEW_RE.sub(SYMBOLIC_LINK_OLD, pristine, count=1)
    else:
        raise ValueError(
            "Kernel boot source is neither pristine nor fully patched "
            f"(undef_old={undef_old}, undef_new={undef_new}, "
            f"old_calls={call_old}, new_calls={call_new})"
        )

    if blob_hash(pristine) != BOOT_PIN:
        raise ValueError("Unexpected pinned kernel boot source")
    if (pristine.count(BOOT_UNDEF_OLD) != 1 or
            len(SYMBOLIC_LINK_CALL_OLD_RE.findall(pristine)) != 1):
        raise ValueError("Pinned kernel boot source helper/undef cardinality mismatch")

    updated = pristine.replace(BOOT_UNDEF_OLD, BOOT_UNDEF_NEW, 1)
    updated, replaced = SYMBOLIC_LINK_CALL_OLD_RE.subn(SYMBOLIC_LINK_NEW, updated, count=1)
    if replaced != 1:
        raise ValueError("Kernel boot symbolic-link call replacement failed")
    if (updated.count(BOOT_UNDEF_NEW) != 1 or updated.count(BOOT_UNDEF_OLD) != 0 or
            len(SYMBOLIC_LINK_CALL_OLD_RE.findall(updated)) != 0 or
            len(SYMBOLIC_LINK_CALL_NEW_RE.findall(updated)) != 1):
        raise ValueError("Kernel boot symbolic-link patch failed exact postconditions")
    return updated

PAIRS = [
  [
    "#include <algorithm>",
    "#include <algorithm>\n#include \"hulk_6534_save_slot.h\""
  ],
  [
    "std::string RootLink(const std::string& root) { return \"\\\\??\\\\\" + root + \":\"; }",
    "std::string RootLink(const std::string& root) { return \"\\\\??\\\\\" + root + \":\"; }\n\nnamespace native_save = ::hulk::xex6534::save_slot;\nstruct HulkMount {\n    fs::path root, stage;\n    native_save::Snapshot before;\n    std::u16string display;\n    std::string link, host;\n};\nstd::mutex g_hulk_save_lock;\nstd::optional<HulkMount> g_hulk_mount;\nbool HulkSaveType(uint32_t type) {\n    return LoadedImage().title_id == ::hulk::native_save::kHulkTitle &&\n        type == ::hulk::native_save::kSavedGame;\n}\nfs::path HulkSaveRoot() {\n    static const bool prepared = ::hulk::native_save::PrepareFlatWindowsRoot(true);\n    return prepared ? ::hulk::native_save::ActiveFlatSessionSaveRoot().Resolve(\n        ::hulk::native_save::kHulkTitle, ::hulk::native_save::kSavedGame) : fs::path{};\n}\nstd::u16string HulkDisplay(uint32_t data) {\n    std::u16string name;\n    for (uint32_t i = 0; i < kDisplayNameChars; ++i) {\n        auto c = static_cast<char16_t>(R16(data + kContentDisplayName + i * 2));\n        if (!c) break;\n        name.push_back(c);\n    }\n    return name;\n}\nbool HulkLegacyExists(uint32_t user) {\n    for (const auto& host : TypeHosts(user, ::hulk::native_save::kSavedGame)) {\n        if (host.empty()) continue;\n        if (fs::exists(native_save::Status(host))) {\n            if (!fs::is_directory(native_save::Status(host))) return true;\n            // The earlier direct SDK stored packages by display name. Any\n            // existing package requires an explicit legacy migration first.\n            for (const auto& entry : fs::directory_iterator(host))\n                if (entry.is_directory()) return true;\n        }\n    }\n    return false;\n}\nuint32_t CreateHulkContent(const Args& a, uint32_t overlapped) {\n    std::lock_guard lock(g_hulk_save_lock);\n    try {\n        if (g_hulk_mount || !::hulk::save::IsHulkSaveSlot(FileNameOf(a[2])))\n            return Complete(overlapped, kErrorInvalidParameter);\n        auto root = HulkSaveRoot();\n        if (root.empty() || !native_save::MountName(root))\n            return Complete(overlapped, kErrorFunctionFailed);\n        auto before = native_save::Inspect(root);\n        const bool exists = before.progress.has_value();\n        if (!exists && HulkLegacyExists(a[0])) {\n            LOGE(\"Hulk: legacy XEXRecomp save exists; migrate explicitly before opening the native slot\");\n            return Complete(overlapped, kErrorFunctionFailed);\n        }\n        const auto disposition = a[3] & kDispositionMask;\n        if (disposition == kCreateNew && exists) return Complete(overlapped, kErrorAlreadyExists);\n        if ((disposition == kOpenExisting || disposition == kTruncateExisting) && !exists)\n            return Complete(overlapped, kErrorPathNotFound);\n        if (disposition < kCreateNew || disposition > kTruncateExisting)\n            return Complete(overlapped, kErrorInvalidParameter);\n        auto display = HulkDisplay(a[2]);\n        if (display.empty()) display = before.display;\n        if (!::hulk::save::ValidMetadataName(display))\n            return Complete(overlapped, kErrorInvalidParameter);\n        auto link = RootLink(ReadCString(a[1]));\n        if (!QuerySymbolicLink(link).empty()) return Complete(overlapped, kErrorAlreadyExists);\n        auto stage = native_save::MakeStage(root);\n        auto host = native_save::MountName(stage);\n        if (!host) return Complete(overlapped, kErrorFunctionFailed);\n        if (exists && disposition != kCreateAlways && disposition != kTruncateExisting) {\n            if (!::hulk::save::CommitMetadata(stage / \"HULK.SAV\", before.progress->data(),\n                                             before.progress->size(), false))\n                return Complete(overlapped, kErrorFunctionFailed);\n        }\n        // Only the temporary sibling is mounted. Existing progress is not\n        // truncated by a console disposition or by an interrupted write.\n        auto console = PackagePath(a[0], a[2]);\n        MountFolder(console, *host);\n        if (!CreateSymbolicLink(link, console)) return Complete(overlapped, kErrorFunctionFailed);\n        g_hulk_mount.emplace(HulkMount{root, stage, std::move(before), std::move(display), link, *host});\n        if (a[4]) W32(a[4], exists ? kOpened : kCreated);\n        if (a[5]) W32(a[5], 0);\n        return Complete(overlapped, kErrorSuccess);\n    } catch (...) { return Complete(overlapped, kErrorFunctionFailed); }\n}\nbool SameHulkLink(std::string a, std::string b) {\n    auto fold = [](char c) { return c >= 'a' && c <= 'z' ? char(c - 'a' + 'A') : c; };\n    std::transform(a.begin(), a.end(), a.begin(), fold);\n    std::transform(b.begin(), b.end(), b.begin(), fold);\n    return a == b;\n}\nuint32_t CloseHulkContent(uint32_t overlapped) {\n    auto mount = std::move(*g_hulk_mount);\n    g_hulk_mount.reset();\n    CloseFilesIn(mount.host);\n    DeleteSymbolicLink(mount.link);\n    // The original game produces CRC-protected bytes. Reject partial\n    // writes instead of reporting success or replacing the old payload.\n    if (!native_save::Publish(mount.root, mount.stage, mount.before, mount.display)) {\n        LOGE(\"Hulk: native save commit refused; previous progress and stage retained where possible\");\n        return Complete(overlapped, kErrorFunctionFailed);\n    }\n    return Complete(overlapped, kErrorSuccess);\n}\n"
  ],
  [
    "uint32_t CreateContent(const Args& a, uint32_t overlapped) {\n",
    "uint32_t CreateContent(const Args& a, uint32_t overlapped) {\n    if (HulkSaveType(R32(a[2] + kContentType))) return CreateHulkContent(a, overlapped);\n"
  ],
  [
    "    std::string root = RootLink(ReadCString(a[0]));\n    if (std::string host",
    "    std::string root = RootLink(ReadCString(a[0]));\n    {\n        std::lock_guard lock(g_hulk_save_lock);\n        if (g_hulk_mount && SameHulkLink(root, g_hulk_mount->link)) return CloseHulkContent(a[1]);\n    }\n    if (std::string host"
  ],
  [
    "XAM_EXPORT(0x25B, XamContentDelete) {\n",
    "XAM_EXPORT(0x25B, XamContentDelete) {\n    // Explicit deletion needs coordinated mirror/recovery semantics with EoR.\n    // Never route the shared Documents slot to the legacy destructive path.\n    if (HulkSaveType(R32(a[1] + kContentType))) return Complete(a[2], kErrorFunctionFailed);\n"
  ],
  [
    "    std::error_code ec;\n    for (const fs::path& host : TypeHosts(a[0], a[2]))\n        for (auto& entry : fs::directory_iterator(host, ec))\n            if (entry.is_directory()) e->items.push_back(ContentItem(a[2], entry.path()));",
    "    if (HulkSaveType(a[2])) {\n        std::lock_guard lock(g_hulk_save_lock);\n        try {\n            auto root = HulkSaveRoot();\n            if (root.empty() || !native_save::MountName(root))\n                return kErrorFunctionFailed;\n            auto slot = native_save::Inspect(root);\n            if (!slot.progress && HulkLegacyExists(a[0])) return kErrorFunctionFailed;\n            if (slot.progress) {\n                std::vector<uint8_t> item(kContentDataSize, 0);\n                item[kContentDevice + 3] = uint8_t(kHardDisk);\n                item[kContentType + 3] = uint8_t(::hulk::native_save::kSavedGame);\n                for (size_t i = 0; i < slot.display.size(); ++i) {\n                    item[kContentDisplayName + i * 2] = uint8_t(slot.display[i] >> 8);\n                    item[kContentDisplayName + i * 2 + 1] = uint8_t(slot.display[i]);\n                }\n                constexpr char leaf[] = \"HULK.SAV\";\n                std::memcpy(item.data() + kContentFileName, leaf, sizeof(leaf));\n                e->items.push_back(std::move(item));\n            }\n        } catch (...) { return kErrorFunctionFailed; }\n    } else {\n        std::error_code ec;\n        for (const fs::path& host : TypeHosts(a[0], a[2]))\n            for (auto& entry : fs::directory_iterator(host, ec))\n                if (entry.is_directory()) e->items.push_back(ContentItem(a[2], entry.path()));\n    }"
  ],

  [
    "// (user, root name, XCONTENT_DATA, flags, disposition out, license mask out, overlapped):\n// root: becomes a link to the package's folder\nXAM_EXPORT(0x258, XamContentCreate) { return CreateContent(a, a[6]); }",
    "XAM_EXPORT(0x268, XamContentResolve) {\n    // USA callsites pass XCONTENT_DATA and a 260-byte ANSI destination;\n    // the result is immediately consumed by RtlInitAnsiString then NtOpenFile/NtCreateFile.\n    const uint32_t data = a[1];\n    const uint32_t output = a[2];\n    const uint32_t capacity = a[3];\n    auto committed = [](uint32_t address, uint32_t size) {\n        if (!address || !size || uint64_t(address) + size > 0x100000000ull) return false;\n        const uint64_t first = uint64_t(address) & ~uint64_t(0xFFFu);\n        const uint64_t last = (uint64_t(address) + size - 1u) & ~uint64_t(0xFFFu);\n        for (uint64_t page = first; page <= last; page += 0x1000u)\n            if (!mem::IsCommitted(static_cast<uint32_t>(page))) return false;\n        return true;\n    };\n    if (!committed(data, kContentDataSize) || !committed(output, capacity))\n        return kErrorInvalidParameter;\n\n    std::string path;\n    if (HulkSaveType(R32(data + kContentType))) {\n        if (!::hulk::save::IsHulkSaveSlot(FileNameOf(data))) return kErrorPathNotFound;\n        std::lock_guard lock(g_hulk_save_lock);\n        if (!g_hulk_mount) return kErrorPathNotFound;\n        // The title opens only the isolated temporary stage. The Documents\n        // path itself is never returned as an emulated device path.\n        path = g_hulk_mount->device + \"\\\\HULK.SAV\";\n    } else {\n        path = PackagePath(a[0], data);\n    }\n    if (path.size() + 1u > capacity) return kErrorInsufficientBuffer;\n    std::memcpy(HostPtr(output), path.c_str(), path.size() + 1u);\n    return kErrorSuccess;\n}\n\n// (user, root name, XCONTENT_DATA, flags, disposition out, license mask out, overlapped):\n// root: becomes a link to the package's folder\nXAM_EXPORT(0x258, XamContentCreate) { return CreateContent(a, a[6]); }"
  ],
]
CONTENT_STAGE_PAIRS = [
  [
    "    std::string link, host;",
    "    std::string link, host, device;"
  ],
  [
    "        auto console = PackagePath(a[0], a[2]);\n        MountFolder(console, *host);\n        if (!CreateSymbolicLink(link, console)) return Complete(overlapped, kErrorFunctionFailed);\n        g_hulk_mount.emplace(HulkMount{root, stage, std::move(before), std::move(display), link, *host});",
    "        // Ephemeral device identity, never a user/title/XUID package path.\n        auto device = std::string(\"\\\\Device\\\\HulkNativeSave\\\\\") + stage.filename().string();\n        HulkMount mount{root, stage, std::move(before), std::move(display), link, *host, device};\n        if (!MountNativeSaveStage(link, device, *host)) return Complete(overlapped, kErrorFunctionFailed);\n        g_hulk_mount.emplace(std::move(mount));"
  ],
  [
    "    auto mount = std::move(*g_hulk_mount);\n    g_hulk_mount.reset();\n    CloseFilesIn(mount.host);\n    DeleteSymbolicLink(mount.link);",
    "    // Retain the current session if close throws before detachment.\n    bool closed = false;\n    try {\n        const auto& current = *g_hulk_mount;\n        closed = CloseNativeSaveStage(current.link, current.device, current.host);\n    } catch (...) {\n        return Complete(overlapped, kErrorFunctionFailed);\n    }\n    auto mount = std::move(*g_hulk_mount);\n    g_hulk_mount.reset();\n    if (!closed) {\n        LOGE(\"Hulk: staged save I/O failed; committed progress untouched\");\n        return Complete(overlapped, kErrorFunctionFailed);\n    }"
  ]
]
KERNEL_STAGE_PATCHES = [
  [
    "runtime/kernel/files.cpp",
    "6a1459da0ead66cfd6228d99c8dd5191afed615a",
    [
      [
        "std::map<std::string, fs::path> g_devices;   // upper case device -> host directory",
        "std::map<std::string, fs::path> g_devices;   // upper case device -> host directory\n// The one Hulk stage has a unique device identity. Admission serializes\n// opening/mutating files against its close; actual transfers use File::io.\nstruct NativeSaveStage {\n    fs::path host;\n    std::string device, link;\n    std::atomic<bool> closed{false}, failed{false};\n};\nstd::mutex g_stage_admission;\nstd::shared_ptr<NativeSaveStage> g_native_stage; // protected by g_links_lock\nconstexpr char kNativeSaveDevicePrefix[] = \"\\\\DEVICE\\\\HULKNATIVESAVE\\\\\";"
      ],
      [
        "    bool delete_on_close = false;\n    std::mutex io;",
        "    bool delete_on_close = false;\n    std::shared_ptr<NativeSaveStage> stage;\n    std::mutex io;"
      ],
      [
        "        std::erase(g_open, this);\n    }\n    if (fp) std::fclose(fp);",
        "        // Keep the close in the same critical section as removal; a\n        // concurrent stage close must see either this result or the file.\n        if (fp) {\n            if (std::fclose(fp) != 0 && stage) stage->failed = true;\n            fp = nullptr;\n        }\n        std::erase(g_open, this);\n    }"
      ],
      [
        "        if (f->fp) std::fclose(f->fp);\n        f->fp = nullptr;",
        "        if (f->fp && std::fclose(f->fp) != 0 && f->stage) f->stage->failed = true;\n        f->fp = nullptr;"
      ],
      [
        "bool DeleteSymbolicLink(const std::string& link) {",
        "bool MountNativeSaveStage(const std::string& link, const std::string& device, const std::string& host) {\n    std::lock_guard admission(g_stage_admission);\n    const auto key = Upper(Normalize(device));\n    const auto alias = Upper(Normalize(link));\n    std::error_code ec;\n    if (!key.starts_with(kNativeSaveDevicePrefix) ||\n        !fs::is_directory(fs::symlink_status(host, ec)) || ec) return false;\n    auto stage = std::make_shared<NativeSaveStage>();\n    stage->host = fs::path(host);\n    stage->device = key;\n    stage->link = alias;\n    std::lock_guard lock(g_links_lock);\n    if (g_native_stage || g_links.count(alias) || g_devices.count(key)) return false;\n    // Roll back allocation failures without overwriting an unrelated mount.\n    try {\n        g_devices.emplace(key, stage->host);\n        g_links.emplace(alias, key);\n    } catch (...) {\n        g_devices.erase(key);\n        g_links.erase(alias);\n        return false;\n    }\n    g_native_stage = std::move(stage);\n    return true;\n}\n\nbool CloseNativeSaveStage(const std::string& link, const std::string& device, const std::string& host) {\n    std::lock_guard admission(g_stage_admission);\n    const auto key = Upper(Normalize(device)), alias = Upper(Normalize(link));\n    const fs::path expected_host(host);\n    std::shared_ptr<NativeSaveStage> stage;\n    {\n        std::lock_guard lock(g_links_lock);\n        if (!g_native_stage || g_native_stage->device != key ||\n            g_native_stage->link != alias || g_native_stage->host != expected_host) return false;\n        stage = std::move(g_native_stage);\n        stage->closed = true;\n        const auto l = g_links.find(alias);\n        const auto d = g_devices.find(key);\n        // If a link was changed, preserve its new owner but reject publication.\n        if (l == g_links.end() || l->second != key) stage->failed = true;\n        else g_links.erase(l);\n        if (d == g_devices.end() || d->second != stage->host) stage->failed = true;\n        else g_devices.erase(d);\n    }\n    std::lock_guard lock(g_open_lock);\n    for (File* f : g_open) {\n        if (f->stage != stage) continue;\n        std::lock_guard io(f->io);\n        if (f->fp && std::fclose(f->fp) != 0) stage->failed = true;\n        f->fp = nullptr;\n    }\n    return !stage->failed;\n}\n\nbool DeleteSymbolicLink(const std::string& link) {"
      ],
      [
        "    const Disc::Entry* entry = nullptr;  // there: the file or folder, null when missing\n};",
        "    const Disc::Entry* entry = nullptr;  // there: the file or folder, null when missing\n    std::shared_ptr<NativeSaveStage> stage{};\n    std::string canonical{};\n};"
      ],
      [
        "        if (auto f = FileFromHandle(root_handle)) p = Normalize(f->xbox + \"\\\\\" + p);",
        "        if (auto f = FileFromHandle(root_handle)) {\n            if (f->stage && f->stage->closed) return {};\n            p = Normalize(f->xbox + \"\\\\\" + p);\n        }"
      ],
      [
        "    if (best->first == kCdRom) {",
        "    if (best->first.starts_with(kNativeSaveDevicePrefix)) {\n        auto stage = g_native_stage;\n        if (!stage || stage->device != best->first || stage->closed ||\n            stage->host != best->second) return {};\n        // The authenticated save slot has exactly one leaf. Never expose\n        // parent traversal or the surrounding Documents tree to this mount.\n        if (parts.empty()) return {stage->host.string(), false, nullptr, stage, stage->device};\n        if (parts.size() != 1 || Upper(parts[0]) != \"HULK.SAV\") return {};\n        return {(stage->host / \"HULK.SAV\").string(), false, nullptr, stage, stage->device + \"\\\\HULK.SAV\"};\n    }\n    if (best->first == kCdRom) {"
      ],
      [
        "uint32_t OpenDirectory(const std::string& host, bool exists, const OpenRequest& r) {",
        "uint32_t OpenDirectory(const std::string& host, bool exists, const OpenRequest& r, std::shared_ptr<NativeSaveStage> stage = {}) {"
      ],
      [
        "    f->xbox = Normalize(r.name);\n    f->dir = true;",
        "    f->xbox = Normalize(r.name);\n    f->stage = std::move(stage);\n    f->dir = true;"
      ],
      [
        "uint32_t OpenHostFile(const std::string& host, bool exists, const OpenRequest& r) {",
        "uint32_t OpenHostFile(const std::string& host, bool exists, const OpenRequest& r, std::shared_ptr<NativeSaveStage> stage = {}) {"
      ],
      [
        "    f->fp = fp;\n    f->delete_on_close = r.options & kDeleteOnClose;",
        "    f->fp = fp;\n    f->stage = std::move(stage);\n    f->delete_on_close = r.options & kDeleteOnClose;"
      ],
      [
        "uint32_t Open(uint32_t attrs, const OpenRequest& r) {\n    Target t = Resolve(r.name, R32(attrs));",
        "uint32_t Open(uint32_t attrs, const OpenRequest& r) {\n    std::lock_guard admission(g_stage_admission);\n    Target t = Resolve(r.name, R32(attrs));"
      ],
      [
        "    if ((r.options & kDirectoryFile) || is_dir) return OpenDirectory(t.host, exists, r);\n    return OpenHostFile(t.host, exists, r);",
        "    if (t.stage) {\n        const bool root = t.canonical == t.stage->device;\n        const auto st = fs::symlink_status(t.host, ec);\n        const bool missing = ec == std::errc::no_such_file_or_directory ||\n                             st.type() == fs::file_type::not_found;\n        if ((ec && !missing) || (root && !fs::is_directory(st)) ||\n            (!root && !missing && !fs::is_regular_file(st)) ||\n            (r.options & kDeleteOnClose) || ((r.options & kDirectoryFile) && !root)) {\n            IoStatus(r.iosb, kAccessDenied, 0);\n            return kAccessDenied;\n        }\n        OpenRequest canonical = r;\n        canonical.name = t.canonical;\n        if (root) return OpenDirectory(t.host, true, canonical, t.stage);\n        return OpenHostFile(t.host, !missing, canonical, t.stage);\n    }\n    if ((r.options & kDirectoryFile) || is_dir) return OpenDirectory(t.host, exists, r);\n    return OpenHostFile(t.host, exists, r);"
      ],
      [
        "void Seek(FILE* fp, uint64_t pos) {\n#ifdef _WIN32\n    _fseeki64(fp, int64_t(pos), SEEK_SET);\n#else\n    fseeko(fp, off_t(pos), SEEK_SET);\n#endif\n}",
        "bool Seek(FILE* fp, uint64_t pos) {\n    if (pos > uint64_t(INT64_MAX)) return false;\n#ifdef _WIN32\n    return _fseeki64(fp, int64_t(pos), SEEK_SET) == 0;\n#else\n    return fseeko(fp, off_t(pos), SEEK_SET) == 0;\n#endif\n}"
      ],
      [
        "    if (!f || (!f->fp && !f->entry)) return kInvalidHandle;\n    if (write && f->entry) return kAccessDenied;\n    ResetEvent(*f);\n    std::lock_guard<std::mutex> lock(f->io);\n    uint64_t pos = Offset(*f, a[7]);\n    if (f->fp) Seek(f->fp, pos);",
        "    if (!f) return kInvalidHandle;\n    std::lock_guard<std::mutex> lock(f->io);\n    if ((!f->fp && !f->entry) || (f->stage && f->stage->closed)) return kInvalidHandle;\n    if (write && f->entry) return kAccessDenied;\n    ResetEvent(*f);\n    uint64_t pos = Offset(*f, a[7]);\n    if (f->fp && !Seek(f->fp, pos)) {\n        if (write && f->stage) f->stage->failed = true;\n        return Finish(*f, kInvalidParameter, 0, c);\n    }"
      ],
      [
        "    if (write && n < len) return Finish(*f, kDiskFull, n, c);",
        "    if (write && n < len) {\n        if (f->stage) f->stage->failed = true;\n        return Finish(*f, kDiskFull, n, c);\n    }"
      ],
      [
        "    if (f.fp) std::fflush(f.fp);\n    return fs::file_size(f.host, ec);",
        "    if (f.fp && std::fflush(f.fp) != 0 && f.stage) f.stage->failed = true;\n    return fs::file_size(f.host, ec);"
      ],
      [
        "    if (!f) return kInvalidHandle;\n    std::memset(HostPtr(out), 0, a[3]);",
        "    if (!f) return kInvalidHandle;\n    std::lock_guard io(f->io);\n    if (f->stage && f->stage->closed) return kInvalidHandle;\n    std::memset(HostPtr(out), 0, a[3]);"
      ],
      [
        "    std::string host = ResolvePath(ReadAnsiString(in + 8), R32(in + 4));\n    if (host.empty()) return kObjectPathNotFound;",
        "    if (f.stage) return kAccessDenied;\n    Target target = Resolve(ReadAnsiString(in + 8), R32(in + 4));\n    if (target.stage) return kAccessDenied;\n    std::string host = std::move(target.host);\n    if (host.empty()) return kObjectPathNotFound;"
      ],
      [
        "void Resize(File& f, uint64_t size, bool end_of_file) {\n    if (!f.fp) return;\n    std::lock_guard<std::mutex> lock(f.io);\n    std::fflush(f.fp);\n    std::error_code ec;\n    if (end_of_file || size < fs::file_size(f.host, ec)) fs::resize_file(f.host, size, ec);\n}",
        "bool Resize(File& f, uint64_t size, bool end_of_file) {\n    std::lock_guard<std::mutex> lock(f.io);\n    if (!f.fp || (f.stage && f.stage->closed)) return false;\n    std::error_code ec;\n    bool ok = std::fflush(f.fp) == 0;\n    if (ok) {\n        if (end_of_file) fs::resize_file(f.host, size, ec);\n        else {\n            const auto old = fs::file_size(f.host, ec);\n            if (!ec && size < old) fs::resize_file(f.host, size, ec);\n        }\n    }\n    ok = ok && !ec;\n    if (!ok && f.stage) f.stage->failed = true;\n    return ok;\n}"
      ],
      [
        "KERNEL_EXPORT(0xF7, NtSetInformationFile) {\n    uint32_t in",
        "KERNEL_EXPORT(0xF7, NtSetInformationFile) {\n    std::lock_guard admission(g_stage_admission);\n    uint32_t in"
      ],
      [
        "    if (f->entry && cls != kFilePosition && cls != kFileBasic) return kAccessDenied;",
        "    if (f->stage && f->stage->closed) return kInvalidHandle;\n    if (f->stage && (cls == kFileDisposition || cls == kFileRename)) return kAccessDenied;\n    if (f->entry && cls != kFilePosition && cls != kFileBasic) return kAccessDenied;"
      ],
      [
        "            Resize(*f, R64(in), cls == kFileEndOfFile);",
        "            if (!Resize(*f, R64(in), cls == kFileEndOfFile) && f->stage) status = kDiskFull;"
      ],
      [
        "    if (!f || !f->dir) return kInvalidHandle;\n    if (!f->listed",
        "    if (!f || !f->dir) return kInvalidHandle;\n    std::lock_guard admission(g_stage_admission);\n    if (f->stage && f->stage->closed) return kInvalidHandle;\n    if (!f->listed"
      ],
      [
        "KERNEL_EXPORT(0xD8, NtDeleteFile) {\n    std::string host = ResolvePath(ObjectName(a[0]), R32(a[0]));",
        "KERNEL_EXPORT(0xD8, NtDeleteFile) {\n    std::lock_guard admission(g_stage_admission);\n    Target target = Resolve(ObjectName(a[0]), R32(a[0]));\n    if (target.stage) return kAccessDenied;\n    std::string host = std::move(target.host);"
      ],
      [
        "KERNEL_EXPORT(0xDB, NtFlushBuffersFile) {\n    if (auto f = FileFromHandle(a[0]))\n        if (f->fp) std::fflush(f->fp);\n    IoStatus(a[1], kSuccess, 0);\n    return kSuccess;\n}",
        "KERNEL_EXPORT(0xDB, NtFlushBuffersFile) {\n    auto f = FileFromHandle(a[0]);\n    if (!f) { IoStatus(a[1], kInvalidHandle, 0); return kInvalidHandle; }\n    std::lock_guard io(f->io);\n    uint32_t status = kSuccess;\n    if (f->stage && f->stage->closed) status = kInvalidHandle;\n    else if (f->fp && std::fflush(f->fp) != 0) {\n        if (f->stage) f->stage->failed = true;\n        status = kDiskFull;\n    }\n    IoStatus(a[1], status, 0);\n    return status;\n}"
      ],
      [
        "        case kFilePosition:\n            f->pos = R64(in);\n            break;",
        "        case kFilePosition: {\n            std::lock_guard io(f->io);\n            f->pos = R64(in);\n            break;\n        }"
      ],
      [
        "    if (status == kSuccess) IoStatus(a[1], kSuccess, 0);\n    return status;\n}\n\n// (handle, iosb, out, length, class): 16 GiB total",
        "    IoStatus(a[1], status, 0);\n    return status;\n}\n\n// (handle, iosb, out, length, class): 16 GiB total"
      ]
    ]
  ],
  [
    "runtime/kernel/kernel.h",
    "72f27125f0dffa3acc314586bce0cf5311695bbb",
    [
      [
        "void CloseFilesIn(const std::string& host);  // closes the guest's host files under a folder",
        "void CloseFilesIn(const std::string& host);  // closes the guest's host files under a folder\nbool MountNativeSaveStage(const std::string& link, const std::string& device, const std::string& host);\nbool CloseNativeSaveStage(const std::string& link, const std::string& device, const std::string& host);"
      ]
    ]
  ]
]

PREVIOUS_STAGE_KERNEL = [
  [
    "bool MountNativeSaveStage(const std::string& link, const std::string& device, const std::string& host) {\n    std::lock_guard admission(g_stage_admission);\n    const auto key = Upper(Normalize(device));\n    const auto alias = Upper(Normalize(link));\n    std::error_code ec;\n    if (!key.starts_with(kNativeSaveDevicePrefix) ||\n        !fs::is_directory(fs::symlink_status(host, ec)) || ec) return false;\n    auto stage = std::make_shared<NativeSaveStage>();\n    stage->host = fs::path(host);\n    stage->device = key;\n    stage->link = alias;\n    std::lock_guard lock(g_links_lock);\n    if (g_native_stage || g_links.count(alias) || g_devices.count(key)) return false;\n    // Roll back allocation failures without overwriting an unrelated mount.\n    try {\n        g_devices.emplace(key, stage->host);\n        g_links.emplace(alias, key);\n    } catch (...) {\n        g_devices.erase(key);\n        g_links.erase(alias);\n        return false;\n    }\n    g_native_stage = std::move(stage);\n    return true;\n}\n\nbool CloseNativeSaveStage(const std::string& link, const std::string& device, const std::string& host) {\n    std::lock_guard admission(g_stage_admission);\n    std::shared_ptr<NativeSaveStage> stage;\n    {\n        std::lock_guard lock(g_links_lock);\n        const auto key = Upper(Normalize(device)), alias = Upper(Normalize(link));\n        if (!g_native_stage || g_native_stage->device != key ||\n            g_native_stage->link != alias || g_native_stage->host != fs::path(host)) return false;\n        stage = std::move(g_native_stage);\n        stage->closed = true;\n        const auto l = g_links.find(alias);\n        const auto d = g_devices.find(key);\n        // If a link was changed, preserve its new owner but reject publication.\n        if (l == g_links.end() || Upper(l->second) != key) stage->failed = true;\n        else g_links.erase(l);\n        if (d == g_devices.end() || d->second != stage->host) stage->failed = true;\n        else g_devices.erase(d);\n    }\n    std::lock_guard lock(g_open_lock);\n    for (File* f : g_open) {\n        if (f->stage != stage) continue;\n        std::lock_guard io(f->io);\n        if (f->fp && std::fclose(f->fp) != 0) stage->failed = true;\n        f->fp = nullptr;\n    }\n    return !stage->failed;\n}\n\nbool DeleteSymbolicLink(const std::string& link) {",
    "bool DeleteSymbolicLink(const std::string& link) {"
  ],
  [
    "    if (t.stage) {\n        if ((r.options & kDeleteOnClose) || (r.options & kDirectoryFile && !is_dir)) {\n            IoStatus(r.iosb, kAccessDenied, 0);\n            return kAccessDenied;\n        }\n        OpenRequest canonical = r;\n        canonical.name = t.canonical;\n        if (is_dir) return OpenDirectory(t.host, exists, canonical, t.stage);\n        return OpenHostFile(t.host, exists, canonical, t.stage);\n    }\n    if ((r.options & kDirectoryFile) || is_dir) return OpenDirectory(t.host, exists, r);\n    return OpenHostFile(t.host, exists, r);",
    "    if ((r.options & kDirectoryFile) || is_dir) return OpenDirectory(t.host, exists, r);\n    return OpenHostFile(t.host, exists, r);"
  ],
  [
    "bool Resize(File& f, uint64_t size, bool end_of_file) {\n    std::lock_guard<std::mutex> lock(f.io);\n    if (!f.fp || (f.stage && f.stage->closed)) return false;\n    std::error_code ec;\n    bool ok = std::fflush(f.fp) == 0;\n    if (ok && (end_of_file || size < fs::file_size(f.host, ec))) fs::resize_file(f.host, size, ec);\n    ok = ok && !ec;\n    if (!ok && f.stage) f.stage->failed = true;\n    return ok;\n}",
    "void Resize(File& f, uint64_t size, bool end_of_file) {\n    if (!f.fp) return;\n    std::lock_guard<std::mutex> lock(f.io);\n    std::fflush(f.fp);\n    std::error_code ec;\n    if (end_of_file || size < fs::file_size(f.host, ec)) fs::resize_file(f.host, size, ec);\n}"
  ]
]
PREVIOUS_STAGE_CONTENT = [
  [
    "    if (!CloseNativeSaveStage(mount.link, mount.device, mount.host)) {\n        LOGE(\"Hulk: staged save I/O failed; committed progress untouched\");\n        return Complete(overlapped, kErrorFunctionFailed);\n    }",
    "    CloseFilesIn(mount.host);\n    DeleteSymbolicLink(mount.link);"
  ]
]

def checked_patch(source, pin, pairs):
    original = normalize_symbolic_link_name(source)
    for before, after in reversed(pairs):
        if original.count(after) == 1:
            original = original.replace(after, before)
    if pin == "6a1459da0ead66cfd6228d99c8dd5191afed615a":
        for previous, before in PREVIOUS_STAGE_KERNEL:
            if original.count(previous) == 1:
                original = original.replace(previous, before)
    if blob_hash(original) != pin or any(original.count(before) != 1 for before, _ in pairs):
        raise ValueError("Unexpected native save kernel source")
    for before, after in pairs:
        original = original.replace(before, after)
    return original

def patch(source):
    original = normalize_symbolic_link_name(source)
    for before, after in reversed(CONTENT_STAGE_PAIRS):
        if original.count(after) == 1:
            original = original.replace(after, before)
    for previous, before in PREVIOUS_STAGE_CONTENT:
        if original.count(previous) == 1:
            original = original.replace(previous, before)
    for before, after in PAIRS:
        if original.count(after) == 1:
            original = original.replace(after, before)
    if blob_hash(original) != PIN or any(original.count(before) != 1 for before, _ in PAIRS):
        raise ValueError("Unexpected XEXRecomp content source")
    for before, after in PAIRS:
        original = original.replace(before, after)
    for before, after in CONTENT_STAGE_PAIRS:
        if original.count(before) != 1:
            raise ValueError("Unexpected native stage content source")
        original = original.replace(before, after)
    return original

if __name__ == "__main__":
    sdk = Path(sys.argv[1])
    p = sdk / "runtime/xam/content.cpp"
    changes = [(p, patch(p.read_text(encoding="utf-8")))]
    for path, pin, pairs in KERNEL_STAGE_PATCHES:
        p = sdk / path
        changes.append((p, checked_patch(p.read_text(encoding="utf-8"), pin, pairs)))
    p = sdk / "runtime/kernel/boot.cpp"
    changes.append((p, patch_boot(p.read_text(encoding="utf-8"))))
    for p, result in changes:
        if p.read_text(encoding="utf-8") != result:
            p.write_text(result, encoding="utf-8", newline="\n")

    # Keep the SDK's internal mount helper distinct from the Win32
    # CreateSymbolicLinkW macro selected by UNICODE/_UNICODE.
    for relative, expected_count in SYMBOLIC_LINK_FILES.items():
        p = sdk / relative
        source = normalize_symbolic_link_name(p.read_text(encoding="utf-8"))
        actual_count = len(SYMBOLIC_LINK_OLD_RE.findall(source))
        if actual_count != expected_count:
            raise ValueError(
                f"Unexpected kernel symbolic-link helper count in {relative}: "
                f"{actual_count}"
            )
        p.write_text(
            SYMBOLIC_LINK_OLD_RE.sub(SYMBOLIC_LINK_NEW, source),
            encoding="utf-8",
            newline="\n",
        )
    print("Pinned native Hulk Documents save route, stage lifetime, and Unicode-safe kernel link ABI verified")
