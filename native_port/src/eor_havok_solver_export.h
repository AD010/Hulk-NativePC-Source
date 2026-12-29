#pragma once

#include "eor_havok_native_finish_dispatch.h"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <span>

namespace hulk::eor::havok {

enum class NativeHavokSolverExportError : std::uint8_t {
    None,
    InvalidJobRecord,
    NullPreparedContext,
    UnmappedPreparedContext,
    NullContextRoot,
    AddressWrap,
    UnmappedSolverInfo,
    NullTask,
    UnmappedTask,
    NullAccumulatorArray,
    NullSchemaStream,
    NullSolverTemp,
    UnmappedSchemaStream,
    UnmappedSolverTemp,
    UnmappedAccumulator,
    NullResultStream,
    UnmappedResultStream,
    InvalidResultStride,
    InvalidSchemaHeader,
    InvalidSchemaJump,
    UnterminatedSchemaStream,
    UnsupportedSchema,
    FloatingPointEnvironmentFailure
};

enum class NativeHavokSolverExportStatus : std::uint8_t {
    Processed,
    Rejected
};

// Bounded native translation of the USA selector-10 export callback
// (0x8253AD40 -> 0x8292E0C0). It resolves the thread-owned solver-info block
// from *(preparedContext+0)+0x1A0 and the hkpSolveConstraintBatchTask fields
// at +0x08/+0x0C/+0x10. The current native subset exports 1D-bilateral
// Jacobian rows (schema type 5), plus the stream's header/goto/result-shift
// control records. Unsupported schema types fail before any output mutation.
class NativeHavokSolverExportJob final {
public:
    explicit NativeHavokSolverExportJob(
        NativeHavokCompletionAddressSpace& address_space) noexcept
        : address_space_(address_space) {}

    [[nodiscard]] NativeHavokSolverExportStatus Process(
        std::uint32_t prepared_context_address,
        std::span<const std::byte> job_record) noexcept;

    [[nodiscard]] NativeHavokSolverExportError LastError() const noexcept {
        return last_error_.load(std::memory_order_relaxed);
    }

private:
    NativeHavokCompletionAddressSpace& address_space_;
    std::atomic<NativeHavokSolverExportError> last_error_{
        NativeHavokSolverExportError::None};
};

} // namespace hulk::eor::havok
