#include <cstddef>
#include <cstdint>
#include <cstring>

namespace gpu {

// Source-compatible implementation of the pinned XEXRecomp shader cache key.
// Keep this primitive independent of the retired DXC/D3D compiler subsystem.
uint64_t Hash64(const void* data, size_t size, uint64_t seed) {
    constexpr uint64_t kMul = 0x9E3779B97F4A7C15ull;
    const auto* bytes = static_cast<const uint8_t*>(data);
    uint64_t hash = seed ^ (size * kMul);
    size_t offset = 0;
    for (; offset + 8 <= size; offset += 8) {
        uint64_t word;
        std::memcpy(&word, bytes + offset, sizeof(word));
        hash = (hash ^ word) * kMul;
        hash ^= hash >> 29;
    }
    uint64_t tail = 0;
    if (offset != size) std::memcpy(&tail, bytes + offset, size - offset);
    hash = (hash ^ tail) * kMul;
    return hash ^ (hash >> 32);
}

} // namespace gpu
