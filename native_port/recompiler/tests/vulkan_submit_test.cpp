#include <atomic>
#include <cassert>
#include <cstdint>
#include <iostream>
#include <vector>
using VkResult = int;
constexpr int VK_SUCCESS = 0;
constexpr unsigned VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO = 1, VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO = 2, VK_STRUCTURE_TYPE_SUBMIT_INFO_2 = 3, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT = 4, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT = 8, VK_NULL_HANDLE = 0;
struct VkCommandBufferSubmitInfo { unsigned type; const void* next; unsigned commandBuffer, mask; };
struct VkSemaphoreSubmitInfo { unsigned type; const void* next; unsigned semaphore; uint64_t value; unsigned stage, index; };
struct VkSubmitInfo2 {
    unsigned type, commandBufferInfoCount = 0;
    const VkCommandBufferSubmitInfo* pCommandBufferInfos = nullptr;
    unsigned signalSemaphoreInfoCount = 0;
    const VkSemaphoreSubmitInfo* pSignalSemaphoreInfos = nullptr;
    unsigned waitSemaphoreInfoCount = 0;
    const VkSemaphoreSubmitInfo* pWaitSemaphoreInfos = nullptr;
};
#define LOGE(...) ((void)0)
static unsigned ends, submits, executions, fail_end;
static bool fail_submit, presenting;
static uint64_t expected, *published;
namespace latency { void Executed() { ++executions; } }
static VkResult vkEndCommandBuffer(unsigned cb) {
    ++ends; assert(cb == (ends == 1 ? 11u : 12u));
    return ends == fail_end ? -1 : VK_SUCCESS;
}
static VkResult vkQueueSubmit2(unsigned queue, unsigned count, const VkSubmitInfo2* si, unsigned fence) {
    ++submits;
    assert(queue == 3 && count == 1 && !fence && si->commandBufferInfoCount == 2);
    assert(*published == expected - 1);
    assert(si->pCommandBufferInfos[0].commandBuffer == 11 && si->pCommandBufferInfos[1].commandBuffer == 12);
    const auto& signal = si->pSignalSemaphoreInfos[0];
    assert(signal.semaphore == 7 && signal.value == expected && signal.stage == VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT);
    assert(si->signalSemaphoreInfoCount == (presenting ? 2u : 1u));
    assert(si->waitSemaphoreInfoCount == unsigned(presenting));
    if (presenting) {
        assert(si->pWaitSemaphoreInfos[0].semaphore == 8 && si->pWaitSemaphoreInfos[0].value == 0);
        assert(si->pSignalSemaphoreInfos[1].semaphore == 9 && si->pSignalSemaphoreInfos[1].value == 0);
    }
    return fail_submit ? -1 : VK_SUCCESS;
}
struct VulkanBackend {
    struct Presenting { unsigned acquired = 8, rendered = 9; };
    struct Frame { unsigned upload = 11, cmd = 12; uint64_t value = 2; } frame;
    struct Query { uint64_t value = 3; };
    Query title_queries_[3];
    std::vector<uint32_t> open_queries_{0,2};
    std::atomic<bool> lost_{false};
    uint64_t value_ = 5;
    unsigned timeline_ = 7, queue_ = 3, rendering_ends = 0, waits = 0;
    bool fail_wait = false;
    Frame& CurrentFrame() { return frame; }
    void EndRendering() { ++rendering_ends; }
    bool WaitValue(uint64_t v) { ++waits; assert(v == expected && value_ == expected && frame.value == expected); if (fail_wait) lost_ = true; return !fail_wait; }
    void Submit(bool wait, const Presenting* p = nullptr);
};
#include "methods.inc"
int main() {
    unsigned cases = 0;
    for (unsigned present = 0; present < 2; ++present) {
        for (unsigned wait = 0; wait < 2; ++wait) {
            for (unsigned mode = 0; mode < 8; ++mode) {
                VulkanBackend b;
                VulkanBackend::Presenting p;
                if (mode == 1) b.lost_ = true;
                if (mode == 2) b.value_ = UINT64_MAX;
                if (mode == 7) b.value_ = UINT64_MAX - 1;
                const auto prior = b.value_;
                published = &b.value_; expected = prior + 1;
                ends = submits = executions = 0;
                fail_end = mode == 3 ? 1 : mode == 4 ? 2 : 0;
                fail_submit = mode == 5; b.fail_wait = mode == 6;
                presenting = present != 0;
                b.Submit(wait != 0, presenting ? &p : nullptr);
                const bool accepted = mode == 0 || mode == 6 || mode == 7;
                assert(b.value_ == (accepted ? expected : prior));
                assert(b.frame.value == (accepted ? expected : 2));
                assert(b.title_queries_[0].value == (accepted ? expected : 3));
                assert(b.title_queries_[2].value == b.title_queries_[0].value && b.title_queries_[1].value == 3);
                assert(submits == unsigned(accepted || mode == 5) && executions == submits);
                assert(b.waits == unsigned(accepted && wait));
                assert(b.lost_ == (!accepted || (mode == 6 && wait)));
                if (b.lost_) { const auto n = submits; b.Submit(false); assert(submits == n); }
                ++cases;
            }
        }
    }
    std::cout << cases << " Vulkan native submission publication cases passed\n";
}
