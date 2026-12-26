#include "../native_port/src/native_pc_achievement_store.h"
#include <cassert>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <vector>

namespace fs = std::filesystem;
namespace {
struct TempDirectory {
    fs::path path;
    TempDirectory() {
        path = fs::temp_directory_path() / ("hulk-achievement-store-" + std::to_string(
            std::chrono::steady_clock::now().time_since_epoch().count()));
        assert(fs::create_directories(path));
    }
    ~TempDirectory() { std::error_code ec; fs::remove_all(path, ec); }
};
std::vector<char> Read(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}
void Write(const fs::path& path, const std::vector<char>& bytes) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    assert(out);
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    out.close();
    assert(out);
}
}
int main() {
    using namespace hulk::save;
    TempDirectory temp;
    const auto file = temp.path / "Achievements" / "achievements.bin";
    NativePcAchievementStore store(file);
    assert(store.Load() == NativeAchievementLoadStatus::Missing);
    assert(store.Snapshot().empty());
    assert(store.Unlock(0, 1700000000) == NativeAchievementUnlockStatus::InvalidId);
    assert(store.Unlock(42, 1700000042) == NativeAchievementUnlockStatus::Unlocked);
    assert(store.Unlock(7, 1700000007) == NativeAchievementUnlockStatus::Unlocked);
    assert(store.Unlock(42, 1800000042) == NativeAchievementUnlockStatus::AlreadyUnlocked);
    assert(store.IsUnlocked(7) && store.IsUnlocked(42) && !store.IsUnlocked(99));
    const auto snapshot = store.Snapshot();
    assert(snapshot.size() == 2);
    assert((snapshot[0] == NativeAchievementUnlock{7, 1700000007}));
    assert((snapshot[1] == NativeAchievementUnlock{42, 1700000042}));

    NativePcAchievementStore reopened(file);
    assert(reopened.Load() == NativeAchievementLoadStatus::Loaded);
    assert(reopened.Snapshot() == snapshot);
    assert(reopened.Unlock(100, 1700000100) == NativeAchievementUnlockStatus::Unlocked);
    assert(fs::is_regular_file(file.string() + ".bak"));
    assert(!Read(file.string() + ".bak").empty());
    assert(reopened.Reset());
    assert(reopened.Snapshot().empty());
    NativePcAchievementStore after_reset(file);
    assert(after_reset.Load() == NativeAchievementLoadStatus::Loaded);
    assert(after_reset.Snapshot().empty());

    const auto corrupt = temp.path / "corrupt.bin";
    auto bytes = Read(file);
    assert(bytes.size() >= 24);
    bytes.back() ^= 0x40;
    Write(corrupt, bytes);
    const auto before = Read(corrupt);
    NativePcAchievementStore damaged(corrupt);
    assert(damaged.Load() == NativeAchievementLoadStatus::Corrupt);
    assert(damaged.Unlock(55, 1700000055) == NativeAchievementUnlockStatus::CorruptStore);
    assert(!damaged.Reset());
    assert(Read(corrupt) == before);
    assert(!damaged.LastError().empty());

    const auto truncated = temp.path / "truncated.bin";
    Write(truncated, std::vector<char>{'H','U','L','K'});
    NativePcAchievementStore short_store(truncated);
    assert(short_store.Load() == NativeAchievementLoadStatus::Corrupt);
    const auto directory = temp.path / "directory.bin";
    assert(fs::create_directory(directory));
    NativePcAchievementStore directory_store(directory);
    assert(directory_store.Load() == NativeAchievementLoadStatus::Corrupt);
    return 0;
}
