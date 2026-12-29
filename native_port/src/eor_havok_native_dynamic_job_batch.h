#pragma once
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <span>
#include <vector>
namespace hulk::eor::havok {
class NativeHavokDynamicJobBatch final {
public:
    explicit NativeHavokDynamicJobBatch(std::uint32_t task_target_address) noexcept
        :task_target_address_(task_target_address) {}
    [[nodiscard]] std::uint32_t TaskTargetAddress() const noexcept {
        return task_target_address_;
    }
    [[nodiscard]] bool AppendBatch(std::span<const std::uint32_t> object_addresses,
                                   std::uint32_t& first_index) noexcept;
    [[nodiscard]] std::vector<std::uint32_t> Snapshot() const;
    [[nodiscard]] std::size_t Size() const noexcept;
    void Clear() noexcept;
private:
    const std::uint32_t task_target_address_;
    mutable std::mutex mutex_;
    std::vector<std::uint32_t> object_addresses_;
};
using NativeHavokOwnedArrayRelease = void (*)(
    void* context,std::uint32_t usa_address,
    std::size_t byte_count,std::uint32_t memory_class) noexcept;
} // namespace hulk::eor::havok
