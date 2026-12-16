#pragma once
// Direct XEXRecomp NativePC single-slot storage.
// The file lives beside the official Windows PC saves. Xbox USA bytes remain
// in their original format until the complete PC serializer is verified.
#include "native_save_commit.h"
#include "native_windows_save_root.h"
#include "native_save_metadata.h"
#include <fstream>
#include <optional>
#include <vector>
#include <string>
#include <string_view>
#include <system_error>
#include <stdexcept>

namespace hulk::xex6534::save_slot {
namespace fs = std::filesystem;
using ::hulk::save::CommitFlatFile;
using ::hulk::save::ValidOriginalUsaProgress;
using Bytes = std::vector<uint8_t>;

inline fs::file_status Status(const fs::path& path) {
    std::error_code ec;
    auto s = fs::symlink_status(path, ec);
    if (ec && ec != std::errc::no_such_file_or_directory)
        throw fs::filesystem_error("Cannot inspect native save", path, ec);
    return s;
}
inline std::string FoldAscii(std::string value) {
    for (auto& c : value)
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
    return value;
}
inline fs::path ExistingLeaf(const fs::path& root, std::string_view wanted) {
    if (!fs::is_directory(Status(root))) return root / wanted;
    const auto folded = FoldAscii(std::string(wanted));
    for (const auto& entry : fs::directory_iterator(root)) {
        if (FoldAscii(entry.path().filename().string()) == folded)
            return entry.path();
    }
    return root / wanted;
}
inline Bytes Read(const fs::path& path, size_t maximum) {
    if (!fs::is_regular_file(Status(path))) throw std::runtime_error("Invalid save file");
    const auto n = fs::file_size(path);
    if (!n || n > maximum) throw std::runtime_error("Invalid save length");
    Bytes bytes(static_cast<size_t>(n));
    std::ifstream in(path, std::ios::binary);
    if (!in.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(n)) ||
        in.peek() != std::char_traits<char>::eof() || in.bad())
        throw std::runtime_error("Incomplete save read");
    return bytes;
}
inline fs::path SelectPayload(const fs::path& root) {
    std::optional<fs::path> first_free;
    for (unsigned i = 0; i != 10; ++i) {
        std::string leaf;
        if (i == 0) leaf = "HULK.SAV";
        else if (i == 1) leaf = "HULK_NATIVE.SAV";
        else leaf = "HULK_NATIVE_" + std::to_string(i) + ".SAV";
        const auto path = ExistingLeaf(root, leaf);
        const auto status = Status(path);
        if (!fs::exists(status)) {
            if (!first_free) first_free = path;
            continue;
        }
        // Only an authenticated USA envelope is ours. A pre-existing retail
        // PC HULK.SAV, corrupt file, directory or link is never overwritten.
        if (!fs::is_regular_file(status)) continue;
        try {
            const auto bytes = Read(path, ::hulk::save::kLegacyProgressMaximum);
            if (ValidOriginalUsaProgress(bytes.data(), bytes.size())) return path;
        } catch (...) {}
    }
    return first_free.value_or(fs::path{});
}
inline fs::path Payload(const fs::path& root) { return SelectPayload(root); }
inline fs::path Payload(const fs::path& root, std::string_view leaf) {
    return root / fs::path(leaf);
}
inline bool Layout(const fs::path& root) {
    if (root.empty() || !root.is_absolute()) return false;
    const auto status = Status(root);
    return !fs::exists(status) || fs::is_directory(status);
}
struct Snapshot {
    std::optional<Bytes> progress;
    std::string leaf;
    std::u16string display = u"The Incredible Hulk";
};
inline bool MigratePreviousNestedSlot(const fs::path& root) noexcept {
    try {
        const auto old_root = root / "NativePC" / "SavedGames";
        const auto old_payload = old_root / "HULK.SAV" / "HULK.SAV";
        const auto old_status = Status(old_payload);
        if (!fs::exists(old_status)) return true;
        if (!fs::is_regular_file(old_status)) return false;
        const auto bytes = Read(old_payload, ::hulk::save::kLegacyProgressMaximum);
        if (!ValidOriginalUsaProgress(bytes.data(), bytes.size())) return false;
        const auto destination = SelectPayload(root);
        if (destination.empty()) return false;
        const auto destination_status = Status(destination);
        if (fs::exists(destination_status)) {
            const auto current = Read(destination, ::hulk::save::kLegacyProgressMaximum);
            if (current != bytes) return true;
        } else if (!CommitFlatFile(destination, bytes.data(), bytes.size(), false)) {
            return false;
        }
        if (Read(destination, ::hulk::save::kLegacyProgressMaximum) != bytes) return false;

        const auto old_header = old_root / "Headers" / "HULK.SAV.header";
        const auto header_status = Status(old_header);
        if (fs::exists(header_status)) {
            if (!fs::is_regular_file(header_status)) return true;
            const auto metadata = Read(old_header, ::hulk::save::kLegacyMetadataSize);
            if (!::hulk::save::DecodeCompatibleSaveMetadata(
                    metadata.data(), metadata.size())) return true;
        }
        const auto package_dir = old_root / "HULK.SAV";
        bool package_simple = true;
        for (const auto& entry : fs::directory_iterator(package_dir)) {
            if (entry.path() != old_payload || !entry.is_regular_file()) {
                package_simple = false; break;
            }
        }
        bool headers_simple = true;
        const auto headers_dir = old_root / "Headers";
        if (fs::exists(Status(headers_dir))) {
            if (!fs::is_directory(Status(headers_dir))) headers_simple = false;
            else for (const auto& entry : fs::directory_iterator(headers_dir)) {
                if (entry.path() != old_header || !entry.is_regular_file()) {
                    headers_simple = false; break;
                }
            }
        }
        if (package_simple && headers_simple) {
            std::error_code ec;
            fs::remove(old_payload, ec);
            if (!ec) fs::remove(package_dir, ec);
            if (!ec && fs::exists(Status(old_header))) fs::remove(old_header, ec);
            if (!ec && fs::exists(Status(headers_dir))) fs::remove(headers_dir, ec);
            if (!ec) fs::remove(old_root, ec);
            if (!ec) fs::remove(old_root.parent_path(), ec);
        }
        return true;
    } catch (...) { return false; }
}
inline Snapshot Inspect(const fs::path& root) {
    if (!Layout(root)) throw std::runtime_error("Invalid native save directory");
    if (!MigratePreviousNestedSlot(root))
        throw std::runtime_error("Legacy NativePC save migration failed; original files retained");
    Snapshot s;
    const auto payload = SelectPayload(root);
    if (payload.empty()) throw std::runtime_error("No safe HULK save filename is available");
    s.leaf = payload.filename().string();
    const auto status = Status(payload);
    if (fs::exists(status)) {
        s.progress = Read(payload, ::hulk::save::kLegacyProgressMaximum);
        if (!ValidOriginalUsaProgress(s.progress->data(), s.progress->size()))
            throw std::runtime_error("Invalid USA save envelope");
    }
    return s;
}
inline std::optional<std::string> MountName(const fs::path& path) noexcept {
    try {
        auto narrow = path.string();
        if (narrow.empty() || fs::path(narrow) != path) return {};
        return narrow;
    } catch (...) { return {}; }
}
inline fs::path MakeStage(const fs::path& root) {
    if (!Layout(root)) throw std::runtime_error("Invalid native save root");
    std::error_code ec;
    fs::create_directories(root, ec); // first actual write, never startup/listing
    if (ec || !fs::is_directory(Status(root)))
        throw fs::filesystem_error("Cannot create flat save folder", root, ec);
    static std::atomic<uint64_t> seq{0};
    for (unsigned n = 0; n != 64; ++n) {
        const auto stamp = uint64_t(std::chrono::steady_clock::now().time_since_epoch().count());
        auto stage = root / (".hulk-save-stage-" + std::to_string(stamp) + "-" + std::to_string(seq++));
        ec.clear();
        if (fs::create_directory(stage, ec)) return stage;
        if (ec && ec != std::errc::file_exists)
            throw fs::filesystem_error("Cannot create save stage", stage, ec);
    }
    throw std::runtime_error("Cannot allocate save stage");
}
inline bool Publish(const fs::path& root, const fs::path& stage,
                    const Snapshot& before, std::u16string_view display) noexcept {
    (void)display;
    try {
        if (!Layout(root) || stage.parent_path() != root ||
            !stage.filename().string().starts_with(".hulk-save-stage-") ||
            !fs::is_directory(Status(stage))) return false;
        size_t entries = 0;
        for (const auto& entry : fs::directory_iterator(stage)) {
            if (++entries != 1 || !fs::is_regular_file(entry.symlink_status()) ||
                FoldAscii(entry.path().filename().string()) != "HULK.SAV") return false;
        }
        if (entries != 1) return false;
        auto data = Read(stage / "HULK.SAV", ::hulk::save::kLegacyProgressMaximum);
        if (!ValidOriginalUsaProgress(data.data(), data.size())) return false;
        auto now = Inspect(root);
        if (now.leaf != before.leaf || now.progress != before.progress) return false;
        const auto destination = Payload(root, before.leaf);
        if (destination.empty()) return false;
        if ((!now.progress || *now.progress != data) &&
            !CommitFlatFile(destination, data.data(), data.size(), bool(now.progress))) return false;
        if (Read(destination, ::hulk::save::kLegacyProgressMaximum) != data) return false;
        std::error_code ec;
        fs::remove(stage / "HULK.SAV", ec);
        if (!ec) fs::remove(stage, ec);
        return !ec;
    } catch (...) { return false; }
}
} // namespace hulk::xex6534::save_slot
