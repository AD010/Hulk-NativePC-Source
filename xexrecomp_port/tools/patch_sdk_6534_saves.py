#!/usr/bin/env python3
"""Install native Documents storage for the pinned direct XEXRecomp USA slot."""
from pathlib import Path
import sys
from patch_sdk_6534 import blob_hash
PIN = "644a9fabb9f5f12a8c3d0173d385df920359f93c"
PAIRS = [
  [
    "#include <algorithm>",
    "#include <algorithm>\n#include \"hulk_6534_save_slot.h\""
  ],
  [
    "std::string RootLink(const std::string& root) { return \"\\\\??\\\\\" + root + \":\"; }",
    "std::string RootLink(const std::string& root) { return \"\\\\??\\\\\" + root + \":\"; }\n\nnamespace native_save = ::hulk::xex6534::save_slot;\nstruct HulkMount {\n    fs::path root, stage;\n    native_save::Snapshot before;\n    std::u16string display;\n    std::string link, host;\n};\nstd::mutex g_hulk_save_lock;\nstd::optional<HulkMount> g_hulk_mount;\nbool HulkSaveType(uint32_t type) {\n    return LoadedImage().title_id == ::hulk::native_save::kHulkTitle &&\n        type == ::hulk::native_save::kSavedGame;\n}\nfs::path HulkSaveRoot() {\n    static const bool prepared = ::hulk::native_save::PrepareWindowsRoot(true);\n    return prepared ? ::hulk::native_save::ActiveSessionSaveRoot().Resolve(\n        ::hulk::native_save::kHulkTitle, ::hulk::native_save::kSavedGame) : fs::path{};\n}\nstd::u16string HulkDisplay(uint32_t data) {\n    std::u16string name;\n    for (uint32_t i = 0; i < kDisplayNameChars; ++i) {\n        auto c = static_cast<char16_t>(R16(data + kContentDisplayName + i * 2));\n        if (!c) break;\n        name.push_back(c);\n    }\n    return name;\n}\nbool HulkLegacyExists(uint32_t user) {\n    for (const auto& host : TypeHosts(user, ::hulk::native_save::kSavedGame)) {\n        if (host.empty()) continue;\n        if (fs::exists(native_save::Status(host))) {\n            if (!fs::is_directory(native_save::Status(host))) return true;\n            // The earlier direct SDK stored packages by display name. Any\n            // existing package requires an explicit legacy migration first.\n            for (const auto& entry : fs::directory_iterator(host))\n                if (entry.is_directory()) return true;\n        }\n    }\n    return false;\n}\nuint32_t CreateHulkContent(const Args& a, uint32_t overlapped) {\n    std::lock_guard lock(g_hulk_save_lock);\n    try {\n        if (g_hulk_mount || !::hulk::save::IsHulkSaveSlot(FileNameOf(a[2])))\n            return Complete(overlapped, kErrorInvalidParameter);\n        auto root = HulkSaveRoot();\n        if (root.empty() || !native_save::MountName(root))\n            return Complete(overlapped, kErrorFunctionFailed);\n        auto before = native_save::Inspect(root);\n        const bool exists = before.progress.has_value();\n        if (!exists && HulkLegacyExists(a[0])) {\n            LOGE(\"Hulk: legacy XEXRecomp save exists; migrate explicitly before opening the native slot\");\n            return Complete(overlapped, kErrorFunctionFailed);\n        }\n        const auto disposition = a[3] & kDispositionMask;\n        if (disposition == kCreateNew && exists) return Complete(overlapped, kErrorAlreadyExists);\n        if ((disposition == kOpenExisting || disposition == kTruncateExisting) && !exists)\n            return Complete(overlapped, kErrorPathNotFound);\n        if (disposition < kCreateNew || disposition > kTruncateExisting)\n            return Complete(overlapped, kErrorInvalidParameter);\n        auto display = HulkDisplay(a[2]);\n        if (display.empty()) display = before.display;\n        if (!::hulk::save::ValidMetadataName(display))\n            return Complete(overlapped, kErrorInvalidParameter);\n        auto link = RootLink(ReadCString(a[1]));\n        if (!QuerySymbolicLink(link).empty()) return Complete(overlapped, kErrorAlreadyExists);\n        auto stage = native_save::MakeStage(root);\n        auto host = native_save::MountName(stage);\n        if (!host) return Complete(overlapped, kErrorFunctionFailed);\n        if (exists && disposition != kCreateAlways && disposition != kTruncateExisting) {\n            if (!::hulk::save::CommitMetadata(stage / \"HULK.SAV\", before.progress->data(),\n                                             before.progress->size(), false))\n                return Complete(overlapped, kErrorFunctionFailed);\n        }\n        // Only the temporary sibling is mounted. Existing progress is not\n        // truncated by a console disposition or by an interrupted write.\n        auto console = PackagePath(a[0], a[2]);\n        MountFolder(console, *host);\n        if (!CreateSymbolicLink(link, console)) return Complete(overlapped, kErrorFunctionFailed);\n        g_hulk_mount.emplace(HulkMount{root, stage, std::move(before), std::move(display), link, *host});\n        if (a[4]) W32(a[4], exists ? kOpened : kCreated);\n        if (a[5]) W32(a[5], 0);\n        return Complete(overlapped, kErrorSuccess);\n    } catch (...) { return Complete(overlapped, kErrorFunctionFailed); }\n}\nbool SameHulkLink(std::string a, std::string b) {\n    auto fold = [](char c) { return c >= 'a' && c <= 'z' ? char(c - 'a' + 'A') : c; };\n    std::transform(a.begin(), a.end(), a.begin(), fold);\n    std::transform(b.begin(), b.end(), b.begin(), fold);\n    return a == b;\n}\nuint32_t CloseHulkContent(uint32_t overlapped) {\n    auto mount = std::move(*g_hulk_mount);\n    g_hulk_mount.reset();\n    CloseFilesIn(mount.host);\n    DeleteSymbolicLink(mount.link);\n    // The original game produces CRC-protected bytes. Reject partial\n    // writes instead of reporting success or replacing the old payload.\n    if (!native_save::Publish(mount.root, mount.stage, mount.before, mount.display)) {\n        LOGE(\"Hulk: native save commit refused; previous progress and stage retained where possible\");\n        return Complete(overlapped, kErrorFunctionFailed);\n    }\n    return Complete(overlapped, kErrorSuccess);\n}\n"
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
  ]
]
def patch(source):
    original = source
    for before, after in PAIRS:
        if original.count(after) == 1:
            original = original.replace(after, before)
    if blob_hash(original) != PIN or any(original.count(before) != 1 for before, _ in PAIRS):
        raise ValueError("Unexpected XEXRecomp content source")
    for before, after in PAIRS:
        original = original.replace(before, after)
    return original

if __name__ == "__main__":
    p = Path(sys.argv[1]) / "runtime/xam/content.cpp"
    src = p.read_text(encoding="utf-8")
    result = patch(src)
    if result != src:
        p.write_text(result, encoding="utf-8", newline="\n")
    print("Pinned native Hulk Documents save route verified")
