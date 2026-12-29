#include "eor_havok_native_dynamic_job_batch.h"
#include <limits>
namespace hulk::eor::havok {
bool NativeHavokDynamicJobBatch::AppendBatch(
    std::span<const std::uint32_t> addresses,std::uint32_t& first_index) noexcept {
    std::lock_guard lock(mutex_);
    constexpr auto maximum=static_cast<std::size_t>(
        (std::numeric_limits<std::uint32_t>::max)());
    if(object_addresses_.size()>maximum ||
       addresses.size()>maximum-object_addresses_.size()) return false;
    try { object_addresses_.reserve(object_addresses_.size()+addresses.size()); }
    catch(...) { return false; }
    const auto start=static_cast<std::uint32_t>(object_addresses_.size());
    object_addresses_.insert(object_addresses_.end(),addresses.begin(),addresses.end());
    first_index=start;
    return true;
}
std::vector<std::uint32_t> NativeHavokDynamicJobBatch::Snapshot() const {
    std::lock_guard lock(mutex_);return object_addresses_;
}
std::size_t NativeHavokDynamicJobBatch::Size() const noexcept {
    std::lock_guard lock(mutex_);return object_addresses_.size();
}
void NativeHavokDynamicJobBatch::Clear() noexcept {
    std::lock_guard lock(mutex_);object_addresses_.clear();
}
} // namespace hulk::eor::havok
