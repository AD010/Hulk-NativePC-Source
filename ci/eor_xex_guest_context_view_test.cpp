#include "eor_xex_guest_context_view.h"

#include <cassert>
#include <cstdint>

namespace {
struct MockXexPpcContext {
    uint64_t r[32]{};
    double f[32]{};
    uint32_t fpscr = 0;
    uint64_t lr = 0;
};

uint32_t g_host_fp = 0x1F80u;
uint32_t ReadFp() noexcept { return g_host_fp; }
void WriteFp(uint32_t value) noexcept { g_host_fp = value; }
}

int main() {
    MockXexPpcContext source{};
    for (uint32_t i = 0; i < 32; ++i)
        source.r[i] = 0xABCDEF0000000000ull | i;
    source.f[1] = 123.25;
    source.f[2] = -987.5;
    source.lr = 0x82401234u;

    using View = hulk::eor::guest::XexPpcContextView<MockXexPpcContext>;
    View view(source, hulk::eor::guest::HostFpControl{&ReadFp, &WriteFp});

    assert(view.r1.u32 == 1u);
    assert(view.r3.u32 == 3u);
    assert(view.r11.u32 == 11u);
    assert(view.r3.u64 == source.r[3]);
    assert(view.r11.u64 == source.r[11]);
    assert(view.r31.u64 == source.r[31]);
    assert(view.f1.f64 == 123.25);
    assert(view.lr == source.lr);
    assert(view.fpscr.getcsr() == 0x1F80u);

    // A 32-bit GPR write changes only the low word, matching PPC union
    // semantics expected by the existing EoR guest hook code.
    const uint64_t old_r3_high = source.r[3] & 0xFFFFFFFF00000000ull;
    view.r3.u32 = 0x13579BDFu;
    assert((view.r3.u64 & 0xFFFFFFFF00000000ull) == old_r3_high);
    view.r4.u64 = 0x0123456789ABCDEFull;
    view.r11.u32 = 0x11223344u;
    view.r31.u32 = 0xAABBCCDDu;
    view.f1.f64 = -456.75;
    view.lr = 0x82654321u;
    view.fpscr.setcsr(0x5F80u);
    view.Commit();

    assert(source.r[3] == (old_r3_high | 0x13579BDFu));
    assert(source.r[4] == 0x0123456789ABCDEFull);
    assert(source.r[11] == 0xABCDEF0011223344ull);
    assert(source.r[31] == 0xABCDEF00AABBCCDDull);
    assert(source.f[1] == -456.75);
    assert(source.f[2] == -987.5);
    assert(source.r[2] == (0xABCDEF0000000000ull | 2u));
    assert(source.lr == 0x82654321u);
    assert(g_host_fp == 0x5F80u);

    source.r[3] = 0xFEDCBA9876543210ull;
    source.r[11] = 0x8877665544332211ull;
    source.f[1] = 19.5;
    source.lr = 0x82600000u;
    view.Refresh();
    assert(view.r3.u64 == source.r[3]);
    assert(view.f1.f64 == 19.5);
    assert(view.lr == 0x82600000u);
    return 0;
}
