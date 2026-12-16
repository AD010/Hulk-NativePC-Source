#include <atomic>
#include <cassert>
#include <iostream>
#include <vector>
using VkCommandBuffer = unsigned;
constexpr int VK_SUCCESS = 0;
constexpr unsigned VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO = 1, VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO = 2, VK_COMMAND_BUFFER_LEVEL_PRIMARY = 0, VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT = 1;
struct VkCommandBufferAllocateInfo { unsigned type, commandPool = 0, level = 0, commandBufferCount = 0; };
struct VkCommandBufferBeginInfo { unsigned type, flags = 0; };
#define LOGE(...) ((void)0)
static unsigned allocs, begins, fail_begin, next_handle;
static bool fail_alloc;
static int vkAllocateCommandBuffers(unsigned, const VkCommandBufferAllocateInfo* ai, VkCommandBuffer* cb) {
    ++allocs;
    assert(ai->commandPool == 7 && ai->commandBufferCount == 2 && ai->level == VK_COMMAND_BUFFER_LEVEL_PRIMARY);
    if (fail_alloc) return -1;
    cb[0] = next_handle++; cb[1] = next_handle++;
    return VK_SUCCESS;
}
static int vkBeginCommandBuffer(VkCommandBuffer cb, const VkCommandBufferBeginInfo* bi) {
    assert(cb && bi->flags == VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT);
    return ++begins == fail_begin ? -1 : VK_SUCCESS;
}
struct VulkanBackend {
    struct Frame { size_t used = 0; unsigned pool = 7, upload = 90, cmd = 91; std::vector<VkCommandBuffer> buffers; } frame;
    std::atomic<bool> lost_{false};
    unsigned device_ = 1, unbinds = 0;
    Frame& CurrentFrame() { return frame; }
    void Unbind() { ++unbinds; }
    bool Begin();
};
#include "methods.inc"
int main() {
    unsigned cases = 0;
    for (unsigned cached = 0; cached < 3; ++cached) {
        for (unsigned n = 0; n < 256; ++n) {
            for (unsigned failure = 0; failure < 6; ++failure) {
                VulkanBackend b;
                b.frame.used = 2;
                b.frame.buffers = {1,2};
                if (cached >= 1) b.frame.buffers.push_back(3);
                if (cached == 2) b.frame.buffers.push_back(4);
                if (failure == 4) b.lost_ = true;
                if (failure == 5) b.frame.used = 99;
                allocs = begins = 0; next_handle = 100 + n * 2;
                fail_alloc = failure == 1; fail_begin = failure == 2 ? 1 : failure == 3 ? 2 : 0;
                const auto original_used = b.frame.used;
                const bool success = failure == 0 || (failure == 1 && cached == 2);
                assert(b.Begin() == success);
                assert(b.lost_ == !success);
                assert(b.unbinds == unsigned(success));
                assert(b.frame.used == original_used + (success ? 2 : 0));
                if (!success) {
                    assert(b.frame.upload == 90 && b.frame.cmd == 91);
                    unsigned a = allocs, c = begins;
                    assert(!b.Begin()); assert(allocs == a && begins == c);
                } else {
                    assert(b.frame.upload == b.frame.buffers[original_used]);
                    assert(b.frame.cmd == b.frame.buffers[original_used + 1]);
                }
                ++cases;
            }
        }
    }
    std::cout << cases << " Vulkan command recording cases passed\n";
}
