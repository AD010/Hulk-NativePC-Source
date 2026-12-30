#pragma once

#include "eor_havok_native_finish_dispatch.h"
#include "eor_havok_worker_task_context.h"
#include "eor_havok_native_dynamic_job_batch.h"
#include "eor_havok_solver_export.h"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <span>

namespace hulk::eor::havok {

class NativeHavokWorkerTaskContextBuilder final {
public:
    explicit NativeHavokWorkerTaskContextBuilder(
        NativeHavokCompletionAddressSpace& address_space) noexcept
        : address_space_(address_space) {}
    [[nodiscard]] NativeHavokWorkerTaskContextStatus Build(
        std::uint32_t destination_context_address,
        std::uint32_t worker_context_address,
        std::uint32_t parent_context_address,
        std::uint32_t worker_selector) noexcept;
    [[nodiscard]] NativeHavokWorkerTaskContextError LastError() const noexcept {
        return last_error_.load(std::memory_order_relaxed);
    }
private:
    NativeHavokCompletionAddressSpace& address_space_;
    std::atomic<NativeHavokWorkerTaskContextError> last_error_{
        NativeHavokWorkerTaskContextError::None};
};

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


enum class NativeHavokJobPopSelector0Error : std::uint8_t {
    None,
    AliasedInputOutput,
    UnsupportedSubtype,
    NullWorldUserData,
    AddressWrap,
    UnmappedWorldUserData,
    NullPointerTable,
    UnmappedPointerTableEntry
};

enum class NativeHavokJobPopSelector0Status : std::uint8_t {
    PopCurrentEntry,
    KeepRemainder,
    Rejected
};

// Exact translation of USA JobPop selector 0 at 0x8253D914. It resolves the
// target through *(worldUserData+0x28)[BE16(job+2)], then emits one integration
// item per pop while decrementing job+0x10 and advancing the BE16 item index.
class NativeHavokJobPopSelector0 final {
public:
    NativeHavokJobPopSelector0(
        NativeHavokCompletionAddressSpace& address_space,
        std::uint32_t world_user_data_address) noexcept
        : address_space_(address_space),
          world_user_data_address_(world_user_data_address) {}

    [[nodiscard]] NativeHavokJobPopSelector0Status Process(
        NativeHavokJobQueue::JobQueueEntry& job_in,
        NativeHavokJobQueue::JobQueueEntry& job_out) noexcept;

    [[nodiscard]] NativeHavokJobPopSelector0Error LastError() const noexcept {
        return last_error_.load(std::memory_order_relaxed);
    }

private:
    NativeHavokCompletionAddressSpace& address_space_;
    std::uint32_t world_user_data_address_=0u;
    std::atomic<NativeHavokJobPopSelector0Error> last_error_{
        NativeHavokJobPopSelector0Error::None};
};

enum class NativeHavokJobPopSelector1Error : std::uint8_t {
    None,
    AliasedInputOutput,
    UnsupportedSubtype,
    NullWorldUserData,
    AddressWrap,
    UnmappedWorldUserData,
    NullPointerTable,
    UnmappedPointerTableEntry
};

enum class NativeHavokJobPopSelector1Status : std::uint8_t {
    PopCurrentEntry,
    KeepRemainder,
    Rejected
};

// Exact translation of the selector-1 pre-pop handler at 0x8253D954,
// called by the 15-way JobPop callback at 0x8253D868. The callback first
// copies the 0x80-byte input entry to the output entry; this helper then
// resolves table[BE16(job+2)] through *(worldUserData+0x28), writes that
// 32-bit target to output+4, and splits entity batches larger than 0x80.
// KeepRemainder corresponds to PPC return value 1: retain the modified
// input entry and enqueue it again after dispatching this output chunk.
class NativeHavokJobPopSelector1 final {
public:
    NativeHavokJobPopSelector1(
        NativeHavokCompletionAddressSpace& address_space,
        std::uint32_t world_user_data_address) noexcept
        : address_space_(address_space),
          world_user_data_address_(world_user_data_address) {}

    [[nodiscard]] NativeHavokJobPopSelector1Status Process(
        NativeHavokJobQueue::JobQueueEntry& job_in,
        NativeHavokJobQueue::JobQueueEntry& job_out) noexcept;

    [[nodiscard]] NativeHavokJobPopSelector1Error LastError() const noexcept {
        return last_error_.load(std::memory_order_relaxed);
    }

private:
    NativeHavokCompletionAddressSpace& address_space_;
    std::uint32_t world_user_data_address_=0u;
    std::atomic<NativeHavokJobPopSelector1Error> last_error_{
        NativeHavokJobPopSelector1Error::None};
};

enum class NativeHavokJobPopSimpleSelectorsError : std::uint8_t {
    None,
    AliasedInputOutput,
    UnsupportedSubtype,
    NullWorldUserData,
    AddressWrap,
    UnmappedWorldUserData,
    NullPointerTable,
    UnmappedPointerTableEntry,
    NullLinkedCounter,
    UnmappedLinkedCounter,
    NullLinkedNode,
    UnmappedLinkedNodeFlag,
    UnmappedLinkedNodeNext
};

enum class NativeHavokJobPopSimpleSelectorsStatus : std::uint8_t {
    PopCurrentEntry,
    KeepRemainder,
    Rejected
};

// Source-mapped, independent translations of USA JobPop subtype handlers
// 4, 7, 8, 9, 10, 11 and 13. Every supported helper first resolves its
// function table entry and writes that target to job_out+4. The per-subtype
// mutations below mirror the PPC loads/stores and return-1 remainder contract.
// Subtype 12 is intentionally not included: it branches to the linked-list
// allocation helper at 0x8253FD40 and has a separate, not-yet-closed ABI.
class NativeHavokJobPopSimpleSelectors final {
public:
    NativeHavokJobPopSimpleSelectors(
        NativeHavokCompletionAddressSpace& address_space,
        std::uint32_t world_user_data_address) noexcept
        : address_space_(address_space),
          world_user_data_address_(world_user_data_address) {}

    [[nodiscard]] NativeHavokJobPopSimpleSelectorsStatus Process(
        NativeHavokJobQueue::JobQueueEntry& job_in,
        NativeHavokJobQueue::JobQueueEntry& job_out) noexcept;

    [[nodiscard]] NativeHavokJobPopSimpleSelectorsError LastError() const noexcept {
        return last_error_.load(std::memory_order_relaxed);
    }

private:
    NativeHavokCompletionAddressSpace& address_space_;
    std::uint32_t world_user_data_address_=0u;
    std::atomic<NativeHavokJobPopSimpleSelectorsError> last_error_{
        NativeHavokJobPopSimpleSelectorsError::None};
};

enum class NativeHavokJobPopSelector12FallbackError : std::uint8_t {
    None,
    AliasedInputOutput,
    UnsupportedSubtype,
    NullWorldUserData,
    AddressWrap,
    UnmappedWorldUserData,
    NullPointerTable,
    UnmappedPointerTableEntry,
    UnmappedStateCounter,
    DynamicBatchUnavailable,
    DynamicBatchTargetMismatch,
    UnmappedDynamicSourceArray,
    UnmappedDynamicObject,
    OwnedArrayReleaseUnavailable,
    OwnedArrayMappingNotExact,
    InvalidOwnedArrayCapacity,
    DynamicBatchAppendFailed
};

enum class NativeHavokJobPopSelector12FallbackStatus : std::uint8_t {
    PopCurrentEntry,
    KeepRemainder,
    Rejected
};

// USA JobPop subtype 12 (0x8253FD40). The empty/null-state arm emits one
// item per call. The non-empty arm transfers ordered object identity tokens
// to a native owner bound to the selected task target and updates source
// object+0x20 indices. No USA address is converted to a host pointer. Owned
// source arrays require an explicit memory-class-22 release callback.
class NativeHavokJobPopSelector12Fallback final {
public:
    NativeHavokJobPopSelector12Fallback(
        NativeHavokCompletionAddressSpace& address_space,
        std::uint32_t world_user_data_address,
        NativeHavokDynamicJobBatch* dynamic_batch = nullptr,
        NativeHavokOwnedArrayRelease release_owned_array = nullptr,
        void* release_context = nullptr) noexcept
        : address_space_(address_space),
          world_user_data_address_(world_user_data_address),
          dynamic_batch_(dynamic_batch),
          release_owned_array_(release_owned_array),
          release_context_(release_context) {}

    [[nodiscard]] NativeHavokJobPopSelector12FallbackStatus Process(
        NativeHavokJobQueue::JobQueueEntry& job_in,
        NativeHavokJobQueue::JobQueueEntry& job_out) noexcept;

    [[nodiscard]] NativeHavokJobPopSelector12FallbackError LastError() const noexcept {
        return last_error_.load(std::memory_order_relaxed);
    }

private:
    NativeHavokCompletionAddressSpace& address_space_;
    std::uint32_t world_user_data_address_=0u;
    NativeHavokDynamicJobBatch* dynamic_batch_=nullptr;
    NativeHavokOwnedArrayRelease release_owned_array_=nullptr;
    void* release_context_=nullptr;
    std::atomic<NativeHavokJobPopSelector12FallbackError> last_error_{
        NativeHavokJobPopSelector12FallbackError::None};
};

enum class NativeHavokJobPopDispatcherError : std::uint8_t {
    None,
    NullCallbackContext,
    UnsupportedSubtype,
    Selector0Rejected,
    Selector1Rejected,
    SimpleSelectorRejected,
    Selector12Rejected
};

// Routes actual NativeHavokJobQueue JobPop callbacks to the recovered USA
// pre-pop helpers. The host-only RejectQueueEntry result becomes JobInvalid;
// all PPC return-1 decisions become DO_NOT_POP and preserve mutated job_in.
class NativeHavokJobPopDispatcher final {
public:
    NativeHavokJobPopDispatcher(
        NativeHavokCompletionAddressSpace& address_space,
        std::uint32_t world_user_data_address,
        NativeHavokDynamicJobBatch* dynamic_batch = nullptr,
        NativeHavokOwnedArrayRelease release_owned_array = nullptr,
        void* release_context = nullptr) noexcept
        : selector0_(address_space,world_user_data_address),
          selector1_(address_space,world_user_data_address),
          simple_(address_space,world_user_data_address),
          selector12_(address_space,world_user_data_address,dynamic_batch,
                      release_owned_array,release_context),
          finish_dispatcher_(address_space) {}
    [[nodiscard]] static NativeHavokJobQueue::PopResult Callback(
        void* context,const NativeHavokJobQueue::DynamicDataView& view,
        NativeHavokJobQueue::JobQueueEntry& job_in,
        NativeHavokJobQueue::JobQueueEntry& job_out) noexcept;

    [[nodiscard]] static NativeHavokJobQueue::JobCreationStatus FinishCallback(
        void* context,const NativeHavokJobQueue::DynamicDataView& view,
        std::span<const std::byte> completion_input,
        NativeHavokJobQueue::JobQueueEntryBatch& created_jobs) noexcept;

    [[nodiscard]] NativeHavokJobQueue::JobCreationStatus ProcessFinish(
        std::span<const std::byte> completion_input,
        NativeHavokJobQueue::JobQueueEntryBatch& created_jobs) noexcept;

    [[nodiscard]] NativeHavokFinishDispatchError LastFinishError() const noexcept {
        return finish_dispatcher_.LastError();
    }

    [[nodiscard]] NativeHavokJobQueue::PopResult Process(
        NativeHavokJobQueue::JobQueueEntry& job_in,
        NativeHavokJobQueue::JobQueueEntry& job_out) noexcept;

    [[nodiscard]] NativeHavokJobPopDispatcherError LastError() const noexcept {
        return last_error_.load(std::memory_order_relaxed);
    }
    [[nodiscard]] std::uint16_t LastRejectedSubtype() const noexcept {
        return last_rejected_subtype_.load(std::memory_order_relaxed);
    }
    [[nodiscard]] std::uint8_t LastSelectorErrorCode() const noexcept {
        return last_selector_error_code_.load(std::memory_order_relaxed);
    }

private:
    NativeHavokJobPopSelector0 selector0_;
    NativeHavokJobPopSelector1 selector1_;
    NativeHavokJobPopSimpleSelectors simple_;
    NativeHavokJobPopSelector12Fallback selector12_;
    NativeHavokFinishDispatcher finish_dispatcher_;
    std::atomic<NativeHavokJobPopDispatcherError> last_error_{
        NativeHavokJobPopDispatcherError::None};
    std::atomic<std::uint16_t> last_rejected_subtype_{0xFFFFu};
    std::atomic<std::uint8_t> last_selector_error_code_{0u};
};

enum class NativeHavokBuildAccumulatorsJobError : std::uint8_t {
    None,
    InvalidJobRecord,
    NullTaskHeader,
    UnmappedTaskHeader,
    NullEntityArray,
    UnmappedEntityArray,
    NullEntityPointer,
    MotionAddressWrap,
    UnmappedMotionType,
    UnmappedMotionState,
    NullWorkerContext,
    WorkerContextAddressWrap,
    UnmappedStepInfo,
    NullAccumulatorBase,
    AccumulatorAddressWrap,
    UnmappedAccumulatorSlot,
    BuildAccumulatorFailed
};

enum class NativeHavokBuildAccumulatorsJobStatus : std::uint8_t {
    Processed,
    NoOperation,
    Rejected
};

// Source-bounded adapter for the compute body called by USA JobPop selector 1:
// 0x8253B5B0 prepares the arguments for BUILD_ACCUMULATORS at 0x8252CD00.
// This class maps BE USA entity/job memory to the native motion/accumulator
// views and applies the helper's verified writes back to caller-owned BE spans.
// It does NOT reproduce the callback's timing-counter bookkeeping or its final
// queue publication through 0x828E77E0; those remain with the native scheduler.
class NativeHavokBuildAccumulatorsJob final {
public:
    explicit NativeHavokBuildAccumulatorsJob(
        NativeHavokCompletionAddressSpace& address_space,
        std::uint32_t worker_context_address) noexcept
        : address_space_(address_space),
          worker_context_address_(worker_context_address) {}

    [[nodiscard]] NativeHavokBuildAccumulatorsJobStatus Process(
        std::span<const std::byte> job_record) noexcept;

    [[nodiscard]] NativeHavokBuildAccumulatorsJobError LastError() const noexcept {
        return last_error_.load(std::memory_order_relaxed);
    }

private:
    NativeHavokCompletionAddressSpace& address_space_;
    std::uint32_t worker_context_address_=0u;
    std::atomic<NativeHavokBuildAccumulatorsJobError> last_error_{
        NativeHavokBuildAccumulatorsJobError::None};
};


enum class NativeHavokCpuTaskDispatchError : std::uint8_t {
    None,
    InvalidJobRecord,
    InvalidWorkerSelector,
    NullTaskContext,
    UnsupportedTaskSubtype,
    BuildAccumulatorsRejected,
    Selector7Rejected,
    WorkerContextBuildRejected,
    SolverExportRejected
};

// Result of one USA worker-task switch iteration. NoOperation maps the PPC
// zero return value from selector 2 or an out-of-range selector (>14): the
// worker loop re-enters dispatch at 0x82530A28. It is not terminal completion.
// The owner must preserve retry behavior and worker/scheduler lifetime.
enum class NativeHavokCpuTaskDispatchStatus : std::uint8_t {
    Processed,
    NoOperation,
    Rejected
};

// Host entry for one iteration of the USA worker's 15-way task switch at
// 0x82530990. Subtype 1 calls BUILD_ACCUMULATORS (0x8253B5B0); subtype 7 calls
// the exact record-array helper reached by callback 0x8253AA70 (0x829161F0).
// The caller supplies the source worker/task context created by the worker
// prologue (0x8253DD20). This adapter does not own the outer worker retry loop,
// scheduler publication, or worker lifetime.
class NativeHavokCpuTaskDispatcher final {
public:
    explicit NativeHavokCpuTaskDispatcher(
        NativeHavokCompletionAddressSpace& address_space) noexcept
        : address_space_(address_space), context_builder_(address_space) {}

    [[nodiscard]] NativeHavokCpuTaskDispatchStatus PrepareAndProcess(
        std::uint32_t destination_context_address,
        std::uint32_t worker_context_address,
        std::uint32_t parent_context_address,
        std::uint32_t job_context_address,
        std::span<const std::byte> job_record) noexcept;

    [[nodiscard]] NativeHavokWorkerTaskContextError LastContextBuildError() const noexcept {
        return context_builder_.LastError();
    }

    [[nodiscard]] static NativeHavokCpuTaskDispatchStatus Callback(
        void* context,std::uint32_t task_context_address,
        std::span<const std::byte> job_record) noexcept;

    [[nodiscard]] NativeHavokCpuTaskDispatchStatus Process(
        std::uint32_t task_context_address,
        std::span<const std::byte> job_record) noexcept;

    [[nodiscard]] NativeHavokCpuTaskDispatchError LastError() const noexcept {
        return last_error_.load(std::memory_order_relaxed);
    }
    [[nodiscard]] std::uint16_t LastTaskSubtype() const noexcept {
        return last_task_subtype_.load(std::memory_order_relaxed);
    }
    [[nodiscard]] NativeHavokBuildAccumulatorsJobError LastBuildError() const noexcept {
        return last_build_error_.load(std::memory_order_relaxed);
    }
    [[nodiscard]] NativeHavokJobPopSelector7Error LastSelector7Error() const noexcept {
        return last_selector7_error_.load(std::memory_order_relaxed);
    }

    [[nodiscard]] NativeHavokSolverExportError LastSolverExportError() const noexcept {
        return last_solver_export_error_.load(std::memory_order_relaxed);
    }

private:
    NativeHavokCompletionAddressSpace& address_space_;
    NativeHavokWorkerTaskContextBuilder context_builder_;
    std::atomic<NativeHavokCpuTaskDispatchError> last_error_{
        NativeHavokCpuTaskDispatchError::None};
    std::atomic<std::uint16_t> last_task_subtype_{0xFFFFu};
    std::atomic<NativeHavokBuildAccumulatorsJobError> last_build_error_{
        NativeHavokBuildAccumulatorsJobError::None};
    std::atomic<NativeHavokJobPopSelector7Error> last_selector7_error_{
        NativeHavokJobPopSelector7Error::None};
    std::atomic<NativeHavokSolverExportError> last_solver_export_error_{
        NativeHavokSolverExportError::None};
};

} // namespace hulk::eor::havok
