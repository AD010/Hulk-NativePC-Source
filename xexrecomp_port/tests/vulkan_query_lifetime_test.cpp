#include <algorithm>
#include <array>
#include <atomic>
#include <cassert>
#include <cstdint>
#include <iostream>
#include <memory>
#include <vector>
using VkResult = int;
using VkDescriptorPool = unsigned;
constexpr VkResult VK_SUCCESS = 0, VK_ERROR_DEVICE_LOST = -4, VK_TIMEOUT = 2;
constexpr unsigned VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO = 1, VK_NULL_HANDLE = 0, kQuerySlots = 4;
struct VkSemaphoreWaitInfo {
    unsigned type, semaphoreCount = 0;
    const unsigned* pSemaphores = nullptr;
    const uint64_t* pValues = nullptr;
};
#define LOGE(...) ((void)0)
static VkResult counter_result, wait_result, reset_result, descriptor_result;
static uint64_t counter_value, expected_wait_value = 3;
static unsigned reads, waits, resets, descriptor_resets;
static VkResult vkGetSemaphoreCounterValue(unsigned, unsigned, uint64_t* value) {
    ++reads;
    *value = counter_value;
    return counter_result;
}
static VkResult vkWaitSemaphores(unsigned, const VkSemaphoreWaitInfo* wi, uint64_t timeout) {
    ++waits;
    assert(wi->semaphoreCount == 1 && *wi->pSemaphores == 7 && *wi->pValues == expected_wait_value && timeout == 5000000000ull);
    return wait_result;
}
static VkResult vkResetCommandPool(unsigned, unsigned, unsigned) {
    ++resets;
    return reset_result;
}
static VkResult vkResetDescriptorPool(unsigned, VkDescriptorPool, unsigned) {
    ++descriptor_resets;
    return descriptor_result;
}
struct VulkanBackend {
    struct TitleQuery {
        bool open = false, complete = true;
        std::vector<std::shared_ptr<unsigned>> draws;
        uint64_t value = 0;
    };
    struct ChunkRing {unsigned at = 8, used = 9;};
    struct Frame {
        uint64_t value = 3;
        unsigned pool = 1, used = 6, pool_at = 2;
        std::vector<unsigned> garbage{1,2};
        ChunkRing data, consts, stage;
        std::vector<VkDescriptorPool> pools{1,2};
    };
    std::array<TitleQuery,kQuerySlots> title_queries_{};
    std::vector<uint32_t> open_queries_;
    std::atomic<bool> lost_{false};
    uint64_t value_ = 5;
    unsigned device_ = 1, timeline_ = 7, draw_set_ = 3, upload_epoch_ = 0, const_epoch_now_ = 0;
    void DestroyGarbage(std::vector<unsigned>& garbage) {garbage.clear();}
    unsigned submits = 0, begins = 0;
    bool submit_fail = false, begin_fail = false, submit_no_progress = false;
    void Submit(bool wait) {assert(!wait); ++submits; if (submit_fail) lost_ = true; else if (!submit_no_progress) ++value_;}
    bool Begin() {++begins; if (begin_fail) lost_ = true; return !begin_fail;}
    unsigned lands = 0;
    bool land_fail = false;
    void LandCpuReads(uint64_t value) {assert(value == value_); ++lands; if (land_fail) lost_ = true;}
    bool WaitForEventQuery();
    void BeginQuery(uint32_t);
    void EndQuery(uint32_t);
    uint64_t Completed();
    bool WaitValue(uint64_t);
    bool RecycleFrame(Frame&);
};
#include "methods.inc"
int main() {
    unsigned cases = 0;
    for (unsigned slot = 0; slot < kQuerySlots; ++slot) {
        VulkanBackend backend;
        for (unsigned n = 0; n < 256; ++n) {
            backend.BeginQuery(slot);
            auto& q = backend.title_queries_[slot];
            assert(q.open && q.complete && q.value == 0 && q.draws.empty());
            assert(backend.open_queries_.size() == 1 && backend.open_queries_.front() == slot);
            auto pool = std::make_shared<unsigned>(n);
            q.draws.push_back(pool);
            q.value = 3;
            q.complete = false;
            backend.BeginQuery(slot);
            assert(q.open && q.complete && q.value == 0 && q.draws.empty());
            assert(pool.use_count() == 1 && backend.open_queries_.size() == 1);
            if (n & 1u) {
                backend.EndQuery(slot);
                assert(!q.open && backend.open_queries_.empty());
            }
            ++cases;
        }
    }
    for (unsigned mode = 0; mode < 11; ++mode) {
        VulkanBackend backend;
        VulkanBackend::Frame f;
        counter_value = mode == 1 ? 1 : mode == 4 ? 6 : 3;
        counter_result = mode == 2 ? VK_ERROR_DEVICE_LOST : VK_SUCCESS;
        wait_result = VK_SUCCESS;
        reset_result = mode == 5 ? VK_ERROR_DEVICE_LOST : VK_SUCCESS;
        descriptor_result = mode == 6 ? VK_ERROR_DEVICE_LOST : VK_SUCCESS;
        if (mode == 3 || mode == 7) {
            counter_value = 1;
            wait_result = mode == 3 ? VK_TIMEOUT : VK_ERROR_DEVICE_LOST;
        }
        if (mode == 8) backend.lost_ = true;
        if (mode == 9) f.value = 0;
        if (mode == 10) f.value = 6;
        reads = waits = resets = descriptor_resets = 0;
        bool result = backend.RecycleFrame(f);
        assert(result == (mode == 0 || mode == 1 || mode == 9));
        assert(backend.lost_ == !result);
        assert(waits == unsigned(mode == 1 || mode == 3 || mode == 7));
        if (mode == 2 || mode == 3 || mode == 4 || mode == 7 || mode == 8 || mode == 10) {
            assert(!resets && !descriptor_resets);
            assert(f.used == 6 && f.garbage.size() == 2 && f.data.used == 9);
        }
        if (mode == 5) assert(resets == 1 && !descriptor_resets && f.used == 6);
        if (result) assert(f.used == 0 && f.garbage.empty() && f.data.used == 0 &&
                           resets == 1 && descriptor_resets == 2 && backend.upload_epoch_ == 1);
        if (!result) assert(backend.upload_epoch_ == 0 && backend.const_epoch_now_ == 0);
        ++cases;
    }
    // The native event marker is a submission prefix, not CPU queue drainage.
    for (unsigned mode = 0; mode < 10; ++mode) {
        VulkanBackend backend;
        expected_wait_value = 6;
        counter_value = mode == 0 ? 6 : mode == 8 ? 7 : 5;
        counter_result = mode == 4 ? VK_ERROR_DEVICE_LOST : VK_SUCCESS;
        wait_result = mode == 2 ? VK_TIMEOUT : mode == 3 ? VK_ERROR_DEVICE_LOST : VK_SUCCESS;
        backend.submit_fail = mode == 5;
        backend.begin_fail = mode == 6;
        backend.submit_no_progress = mode == 7;
        backend.land_fail = mode == 9;
        reads = waits = resets = descriptor_resets = 0;
        const bool success = backend.WaitForEventQuery();
        assert(success == (mode < 2) && backend.lost_ == !success);
        assert(backend.submits == 1 && backend.begins == unsigned(mode != 5 && mode != 7));
        assert(waits == unsigned(mode == 1 || mode == 2 || mode == 3 || mode == 9));
        assert(backend.lands == unsigned(mode < 2 || mode == 9));
        assert(!resets && !descriptor_resets);
        if (!success) {
            assert(!backend.WaitForEventQuery() && backend.submits == 1);
            VulkanBackend::Frame f;
            assert(!backend.RecycleFrame(f) && !resets && !descriptor_resets);
        }
        ++cases;
    }
    std::cout << cases << " Vulkan query generation, event and retirement scenarios passed\n";
}
