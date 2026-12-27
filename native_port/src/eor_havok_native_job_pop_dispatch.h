#pragma once

#include "eor_havok_native_finish_dispatch.h"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <span>

namespace hulk::eor::havok {

enum class NativeHavokJobPopSelector7Error : std::uint8_t {
    None,
    InvalidJobRecord,
    NullPreparedContext,
    UnmappedPreparedContext,
    NullArrayAddress,
    UnmappedArrayAddress,
    UnboundedEndAddress,
    UnsupportedRecordType,
    AddressWrap,
    FloatingPointEnvironmentFailure
};

enum class NativeHavokJobPopSelector7Status : std::uint8_t {
    Processed,
    NoOperation,
    Rejected
};

// Exact host translation of USA JobPop selector 7's record-array helper
// (0x829161F0). The helper reads the 4-lane FP32 constants at
// *(prepared_context_object)+0x1B0, then walks the [job+0x10, job+0x14) array in
// 0x80-byte records. All guest addresses are resolved through the shared
// caller-owned address space; the class never casts a USA address to a
// native pointer. The subsequent scheduler/queue helper call remains the
// responsibility of the surrounding JobPop owner.
class NativeHavokJobPopSelector7 final {
public:
    NativeHavokJobPopSelector7(
        NativeHavokCompletionAddressSpace& address_space,
        std::uint32_t prepared_context_object_address) noexcept
        : address_space_(address_space),
          prepared_context_address_(prepared_context_object_address) {}

    [[nodiscard]] NativeHavokJobPopSelector7Status Process(
        std::span<const std::byte> job_record) noexcept;

    [[nodiscard]] NativeHavokJobPopSelector7Error LastError() const noexcept {
        return last_error_.load(std::memory_order_relaxed);
    }

private:
    NativeHavokCompletionAddressSpace& address_space_;
    std::uint32_t prepared_context_address_=0u;
    std::atomic<NativeHavokJobPopSelector7Error> last_error_{
        NativeHavokJobPopSelector7Error::None};
};

} // namespace hulk::eor::havok
