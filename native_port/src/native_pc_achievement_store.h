#pragma once

#include <cstdint>
#include <filesystem>
#include <mutex>
#include <string>
#include <vector>

namespace hulk::save {
struct NativeAchievementUnlock {
    uint32_t id = 0;
    uint64_t unlocked_at = 0;
    friend bool operator==(const NativeAchievementUnlock&, const NativeAchievementUnlock&) = default;
};
enum class NativeAchievementLoadStatus { Loaded, Missing, Corrupt, IoError };
enum class NativeAchievementUnlockStatus { Unlocked, AlreadyUnlocked, InvalidId, CorruptStore, IoError };

// Persistent PC-side unlock state. The title-specific catalog and verified
// gameplay trigger sites belong to the native game layer, not this storage ABI.
// File format: HULKACH1, version/header/count/CRC, then sorted 16-byte records.
class NativePcAchievementStore {
public:
    explicit NativePcAchievementStore(std::filesystem::path file);
    NativeAchievementLoadStatus Load();
    NativeAchievementUnlockStatus Unlock(uint32_t id, uint64_t unix_seconds = 0);
    bool Reset();
    bool IsUnlocked(uint32_t id) const;
    std::vector<NativeAchievementUnlock> Snapshot() const;
    std::string LastError() const;
    const std::filesystem::path& FilePath() const noexcept { return file_; }
private:
    NativeAchievementLoadStatus LoadLocked();
    bool PersistLocked();
    void SetError(std::string message);
    std::filesystem::path file_;
    mutable std::mutex mutex_;
    std::vector<NativeAchievementUnlock> unlocked_;
    bool loaded_ = false;
    std::string last_error_;
};
} // namespace hulk::save
