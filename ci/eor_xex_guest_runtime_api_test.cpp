#include "eor_guest_memory_range.h"
#include "eor_xex_guest_context_view.h"
#include "xex_guest_runtime_api.h"

#include <cassert>
#include <cstdint>
#include <type_traits>

namespace {
struct NestedState {
    uint32_t last_guest = 0;
    uint32_t calls = 0;
};

int32_t NestedCall(void* opaque, uint32_t guest, const uint32_t* args,
                   uint32_t count, uint32_t* result) {
    auto& state = *static_cast<NestedState*>(opaque);
    state.last_guest = guest;
    ++state.calls;
    if (result) {
        uint32_t value = guest;
        for (uint32_t i = 0; i < count; ++i) value ^= args[i];
        *result = value;
    }
    return 0;
}

int32_t SourceCall(void*, const HulkXexGuestCallV1*) { return 0; }
}

int main() {
    static_assert(HULK_XEX_GUEST_ADDRESS_SPACE_BYTES == (uint64_t{1} << 32));
    static_assert(HULK_XEX_GUEST_PHYSICAL_4K_WINDOW == 0xE0000000u);
    static_assert(HULK_XEX_GUEST_PHYSICAL_4K_HOST_BIAS == 0x1000u);
    static_assert(HULK_XEX_D3DDEVICE_END_VERTICES == 0x8288D8F8u);
    static_assert(std::is_standard_layout_v<HulkXexHostServicesV1>);
    static_assert(std::is_trivially_copyable_v<HulkXexGuestCallV1>);

    HulkXexPpcRegistersV1 registers{};
    for (uint32_t i = 0; i < 32; ++i)
        registers.r[i] = 0xABCDEF0000000000ull | i;
    registers.f[1] = 123.25;
    registers.f[2] = -987.5;
    registers.lr = 0x82401234u;

    hulk::eor::guest::XexPpcContextView<HulkXexPpcRegistersV1> view(registers);
    assert(view.r1.u32 == 1u);
    assert(view.r3.u64 == registers.r[3]);
    assert(view.r4.u64 == registers.r[4]);
    assert(view.r5.u64 == registers.r[5]);
    assert(view.r6.u64 == registers.r[6]);
    assert(view.r7.u64 == registers.r[7]);
    assert(view.r8.u64 == registers.r[8]);
    assert(view.r9.u64 == registers.r[9]);
    assert(view.r10.u64 == registers.r[10]);
    assert(view.r27.u64 == registers.r[27]);
    assert(view.r28.u64 == registers.r[28]);
    assert(view.r31.u64 == registers.r[31]);
    assert(view.f1.f64 == 123.25);
    assert(view.lr == 0x82401234u);

    const uint64_t old_high = registers.r[3] & 0xFFFFFFFF00000000ull;
    view.r3.u32 = 0x13579BDFu;
    view.r4.u64 = 0x0123456789ABCDEFull;
    view.r31.u32 = 0xAABBCCDDu;
    view.f1.f64 = -456.75;
    view.lr = 0x82654321u;
    view.Commit();

    assert(registers.r[3] == (old_high | 0x13579BDFu));
    assert(registers.r[4] == 0x0123456789ABCDEFull);
    assert(registers.r[31] == 0xABCDEF00AABBCCDDull);
    assert(registers.r[2] == (0xABCDEF0000000000ull | 2u));
    assert(registers.f[1] == -456.75);
    assert(registers.f[2] == -987.5);
    assert(registers.lr == 0x82654321u);

    // XEX reserves the same 4-GB guest VA map consumed by EoR's guarded
    // reader. The high 4-KB physical alias has one extra host page.
    constexpr uintptr_t base = uintptr_t{0x100000000ull};
    const auto range = hulk::eor::xdk::memory::PlanGuestMemoryRange(
        base, HULK_XEX_GUEST_PHYSICAL_4K_WINDOW - 16u, 32u);
    assert(range);
    assert(range->count == 2u);
    assert(range->parts[0].address == base + HULK_XEX_GUEST_PHYSICAL_4K_WINDOW - 16u);
    assert(range->parts[0].size == 16u);
    assert(range->parts[1].address == base + HULK_XEX_GUEST_PHYSICAL_4K_WINDOW +
                                                HULK_XEX_GUEST_PHYSICAL_4K_HOST_BIAS);
    assert(range->parts[1].size == 16u);

    NestedState nested{};
    const uint32_t args[]{0x1234u, 0x5678u};
    uint32_t result = 0;
    assert(NestedCall(&nested, 0x825B8270u, args, 2u, &result) == 0);
    assert(nested.calls == 1u && nested.last_guest == 0x825B8270u);
    assert(result == (0x825B8270u ^ 0x1234u ^ 0x5678u));

    HulkXexGuestCallV1 call{};
    call.struct_size = sizeof(call);
    call.abi_version = HULK_XEX_GUEST_BRIDGE_ABI_V1;
    call.guest_function = HULK_XEX_D3DDEVICE_DRAW_INDEXED_VERTICES;
    call.registers = registers;
    call.guest_memory_base = reinterpret_cast<void*>(base);
    call.guest_memory_size = HULK_XEX_GUEST_ADDRESS_SPACE_BYTES;
    call.guest_thread_token = &nested;
    call.nested_guest_call = &NestedCall;
    assert(call.struct_size == sizeof(HulkXexGuestCallV1));
    assert(call.abi_version == 1u);
    assert(call.guest_function == 0x8288E318u);
    assert(call.guest_memory_size == (uint64_t{1} << 32));

    HulkXexHostServicesV1 services{};
    services.struct_size = sizeof(services);
    services.abi_version = HULK_XEX_GUEST_BRIDGE_ABI_V1;
    services.source_call = &SourceCall;
    assert(services.struct_size == sizeof(HulkXexHostServicesV1));
    assert(services.source_call(&services, &call) == HULK_XEX_BRIDGE_OK);
    return 0;
}
