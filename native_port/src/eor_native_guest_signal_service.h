#pragma once
#include <cstdint>

namespace hulk::eor::gpu {
// Typed host-side event delivery, independent of a PM4 ring, Xenos register
// file and Vulkan API. The caller still owns *when* a completion is legal.
// Pinned SDK command_processor.cpp EVENT_WRITE_SHD writes the initiator,
// then samples its counter (bit 31) or the supplied word, then stores the
// endian-adjusted value at the aligned physical address.
struct NativeGuestCompletionWord {
  uint32_t initiator=0,encoded_address=0,value=0;
};
constexpr uint32_t NativeGuestWordForHost(uint32_t value,uint32_t encoded_address) noexcept {
  switch(encoded_address&3u) {
    case 1u: return ((value<<8u)&0xff00ff00u)|((value>>8u)&0x00ff00ffu);
    case 2u: return ((value&0xffu)<<24u)|((value&0xff00u)<<8u)|
                    ((value>>8u)&0xff00u)|(value>>24u);
    case 3u: return (value>>16u)|(value<<16u);
    default: return value;
  }
}
template<class Register,class Counter,class Store>
void DeliverNativeGuestCompletionWord(NativeGuestCompletionWord event,
    Register&& write_initiator,Counter&& read_counter,Store&& store) {
  write_initiator(event.initiator&0x3fu);
  const uint32_t value=(event.initiator&0x80000000u)?read_counter():event.value;
  store(event.encoded_address&~3u,NativeGuestWordForHost(value,event.encoded_address));
}
// Pinned SDK INTERRUPT packet delivers source 1 in ascending CPU order.
// Bits above the six original CPU slots have no effect. The dispatcher is
// still the guest OS callback owner, not the Vulkan render thread.
template<class Dispatch>
void DeliverNativeGuestInterruptMask(uint32_t cpu_mask,Dispatch&& dispatch) {
  for(uint32_t cpu=0;cpu<6u;++cpu)if(cpu_mask&(1u<<cpu))dispatch(1u,cpu);
}
} // namespace hulk::eor::gpu
