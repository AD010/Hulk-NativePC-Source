#pragma once
#include <cstdint>
#include <cstddef>
#include <optional>
#include <atomic>
#include <cstring>
#include <vector>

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
// The pinned SDK maps physical RAM as a 512 MiB host arena. An executed
// four-word packet can straddle the ring end. Never turn an unrelated host
// pointer into an authenticated 32-bit physical packet address by truncation.
inline constexpr std::optional<uint32_t> NativeGuestExecutedPacketAddress(
    uintptr_t physical_base,uintptr_t ring_base,size_t capacity,size_t read_offset) noexcept {
  constexpr size_t physical_size=0x20000000u,packet_size=16u;
  // Authenticate a representable aligned host arena, not merely a small
  // difference between two arbitrary uintptr_t values near address wrap.
  if((physical_base&3u) || physical_base>UINTPTR_MAX-(physical_size-1u))return {};
  if(!physical_base || ring_base<physical_base || capacity<packet_size ||
     capacity>physical_size || (capacity&3u) || read_offset>=capacity || (read_offset&3u))return {};
  const auto start=ring_base-physical_base;
  if((start&3u) || start>physical_size-capacity)return {};
  const auto header=read_offset>=packet_size?read_offset-packet_size:capacity-(packet_size-read_offset);
  return static_cast<uint32_t>(start+header);
}
// The five typed constant banks use the same register numbering for
// ring and physical-memory uploads. Preserve extended register offsets;
// the source SDK's WriteRegister owns their storage and side effects.
inline constexpr std::optional<uint32_t> NativeGuestConstantRegister(uint32_t offset_type) noexcept {
  constexpr uint32_t bases[]{0x4000u,0x4800u,0x4900u,0x4908u,0x2000u};
  const uint32_t type=(offset_type>>16u)&0xffu;
  if(type>=5u)return {};
  return bases[type]+(offset_type&0x7ffu);
}
// Direct constant packets both carry the low 16-bit start register and
// count includes the header. The original range writer owns all payload
// reads, endian conversion and register side effects.
template<class Header,class Range>
bool ImportNativeGuestDirectConstants(uint32_t count,Header&& read_header,Range&& write_range) {
  if(!count)return false;
  const uint32_t first=read_header()&0xffffu;
  write_range(first,count-1u);
  return true;
}
struct NativeGuestConstantLoad {
  uint32_t address=0,first_register=0,words=0;
};
inline constexpr std::optional<NativeGuestConstantLoad> DecodeNativeGuestConstantLoad(
    uint32_t address,uint32_t offset_type,uint32_t size) noexcept {
  const auto first=NativeGuestConstantRegister(offset_type);
  if(!first)return {};
  address&=0x3fffffffu;
  const uint32_t words=size&0xfffu;
  constexpr uint32_t arena=0x20000000u;
  if(uint64_t(words)*4u>arena-(address&(arena-1u)))return {};
  return NativeGuestConstantLoad{address,*first,words};
}
// Provider-free Draw import owns register chronology, not geometry or
// rasterization. DMA supplies two register words; immediate and auto
// index modes leave their remaining payload to the original ring skip.
// No legacy IndexBufferInfo or guest sample/result is constructed here.
template<class Next,class Base,class Size>
bool ImportNativeGuestDrawRegisters(uint32_t source,uint32_t& remaining,
    Next&& next,Base&& write_base,Size&& write_size) {
  if(source==1u || source==2u)return true;
  if(source!=0u || !remaining)return false;
  const auto base=next();--remaining;write_base(base);
  if(!remaining)return false;
  const auto size=next();--remaining;write_size(size);
  return true;
}
// Pointer-form IM_LOAD uses the low two bits as shader stage and the
// remaining address as an aliased 512 MiB physical RAM address. Keep
// the original address for shader identity, but validate the actual
// translated span before changing active or pending shader state.
struct NativeGuestShaderPointer {
  uint32_t stage=0,address=0,words=0;
};
inline constexpr std::optional<NativeGuestShaderPointer> DecodeNativeGuestShaderPointer(
    uint32_t address_type,uint32_t start_size) noexcept {
  const uint32_t stage=address_type&3u;
  const uint32_t address=address_type&~3u;
  const uint32_t words=start_size&0xffffu;
  constexpr uint32_t physical_size=0x20000000u;
  const uint32_t offset=address&(physical_size-1u);
  if(stage>1u || (start_size>>16u) || uint64_t(words)*4u>physical_size-offset)return {};
  return NativeGuestShaderPointer{stage,address,words};
}
// Immediate shader uploads may cross the ring end. Keep the ordinary
// contiguous path allocation-free; copy only a wrapped or unaligned span.
// The consumer is synchronous and must not retain the temporary pointer.
template<class Consume>
bool VisitNativeGuestImmediateWords(const uint8_t* ring,size_t capacity,
    size_t offset,size_t available,uint32_t words,Consume&& consume) {
  if(!ring || !capacity || (capacity&3u) || offset>=capacity || (offset&3u) ||
     available>capacity || (available&3u) || uint64_t(words)*4u>available)return false;
  const size_t bytes=size_t(words)*4u;
  if(!bytes){consume(nullptr,0u);return true;}
  const size_t first=capacity-offset;
  if(bytes<=first && !(reinterpret_cast<uintptr_t>(ring+offset)%alignof(uint32_t))) {
    consume(reinterpret_cast<const uint32_t*>(ring+offset),words);return true;
  }
  std::vector<uint32_t> copy(words);
  const size_t head=bytes<first?bytes:first;
  std::memcpy(copy.data(),ring+offset,head);
  if(bytes>head)std::memcpy(reinterpret_cast<uint8_t*>(copy.data())+head,ring,bytes-head);
  consume(copy.data(),words);
  return true;
}
// Encoded-address writes align to a 32-bit word; the low two address
// bits select the byte permutation, not an offset into the word.
template<class Store>
void StoreNativeGuestWord(uint32_t address,uint32_t value,Store&& store) {
  store(address&~3u,NativeGuestWordForHost(value,address));
}
template<class Load>
uint32_t LoadNativeGuestWord(uint32_t address,Load&& load) {
  return NativeGuestWordForHost(load(address&~3u),address);
}
// CP read-pointer and scratch writeback use store_and_swap rather than
// an encoded address. Preserve the exact byte address, including low bits.
template<class Store>
void StoreNativeGuestBigEndianWord(uint32_t address,uint32_t value,Store&& store) {
  store(address,NativeGuestWordForHost(value,2u));
}
// Pinned REG_RMW: original register-array reads are not ReadRegisterValue
// (which may synthesize a value). Keep all three reads ordered before the
// one actual register write, even when the operand aliases the destination.
template<class ReadRaw,class WriteRegister>
void DeliverNativeGuestRegisterRmw(uint32_t control,uint32_t and_mask,uint32_t or_mask,
    ReadRaw&& read,WriteRegister&& write) {
  const uint32_t reg=control&0x1fffu;
  uint32_t value=read(reg);
  value&=(control&0x80000000u)?read(and_mask&0x1fffu):and_mask;
  value|=(control&0x40000000u)?read(or_mask&0x1fffu):or_mask;
  write(reg,value);
}
// Pinned CP REG_TO_MEM: exactly one register read before the memory store.
template<class Register,class Store>
void DeliverNativeGuestRegisterWord(uint32_t reg,uint32_t address,Register&& read,Store&& store) {
  const uint32_t value=read(reg);
  StoreNativeGuestWord(address,value,store);
}
// Pinned CP MEM_WRITE: consume and store each word before reading the next;
// uint32_t increment preserves endian selection and original address wrap.
template<class Next,class Store>
void DeliverNativeGuestMemoryWords(uint32_t address,uint32_t words,Next&& next,Store&& store) {
  for(uint32_t i=0;i<words;++i,address+=4u) {
    const uint32_t value=next();
    StoreNativeGuestWord(address,value,store);
  }
}
// Pinned CP COND_WRITE: unsigned masked operand vs unmasked reference.
// The original poll (memory or register) occurs even for NEVER/ALWAYS.
constexpr bool NativeGuestCompare(uint32_t condition,uint32_t value,uint32_t mask,uint32_t reference) noexcept {
  const uint32_t v=value&mask;
  switch(condition&7u) {
    case 0u:return false;
    case 1u:return v<reference;
    case 2u:return v<=reference;
    case 3u:return v==reference;
    case 4u:return v!=reference;
    case 5u:return v>=reference;
    case 6u:return v>reference;
    default:return true;
  }
}
// Pinned WAIT_REG_MEM performs a real read even for constant comparisons.
// The coherency status register is sampled twice around MakeCoherent.
// This is one poll only: the caller owns wait scheduling and cancellation.
template<class ReadRegister,class Load,class Coherent>
bool PollNativeGuestWait(uint32_t control,uint32_t poll,uint32_t reference,
    uint32_t mask,uint32_t coherency_register,ReadRegister&& read_register,
    Load&& load,Coherent&& make_coherent) {
  uint32_t value;
  if(control&0x10u) {
    value=LoadNativeGuestWord(poll,load);
  } else {
    value=read_register(poll);
    if(poll==coherency_register) {
      make_coherent();
      value=read_register(poll);
    }
  }
  return NativeGuestCompare(control,value,mask,reference);
}
struct NativeGuestConditionalWord {
  uint32_t control=0,poll=0,reference=0,mask=0,destination=0,value=0;
};
template<class ReadRegister,class Load,class WriteRegister,class Store>
void DeliverNativeGuestConditionalWord(NativeGuestConditionalWord event,
    ReadRegister&& read_register,Load&& load,WriteRegister&& write_register,Store&& store) {
  const uint32_t value=(event.control&0x10u)?LoadNativeGuestWord(event.poll,load):read_register(event.poll);
  if(!NativeGuestCompare(event.control,value,event.mask,event.reference))return;
  if(event.control&0x100u)StoreNativeGuestWord(event.destination,event.value,store);
  else write_register(event.destination,event.value);
}
// The single-word event changes only the initiator register. It carries
// no address, memory write, fence completion or interrupt. The adapter
// preserves ownership of unsupported payloads in the original path.
template<class Read,class Register>
bool ImportNativeGuestEventFlag(uint32_t count,Read&& read,Register&& write_initiator) {
  if(count!=1u)return false;
  write_initiator(read()&0x3fu);
  return true;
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
// The import adapter supplies the original poll and host scheduling callbacks.
// A matched poll returns before any wait. A failed poll yields exactly once;
// shutdown cancels either wait interval, including the old short-spin path.
template<class Poll,class LongWait,class ShortWait,class Running>
bool RunNativeGuestWait(uint32_t interval,Poll&& poll,LongWait&& long_wait,
                        ShortWait&& short_wait,Running&& running) {
  for(;;) {
    if(poll())return true;
    if(interval>=0x100u)long_wait();else short_wait();
    if(!running())return false;
  }
}
// Pinned SDK's depth-sample-count ABI is eight LE32 words. The marker
// written by D3D is BE 0xfffffeed, observed as LE 0xedfeffff. Only an
// actual successful resolver can publish the measured query result.
// Keep the completion pair last, after all six other words and release
// ordering; do not change the legacy fallback or synthesize any samples.
template<class Counts,class Resolve>
bool TryDeliverNativeGuestOcclusion(Counts* counts,uint32_t address,Resolve&& resolve) {
  constexpr uint32_t marker=0xedfeffffu;
  if(!counts || (counts->ZPass_A!=marker && counts->ZPass_B!=marker &&
                 counts->ZFail_A!=marker && counts->ZFail_B!=marker))return false;
  uint64_t samples=0;
  if(!resolve(address,&samples))return false;
  const uint32_t clamped=samples>uint64_t(UINT32_MAX)?UINT32_MAX:uint32_t(samples);
  counts->Total_A=clamped;counts->Total_B=0;
  counts->ZFail_A=0;counts->ZFail_B=0;
  counts->StencilFail_A=0;counts->StencilFail_B=0;
  static_assert(sizeof(counts->ZPass_A)==4u && sizeof(counts->ZPass_B)==4u);
  const uint64_t zpass=clamped; // Windows x64: low LE32 first, then zero.
  std::atomic_thread_fence(std::memory_order_release);
  std::memcpy(static_cast<void*>(&counts->ZPass_A),&zpass,sizeof(zpass));
  return true;
}
} // namespace hulk::eor::gpu
