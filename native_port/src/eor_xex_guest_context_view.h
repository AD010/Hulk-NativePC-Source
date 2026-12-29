#pragma once

#include <cstdint>
#include <type_traits>
#include <utility>

#if defined(_M_IX86) || defined(_M_X64) || defined(__i386__) || defined(__x86_64__)
#include <xmmintrin.h>
#endif

// The pinned ReXGlue PPCContext and the XEXRecomp PPCContext are different
// ABIs. This view exposes only the registers consumed by the existing EoR
// source-observation bridge. It is deliberately a snapshot with explicit
// Refresh/Commit boundaries, not a reinterpret_cast or a layout overlay.
namespace hulk::eor::guest {

union RegisterValue {
    int8_t s8;
    uint8_t u8;
    int16_t s16;
    uint16_t u16;
    int32_t s32;
    uint32_t u32;
    int64_t s64;
    uint64_t u64;
    float f32;
    double f64;
};

class HostFpControl {
public:
    using Read = uint32_t (*)() noexcept;
    using Write = void (*)(uint32_t) noexcept;

    constexpr HostFpControl(Read read = &ReadNative, Write write = &WriteNative) noexcept
        : read_(read), write_(write) {}

    uint32_t getcsr() const noexcept { return read_ ? read_() : 0; }
    void setcsr(uint32_t value) const noexcept {
        if (write_) write_(value);
    }

private:
    static uint32_t ReadNative() noexcept {
#if defined(_M_IX86) || defined(_M_X64) || defined(__i386__) || defined(__x86_64__)
        return _mm_getcsr();
#else
        return 0;
#endif
    }

    static void WriteNative(uint32_t value) noexcept {
#if defined(_M_IX86) || defined(_M_X64) || defined(__i386__) || defined(__x86_64__)
        _mm_setcsr(value);
#else
        (void)value;
#endif
    }

    Read read_;
    Write write_;
};

// XEXRecomp's generated PPCContext stores GPRs in uint64_t r[32], FPRs in
// double f[32], and LR in a uint64_t. Keep the field spellings used by the
// established EoR bridge while copying values at a clear ABI boundary.
template <class XexContext>
class XexPpcContextView {
    using GprStorage = std::remove_cvref_t<decltype(std::declval<XexContext&>().r[0])>;
    using FprStorage = std::remove_cvref_t<decltype(std::declval<XexContext&>().f[0])>;

    static_assert(std::is_same_v<GprStorage, uint64_t>,
                  "Unexpected XEXRecomp GPR storage ABI");
    static_assert(std::is_same_v<FprStorage, double>,
                  "Unexpected XEXRecomp FPR storage ABI");
    static_assert(std::is_same_v<std::remove_cvref_t<decltype(std::declval<XexContext&>().lr)>, uint64_t>,
                  "Unexpected XEXRecomp LR storage ABI");

private:
    XexContext* source_;

public:
    RegisterValue r1{};
    RegisterValue r3{};
    RegisterValue r4{};
    RegisterValue r5{};
    RegisterValue r6{};
    RegisterValue r7{};
    RegisterValue r8{};
    RegisterValue r9{};
    RegisterValue r10{};
    RegisterValue r11{};
    RegisterValue r13{};
    RegisterValue r19{};
    RegisterValue r23{};
    RegisterValue r24{};
    RegisterValue r27{};
    RegisterValue r28{};
    RegisterValue r30{};
    RegisterValue r31{};

    RegisterValue f1{};
    uint64_t lr = 0;
    HostFpControl fpscr{};

    explicit XexPpcContextView(XexContext& source,
                               HostFpControl fp_control = {}) noexcept
        : source_(&source), fpscr(fp_control) {
        Refresh();
    }

    void Refresh() noexcept {
        r1.u64 = source_->r[1];
        r3.u64 = source_->r[3];
        r4.u64 = source_->r[4];
        r5.u64 = source_->r[5];
        r6.u64 = source_->r[6];
        r7.u64 = source_->r[7];
        r8.u64 = source_->r[8];
        r9.u64 = source_->r[9];
        r10.u64 = source_->r[10];
        r11.u64 = source_->r[11];
        r13.u64 = source_->r[13];
        r19.u64 = source_->r[19];
        r23.u64 = source_->r[23];
        r24.u64 = source_->r[24];
        r27.u64 = source_->r[27];
        r28.u64 = source_->r[28];
        r30.u64 = source_->r[30];
        r31.u64 = source_->r[31];
        f1.f64 = source_->f[1];
        lr = source_->lr;
    }

    // Write only the guest registers represented by this view. All other
    // GPR/FPR/VMX/CR/CTR/FPSCR state remains owned by XEXRecomp unchanged.
    void Commit() noexcept {
        source_->r[1] = r1.u64;
        source_->r[3] = r3.u64;
        source_->r[4] = r4.u64;
        source_->r[5] = r5.u64;
        source_->r[6] = r6.u64;
        source_->r[7] = r7.u64;
        source_->r[8] = r8.u64;
        source_->r[9] = r9.u64;
        source_->r[10] = r10.u64;
        source_->r[11] = r11.u64;
        source_->r[13] = r13.u64;
        source_->r[19] = r19.u64;
        source_->r[23] = r23.u64;
        source_->r[24] = r24.u64;
        source_->r[27] = r27.u64;
        source_->r[28] = r28.u64;
        source_->r[30] = r30.u64;
        source_->r[31] = r31.u64;
        source_->f[1] = f1.f64;
        source_->lr = lr;
    }

    XexContext& Source() noexcept { return *source_; }
    const XexContext& Source() const noexcept { return *source_; }

};

} // namespace hulk::eor::guest
