#include "native_pc_achievement_store.h"

#include "eor_crc32.h"
#include "native_save_commit.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstring>
#include <fstream>
#include <span>
#include <system_error>

namespace hulk::save {
namespace {
constexpr std::array<uint8_t, 8> kMagic{'H','U','L','K','A','C','H','1'};
constexpr uint32_t kVersion = 1;
constexpr uint32_t kHeaderBytes = 24;
constexpr uint32_t kRecordBytes = 16;
constexpr uint32_t kMaximumRecords = 4096;
constexpr size_t kMaximumFileBytes = size_t(kHeaderBytes) + size_t(kMaximumRecords) * kRecordBytes;

uint32_t ReadU32(const std::byte* p) noexcept {
    return uint32_t(std::to_integer<uint8_t>(p[0])) |
           (uint32_t(std::to_integer<uint8_t>(p[1])) << 8) |
           (uint32_t(std::to_integer<uint8_t>(p[2])) << 16) |
           (uint32_t(std::to_integer<uint8_t>(p[3])) << 24);
}
uint64_t ReadU64(const std::byte* p) noexcept {
    return uint64_t(ReadU32(p)) | (uint64_t(ReadU32(p + 4)) << 32);
}
void AppendU32(std::vector<std::byte>& out, uint32_t value) {
    for (unsigned lane = 0; lane < 4; ++lane)
        out.push_back(std::byte((value >> (lane * 8)) & 0xffu));
}
void AppendU64(std::vector<std::byte>& out, uint64_t value) {
    AppendU32(out, static_cast<uint32_t>(value));
    AppendU32(out, static_cast<uint32_t>(value >> 32));
}
uint64_t CurrentUnixSeconds() noexcept {
    const auto now = std::chrono::system_clock::now().time_since_epoch();
    const auto seconds = std::chrono::duration_cast<std::chrono::seconds>(now).count();
    return seconds > 0 ? static_cast<uint64_t>(seconds) : 0;
}
} // namespace

NativePcAchievementStore::NativePcAchievementStore(std::filesystem::path file)
    : file_(std::move(file)) {}

void NativePcAchievementStore::SetError(std::string message) {
    last_error_ = std::move(message);
}

NativeAchievementLoadStatus NativePcAchievementStore::Load() {
    std::lock_guard lock(mutex_);
    return LoadLocked();
}

NativeAchievementLoadStatus NativePcAchievementStore::LoadLocked() {
    if (loaded_) return NativeAchievementLoadStatus::Loaded;
    if (file_.empty() || file_.filename().empty() || !file_.is_absolute()) {
        SetError("Achievement store path must be an absolute file path");
        return NativeAchievementLoadStatus::IoError;
    }

    namespace fs = std::filesystem;
    std::error_code ec;
    const auto status = fs::symlink_status(file_, ec);
    if (ec == std::errc::no_such_file_or_directory || (!ec && !fs::exists(status))) {
        unlocked_.clear();
        loaded_ = true;
        last_error_.clear();
        return NativeAchievementLoadStatus::Missing;
    }
    if (ec) {
        SetError("Cannot inspect achievement store: " + ec.message());
        return NativeAchievementLoadStatus::IoError;
    }
    if (!fs::is_regular_file(status)) {
        SetError("Achievement store is not a regular file");
        return NativeAchievementLoadStatus::Corrupt;
    }

    const auto length = fs::file_size(file_, ec);
    if (ec) {
        SetError("Cannot read achievement store size: " + ec.message());
        return NativeAchievementLoadStatus::IoError;
    }
    if (length < kHeaderBytes || length > kMaximumFileBytes) {
        SetError("Achievement store length is outside the format bounds");
        return NativeAchievementLoadStatus::Corrupt;
    }

    std::vector<std::byte> bytes(static_cast<size_t>(length));
    std::ifstream input(file_, std::ios::binary);
    if (!input ||
        !input.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size())) ||
        input.peek() != std::char_traits<char>::eof() || input.bad()) {
        SetError("Achievement store read was incomplete");
        return NativeAchievementLoadStatus::IoError;
    }

    if (std::memcmp(bytes.data(), kMagic.data(), kMagic.size()) != 0 ||
        ReadU32(bytes.data() + 8) != kVersion ||
        ReadU32(bytes.data() + 12) != kHeaderBytes) {
        SetError("Achievement store magic, version or header size is invalid");
        return NativeAchievementLoadStatus::Corrupt;
    }

    const uint32_t count = ReadU32(bytes.data() + 16);
    if (count > kMaximumRecords ||
        bytes.size() != size_t(kHeaderBytes) + size_t(count) * kRecordBytes) {
        SetError("Achievement store record count or extent is invalid");
        return NativeAchievementLoadStatus::Corrupt;
    }

    const std::span<const std::byte> payload(bytes.data() + kHeaderBytes, bytes.size() - kHeaderBytes);
    if (hulk::eor::BufferCrc32(payload) != ReadU32(bytes.data() + 20)) {
        SetError("Achievement store payload CRC does not match");
        return NativeAchievementLoadStatus::Corrupt;
    }

    std::vector<NativeAchievementUnlock> decoded;
    decoded.reserve(count);
    uint32_t previous_id = 0;
    for (uint32_t index = 0; index < count; ++index) {
        const std::byte* record = bytes.data() + kHeaderBytes + size_t(index) * kRecordBytes;
        const uint32_t id = ReadU32(record);
        const uint32_t reserved = ReadU32(record + 4);
        const uint64_t unlocked_at = ReadU64(record + 8);
        if (id == 0 || id <= previous_id || reserved != 0 || unlocked_at == 0) {
            SetError("Achievement records are not canonical or contain invalid fields");
            return NativeAchievementLoadStatus::Corrupt;
        }
        decoded.push_back({id, unlocked_at});
        previous_id = id;
    }

    unlocked_.swap(decoded);
    loaded_ = true;
    last_error_.clear();
    return NativeAchievementLoadStatus::Loaded;
}

bool NativePcAchievementStore::PersistLocked() {
    if (file_.empty() || file_.filename().empty() || !file_.is_absolute() ||
        unlocked_.size() > kMaximumRecords)
        return false;

    std::vector<std::byte> bytes;
    bytes.reserve(kHeaderBytes + unlocked_.size() * kRecordBytes);
    for (uint8_t c : kMagic) bytes.push_back(std::byte(c));
    AppendU32(bytes, kVersion);
    AppendU32(bytes, kHeaderBytes);
    AppendU32(bytes, static_cast<uint32_t>(unlocked_.size()));
    const size_t crc_offset = bytes.size();
    AppendU32(bytes, 0);
    for (const auto& item : unlocked_) {
        AppendU32(bytes, item.id);
        AppendU32(bytes, 0);
        AppendU64(bytes, item.unlocked_at);
    }

    const auto payload = std::span<const std::byte>(bytes).subspan(kHeaderBytes);
    const uint32_t crc = hulk::eor::BufferCrc32(payload);
    for (unsigned lane = 0; lane < 4; ++lane)
        bytes[crc_offset + lane] = std::byte((crc >> (lane * 8)) & 0xffu);

    if (!CommitFlatFile(file_, bytes.data(), bytes.size(), true)) {
        SetError("Atomic achievement store commit failed");
        return false;
    }
    last_error_.clear();
    return true;
}

NativeAchievementUnlockStatus NativePcAchievementStore::Unlock(uint32_t id, uint64_t unix_seconds) {
    if (id == 0) return NativeAchievementUnlockStatus::InvalidId;
    std::lock_guard lock(mutex_);
    const auto load = LoadLocked();
    if (load == NativeAchievementLoadStatus::Corrupt)
        return NativeAchievementUnlockStatus::CorruptStore;
    if (load == NativeAchievementLoadStatus::IoError)
        return NativeAchievementUnlockStatus::IoError;

    const auto existing = std::lower_bound(
        unlocked_.begin(), unlocked_.end(), id,
        [](const NativeAchievementUnlock& entry, uint32_t value) { return entry.id < value; });
    if (existing != unlocked_.end() && existing->id == id)
        return NativeAchievementUnlockStatus::AlreadyUnlocked;

    if (unix_seconds == 0) unix_seconds = CurrentUnixSeconds();
    if (unix_seconds == 0) {
        SetError("System clock did not provide a valid Unix timestamp");
        return NativeAchievementUnlockStatus::IoError;
    }
    if (unlocked_.size() >= kMaximumRecords)
        return NativeAchievementUnlockStatus::IoError;

    const auto inserted = unlocked_.insert(existing, {id, unix_seconds});
    if (!PersistLocked()) {
        unlocked_.erase(inserted);
        return NativeAchievementUnlockStatus::IoError;
    }
    return NativeAchievementUnlockStatus::Unlocked;
}

bool NativePcAchievementStore::Reset() {
    std::lock_guard lock(mutex_);
    const auto load = LoadLocked();
    if (load == NativeAchievementLoadStatus::Corrupt || load == NativeAchievementLoadStatus::IoError)
        return false;
    auto previous = std::move(unlocked_);
    unlocked_.clear();
    if (!PersistLocked()) {
        unlocked_ = std::move(previous);
        return false;
    }
    return true;
}

bool NativePcAchievementStore::IsUnlocked(uint32_t id) const {
    if (id == 0) return false;
    std::lock_guard lock(mutex_);
    if (!loaded_) return false;
    const auto it = std::lower_bound(
        unlocked_.begin(), unlocked_.end(), id,
        [](const NativeAchievementUnlock& entry, uint32_t value) { return entry.id < value; });
    return it != unlocked_.end() && it->id == id;
}

std::vector<NativeAchievementUnlock> NativePcAchievementStore::Snapshot() const {
    std::lock_guard lock(mutex_);
    return unlocked_;
}
std::string NativePcAchievementStore::LastError() const {
    std::lock_guard lock(mutex_);
    return last_error_;
}
} // namespace hulk::save
