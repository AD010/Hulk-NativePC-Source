#pragma once
// Native Windows storage for the authenticated Hulk USA HULK.SAV slot.
// The original game serializer is retained; no retail-PC conversion.
#include "native_save_commit.h"
#include "native_windows_save_root.h"
#include "native_save_metadata.h"
#include <fstream>
#include <optional>
#include <vector>
#include <string>
#include <system_error>
#include <stdexcept>

namespace hulk::xex6534::save_slot {
namespace fs = std::filesystem;
using ::hulk::save::CommitMetadata;
using ::hulk::save::ValidOriginalUsaProgress;
using Bytes = std::vector<uint8_t>;

inline fs::path Payload(const fs::path& root) { return root / "HULK.SAV" / "HULK.SAV"; }
inline fs::path Header(const fs::path& root) { return root / "Headers" / "HULK.SAV.header"; }
// Missing and inaccessible are distinct. Never follow a link at the slot,
// metadata directory, or file names controlled by this adapter.
inline fs::file_status Status(const fs::path& path) {
    std::error_code ec;
    auto s = fs::symlink_status(path, ec);
    if (ec && ec != std::errc::no_such_file_or_directory)
        throw fs::filesystem_error("Cannot inspect native save", path, ec);
    return s;
}
inline bool DirectoryOrMissing(const fs::path& path) {
    auto s = Status(path);
    return !fs::exists(s) || fs::is_directory(s);
}
inline bool Layout(const fs::path& root) {
    if (root.empty() || !root.is_absolute()) return false;
    const auto root_status = Status(root);
    // A not-yet-created title root is a valid empty slot namespace. Do not
    // create it during startup or enumeration; MakeStage is the first writer.
    if (!fs::exists(root_status))
        return DirectoryOrMissing(root / "HULK.SAV") &&
               DirectoryOrMissing(root / "Headers");
    return fs::is_directory(root_status) &&
        DirectoryOrMissing(root / "HULK.SAV") &&
        DirectoryOrMissing(root / "Headers");
}
inline Bytes Read(const fs::path& path, size_t maximum) {
    if (!fs::is_regular_file(Status(path))) throw std::runtime_error("Invalid save file");
    auto n = fs::file_size(path);
    if (!n || n > maximum) throw std::runtime_error("Invalid save length");
    Bytes bytes(static_cast<size_t>(n));
    std::ifstream in(path, std::ios::binary);
    if (!in.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(n)) ||
        in.peek() != std::char_traits<char>::eof() || in.bad())
        throw std::runtime_error("Incomplete save read");
    return bytes;
}
struct Snapshot {
    std::optional<Bytes> progress;
    std::optional<Bytes> metadata;
    std::u16string display;
};
inline Snapshot Inspect(const fs::path& root) {
    if (!Layout(root)) throw std::runtime_error("Invalid native save directory");
    Snapshot s;
    if (fs::exists(Status(Payload(root)))) {
        s.progress = Read(Payload(root), ::hulk::save::kLegacyProgressMaximum);
        if (!ValidOriginalUsaProgress(s.progress->data(), s.progress->size()))
            throw std::runtime_error("Invalid USA save envelope");
    }
    if (fs::exists(Status(Header(root)))) {
        s.metadata = Read(Header(root), ::hulk::save::kLegacyMetadataSize);
        auto name = ::hulk::save::DecodeCompatibleSaveMetadata(s.metadata->data(), s.metadata->size());
        if (!name || !s.progress) throw std::runtime_error("Incomplete native save slot");
        s.display = std::move(*name);
    }
    return s;
}
// The SDK currently represents host mounts and file I/O with narrow strings.
// Reject non-round-tripping paths instead of redirecting them or mangling
// the Windows user's Documents folder. Wide VFS conversion remains separate.
inline std::optional<std::string> MountName(const fs::path& path) noexcept {
    try {
        auto narrow = path.string();
        if (narrow.empty() || fs::path(narrow) != path) return {};
        return narrow;
    } catch (...) { return {}; }
}
inline fs::path MakeStage(const fs::path& root) {
    if (!Layout(root)) throw std::runtime_error("Invalid native save root");
    auto headers = root / "Headers";
    fs::create_directories(headers);
    static std::atomic<uint64_t> seq{0};
    for (unsigned n = 0; n != 64; ++n) {
        const auto stamp = uint64_t(std::chrono::steady_clock::now().time_since_epoch().count());
        auto stage = headers / ("xex-stage-" + std::to_string(stamp) + "-" + std::to_string(seq++));
        std::error_code ec;
        if (fs::create_directory(stage, ec)) return stage;
        if (ec && ec != std::errc::file_exists) throw fs::filesystem_error("Cannot create save stage", stage, ec);
    }
    throw std::runtime_error("Cannot allocate save stage");
}
// One session per title process, no concurrent game instance supported.
// Refuse an intervening change to the committed save; do not pick a winner.
inline bool Publish(const fs::path& root, const fs::path& stage,
                    const Snapshot& before, std::u16string_view display) noexcept {
    try {
        if (!Layout(root) || stage.parent_path() != root / "Headers" ||
            !stage.filename().string().starts_with("xex-stage-") ||
            !fs::is_directory(Status(stage))) return false;
        // The original known slot contains only HULK.SAV. Do not discard
        // unexpected guest files or directories on publication.
        size_t entries = 0;
        for (const auto& entry : fs::directory_iterator(stage)) {
            if (++entries != 1 || !fs::is_regular_file(entry.symlink_status()) ||
                !::hulk::save::IsHulkSaveSlot(entry.path().filename().string())) return false;
        }
        if (entries != 1) return false;
        auto data = Read(stage / "HULK.SAV", ::hulk::save::kLegacyProgressMaximum);
        if (!ValidOriginalUsaProgress(data.data(), data.size())) return false;
        auto now = Inspect(root);
        if (now.progress != before.progress || now.metadata != before.metadata) return false;
        auto meta = ::hulk::save::EncodeNativeMetadata(display);
        if (!meta) return false;
        // Commit progress first. A missing metadata file is an established
        // directory-only fallback, and existing metadata remains readable.
        // CommitMetadata preserves the previous complete payload on replacement.
        if ((!now.progress || *now.progress != data) &&
            !CommitMetadata(Payload(root), data.data(), data.size(), bool(now.progress))) return false;
        if ((!now.metadata || *now.metadata != *meta) &&
            !CommitMetadata(Header(root), meta->data(), meta->size(), bool(now.metadata))) return false;
        // Do not remove the stage on failure. Its bytes can be examined or
        // recovered explicitly without touching the committed save.
        std::error_code ec;
        fs::remove(stage / "HULK.SAV", ec);
        if (!ec) fs::remove(stage, ec); // never recursively delete a stage
        return true;
    } catch (...) { return false; }
}
} // namespace hulk::xex6534::save_slot
