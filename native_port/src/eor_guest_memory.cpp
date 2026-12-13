#include "eor_guest_memory.h"
#include "eor_guest_memory_range.h"
#include "eor_xex_runtime_mode.h"
#include <algorithm>
#include <cstring>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace hulk::eor::guest_memory {
namespace {
#ifdef _WIN32
// Leaf functions deliberately contain no C++ objects requiring unwinding.
// The source region can be retired between VirtualQuery and the actual
// access; treat an access violation as an incomplete original snapshot.
bool CopyReadableBytes(void* output,const void* source,size_t count) noexcept {
#if defined(_MSC_VER)
  __try { std::memcpy(output,source,count); return true; }
  __except(GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION ||
           GetExceptionCode()==EXCEPTION_IN_PAGE_ERROR ?
           EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH) { return false; }
#else
  std::memcpy(output,source,count); return true;
#endif
}
int CompareReadableBytes(const void* source,const void* expected,size_t count) noexcept {
#if defined(_MSC_VER)
  __try { return std::memcmp(source,expected,count)==0 ? 1 : 0; }
  __except(GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION ||
           GetExceptionCode()==EXCEPTION_IN_PAGE_ERROR ?
           EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH) { return -1; }
#else
  return std::memcmp(source,expected,count)==0 ? 1 : 0;
#endif
}
template<class Visit>
bool VisitReadableRanges(void* state,uint32_t address,size_t length,Visit&& visit) noexcept {
  const auto range=hulk::eor::xdk::memory::PlanGuestMemoryRange(
      reinterpret_cast<uintptr_t>(state),address,length);
  if(!range)return false;
  // The original address space has a split at E0000000; its high mapping
  // starts one page later. Do not copy across the unmapped gap.
  for(size_t n=0;n<range->count;++n) {
    auto cursor=range->parts[n].address;
    auto remaining=range->parts[n].size;
    // Query only the resident pages touched by this exact allocation.
    if(hulk::eor::xdk::memory::ResidentGuestPagesReadable(cursor,remaining)) {
      if(!visit(reinterpret_cast<const void*>(cursor),remaining))return false;
      continue;
    }
    while(remaining) {
      MEMORY_BASIC_INFORMATION info{};
      if(VirtualQuery(reinterpret_cast<const void*>(cursor),&info,
                      sizeof(info))!=sizeof(info) ||
         info.State!=MEM_COMMIT ||
         !hulk::eor::xdk::memory::IsReadableHostProtection(info.Protect))
        return false;
      const uintptr_t region=reinterpret_cast<uintptr_t>(info.BaseAddress);
      if(info.RegionSize>UINTPTR_MAX-region)return false;
      const uintptr_t end=region+info.RegionSize;
      if(cursor<region || cursor>=end)return false;
      const size_t chunk=std::min<size_t>(remaining,end-cursor);
      if(!visit(reinterpret_cast<const void*>(cursor),chunk))return false;
      remaining-=chunk;
      cursor+=chunk;
    }
  }
  return true;
}
#endif
} // namespace

bool Read(void* state,uint32_t address,std::byte* output,size_t length) noexcept {
#ifdef _WIN32
  if(!state || !output)return false;
  return VisitReadableRanges(state,address,length,[&](const void* source,size_t chunk) {
    if(!CopyReadableBytes(output,source,chunk))return false;
    output+=chunk;
    return true;
  });
#else
  (void)state;(void)address;(void)output;(void)length;
  return false;
#endif
}

std::optional<bool> Compare(void* state,uint32_t address,
    const std::byte* expected,size_t length) noexcept {
#ifdef _WIN32
  if(!state || !expected)return {};
  bool equal=true;
  const bool readable=VisitReadableRanges(state,address,length,[&](const void* source,size_t chunk) {
    // After a mismatch the caller needs a full read, not more comparisons.
    // Still validate all remaining page permissions before returning false.
    if(equal) {
      const int result=CompareReadableBytes(source,expected,chunk);
      if(result<0)return false;
      equal=result==1;
    }
    expected+=chunk;
    return true;
  });
  if(!readable)return {};
  return equal;
#else
  (void)state;(void)address;(void)expected;(void)length;
  return {};
#endif
}

bool ReadOriginalPhysical(void* base,uint32_t address,std::byte* output,size_t size) noexcept {
#ifdef _WIN32
  if(!base || !output || !size)return false;
  if(hulk::eor::xdk::xex_runtime::DirectEorSourceCallsActive()) {
    const auto guest=hulk::eor::xdk::memory::PlanXexPhysicalGuestAddress(address,size);
    return guest && Read(base,*guest,output,size);
  }
  constexpr uint64_t legacy_physical_offset=0x100000000ull;
  const auto host=reinterpret_cast<uintptr_t>(base);
  if(uint64_t(address)+size>0x20000000ull ||
     uint64_t(host)>UINTPTR_MAX-legacy_physical_offset)return false;
  return Read(reinterpret_cast<void*>(host+static_cast<uintptr_t>(legacy_physical_offset)),
              address,output,size);
#else
  (void)base;(void)address;(void)output;(void)size;
  return false;
#endif
}
} // namespace hulk::eor::guest_memory
