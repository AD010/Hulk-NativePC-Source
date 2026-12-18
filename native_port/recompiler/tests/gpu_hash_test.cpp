#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace gpu {
uint64_t Hash64(const void* data, size_t size, uint64_t seed = 0);
}

namespace {
bool Check(const char* name, uint64_t actual, uint64_t expected) {
    if (actual == expected) return true;
    std::fprintf(stderr, "gpu::Hash64 %s: got 0x%016llX expected 0x%016llX\n",
                 name, static_cast<unsigned long long>(actual),
                 static_cast<unsigned long long>(expected));
    return false;
}
}

int main() {
    bool ok = true;
    ok &= Check("empty", gpu::Hash64(nullptr, 0), UINT64_C(0x0000000000000000));
    ok &= Check("empty-seeded", gpu::Hash64(nullptr, 0, UINT64_C(0x123456789ABCDEF0)),
                UINT64_C(0xC93A7B7967E0F2C9));
    ok &= Check("one-byte", gpu::Hash64("a", 1), UINT64_C(0x95DA58F99F363D7D));
    ok &= Check("seven-byte-tail", gpu::Hash64("abcdefg", 7),
                UINT64_C(0x47FEEBF6B8FD222C));
    ok &= Check("eight-byte-block", gpu::Hash64("abcdefgh", 8),
                UINT64_C(0x81EAE044C4E77BB6));
    ok &= Check("block-plus-tail", gpu::Hash64("abcdefghi", 9),
                UINT64_C(0x1F8BB66FC51BFB71));
    std::array<uint8_t, 32> sequence{};
    for (size_t i = 0; i < sequence.size(); ++i) sequence[i] = static_cast<uint8_t>(i);
    ok &= Check("multi-block", gpu::Hash64(sequence.data(), sequence.size()),
                UINT64_C(0xD925D5ADB2C9F9BC));
    ok &= Check("multi-block-seeded",
                gpu::Hash64(sequence.data(), sequence.size(), UINT64_C(0x55AA55AA55AA55AA)),
                UINT64_C(0x272D982B931AB02B));
    return ok ? 0 : 1;
}
