#include <cassert>
#include <cmath>
#include <cstdint>

#include "cpu/ppc_ops.h"
#include "cpu/ppc_vmx.h"

static PPCVec bytes(std::uint8_t start) {
    PPCVec value{};
    for (std::uint32_t i = 0; i < 16; ++i) value[i] = static_cast<std::uint8_t>(start + i);
    return value;
}

int main() {
    {
        const PPCVec source = bytes(0);
        PPCVec indices{};
        for (std::uint32_t i = 0; i < 16; ++i) indices[i] = static_cast<std::uint8_t>(15 - i);
        indices[0] = 0x80;
        indices[1] = 0x1f;
        const PPCVec result = ppc_pshufb(source, indices);
        assert(result[0] == 0);
        assert(result[1] == 15);
        assert(result[2] == 13);
    }
    {
        const PPCVec a = bytes(0);
        const PPCVec b = bytes(16);
        PPCVec control{};
        for (std::uint32_t i = 0; i < 16; ++i) control[i] = (i & 1u) ? 0x10u : 0u;
        const PPCVec result = ppc_vperm(a, b, control);
        for (std::uint32_t i = 0; i < 16; ++i)
            assert(result[i] == ((i & 1u) ? 31u : 15u));
    }
    {
        const PPCf32x4 values{0.5f, 1.5f, -1.5f, -2.5f};
        const PPCf32x4 nearest = (PPCf32x4)ppc_vrfin((PPCVec)values);
        const PPCf32x4 down = (PPCf32x4)ppc_vrfim((PPCVec)values);
        const PPCf32x4 up = (PPCf32x4)ppc_vrfip((PPCVec)values);
        const PPCf32x4 zero = (PPCf32x4)ppc_vrfiz((PPCVec)values);
        assert(nearest[0] == 0.0f && nearest[1] == 2.0f);
        assert(nearest[2] == -2.0f && nearest[3] == -2.0f);
        const float negative_zero = ppc_round_nearest_even(-0.5f);
        assert(negative_zero == 0.0f && std::signbit(negative_zero));
        assert(down[0] == 0.0f && down[2] == -2.0f);
        assert(up[0] == 1.0f && up[2] == -1.0f);
        assert(zero[0] == 0.0f && zero[2] == -1.0f);
    }
    {
        const PPCs32x4 a{-1, 42, 65536, 32768};
        const PPCs32x4 b{65535, -4, 128, 999999};
        const PPCu16x8 result = (PPCu16x8)ppc_vpkswus((PPCVec)a, (PPCVec)b);
        assert(result[0] == 65535 && result[1] == 0 && result[2] == 128 && result[3] == 65535);
        assert(result[4] == 0 && result[5] == 42 && result[6] == 65535 && result[7] == 32768);
    }
    {
        const PPCu32x4 a{0, 65535, 65536, 0xffffffffu};
        const PPCu32x4 b{9, 8, 7, 6};
        const PPCu16x8 result = (PPCu16x8)ppc_vpkuwus((PPCVec)a, (PPCVec)b);
        assert(result[0] == 9 && result[1] == 8 && result[2] == 7 && result[3] == 6);
        assert(result[4] == 0 && result[5] == 65535 && result[6] == 65535 && result[7] == 65535);
    }
    {
        const PPCf32x4 a{100.0f, 1.0f, 2.0f, 3.0f};
        const PPCf32x4 b{100.0f, 2.0f, 3.0f, 4.0f};
        const PPCf32x4 dot3 = (PPCf32x4)ppc_vmsum3fp((PPCVec)a, (PPCVec)b);
        const PPCf32x4 dot4 = (PPCf32x4)ppc_vmsum4fp((PPCVec)a, (PPCVec)b);
        for (std::uint32_t i = 0; i < 4; ++i) {
            assert(dot3[i] == 20.0f);
            assert(dot4[i] == 10020.0f);
        }
        // DPPS reduction order is pairwise, not a left-to-right accumulator.
        const PPCf32x4 cancellation{1.0e20f, 1.0f, -1.0e20f, 1.0f};
        const PPCf32x4 ones{1.0f, 1.0f, 1.0f, 1.0f};
        const PPCf32x4 pairwise = (PPCf32x4)ppc_vmsum4fp(
            (PPCVec)cancellation, (PPCVec)ones);
        for (std::uint32_t i = 0; i < 4; ++i) assert(pairwise[i] == 0.0f);
        const PPCf32x4 xyz_cancellation{900.0f, 1.0e20f, -1.0e20f, 1.0f};
        const PPCf32x4 xyz = (PPCf32x4)ppc_vmsum3fp(
            (PPCVec)xyz_cancellation, (PPCVec)ones);
        for (std::uint32_t i = 0; i < 4; ++i) assert(xyz[i] == 0.0f);
    }
}
