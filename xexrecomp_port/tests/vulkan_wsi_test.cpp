#include <atomic>
#include <cassert>
#include <cstdint>
#include <iostream>
#include <vector>
using VkResult = int;
constexpr int VK_SUCCESS=0,VK_NOT_READY=1,VK_TIMEOUT=2,VK_ERROR_DEVICE_LOST=-4,VK_ERROR_OUT_OF_DATE_KHR=-1000001004,VK_SUBOPTIMAL_KHR=1000001003,VK_NULL_HANDLE=0;
#define LOGE(...) ((void)0)
static unsigned calls=0, returned_index=0;
static VkResult result;
static VkResult vkAcquireNextImageKHR(unsigned device,unsigned swapchain,uint64_t timeout,unsigned sem,unsigned fence,uint32_t* index) {
    assert(device==1 && swapchain==2 && timeout==100000000ull && sem==3 && fence==0);
    ++calls;
    if(result==VK_SUCCESS || result==VK_SUBOPTIMAL_KHR)*index=returned_index;
    return result;
}
struct VulkanBackend {
    struct Image { unsigned attach=1; };
    struct Frame { unsigned acquired=3; } frame;
    std::atomic<bool> lost_{false};
    bool swap_stale_=false;
    unsigned device_=1,swapchain_=2;
    std::vector<Image> swap_images_{{1},{2},{3}};
    std::vector<unsigned> rendered_{4,5,6};
    Frame& CurrentFrame(){return frame;}
    bool Acquire(uint32_t&);
};
#include "methods.inc"
int main() {
    unsigned cases=0;
    const VkResult statuses[]{VK_SUCCESS,VK_SUBOPTIMAL_KHR,VK_TIMEOUT,VK_NOT_READY,VK_ERROR_OUT_OF_DATE_KHR,VK_ERROR_DEVICE_LOST,-1};
    for(unsigned n=0;n<128;++n)for(unsigned mode=0;mode<8;++mode)for(auto status:statuses) {
        VulkanBackend b;
        calls=0;result=status;returned_index=n%3;
        if(mode==1)b.lost_=true;
        if(mode==2)b.swapchain_=0;
        if(mode==3)b.swap_images_.clear();
        if(mode==4)b.rendered_.pop_back();
        if(mode==5)returned_index=3;
        if(mode==6)b.swap_images_[returned_index].attach=0;
        if(mode==7)b.rendered_[returned_index]=0;
        uint32_t index=99;
        bool eligible=mode==0 || mode>=5;
        bool acquired=status==VK_SUCCESS || status==VK_SUBOPTIMAL_KHR;
        bool retry=status==VK_TIMEOUT || status==VK_NOT_READY || status==VK_ERROR_OUT_OF_DATE_KHR;
        bool success=eligible && acquired && mode==0;
        assert(b.Acquire(index)==success);
        assert(calls==unsigned(eligible));
        assert(b.lost_==(!eligible || (!retry && !success)));
        assert(b.swap_stale_==(eligible && (status==VK_ERROR_OUT_OF_DATE_KHR || (success && status==VK_SUBOPTIMAL_KHR))));
        if(b.lost_){const auto old=calls;assert(!b.Acquire(index));assert(calls==old);}
        ++cases;
    }
    std::cout<<cases<<" WSI Acquire scenarios passed\n";
}
