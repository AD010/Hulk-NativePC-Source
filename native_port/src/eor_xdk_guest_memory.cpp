#include "eor_xdk_guest_memory.h"
#include "eor_native_save_crc_route.h"
#include "eor_native_save_extent.h"
#include "eor_original_fence_pending.h"
#include "eor_guest_memory_range.h"
#include <rex/ppc/context.h>
#include <algorithm>
#include <bit>
#include <cstring>
#ifdef _WIN32
#include <windows.h>
#endif
namespace hulk::eor::xdk {
// ReXGlue's guest base is NOT directly an original Xbox VA; use the same
// guest high-memory padding convention as native_camera_direct.cpp, and
// reject inaccessible ranges without reading unverified game memory.
#ifdef _WIN32
// Leaf functions deliberately contain no C++ objects requiring unwinding.
// The source region can be retired between VirtualQuery and the actual
// access. Treat an access violation as an incomplete original snapshot.
bool CopyReadableGuestBytes(void* output,const void* source,size_t count) noexcept {
#if defined(_MSC_VER)
  __try {std::memcpy(output,source,count);return true;}
  __except(GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION ||
           GetExceptionCode()==EXCEPTION_IN_PAGE_ERROR ?
           EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH) {return false;}
#else
  std::memcpy(output,source,count);return true;
#endif
}
static int CompareReadableGuestBytes(const void* source,const void* expected,size_t count) noexcept {
#if defined(_MSC_VER)
  __try {return std::memcmp(source,expected,count)==0?1:0;}
  __except(GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION ||
           GetExceptionCode()==EXCEPTION_IN_PAGE_ERROR ?
           EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH) {return -1;}
#else
  return std::memcmp(source,expected,count)==0?1:0;
#endif
}
bool CompareExchangeGuestWord(uintptr_t address,uint32_t expected,uint32_t replacement) noexcept {
  if(address&3u)return false;
  const LONG before=std::bit_cast<LONG>(memory::BigEndianWordForLittleHost(expected));
  const LONG after=std::bit_cast<LONG>(memory::BigEndianWordForLittleHost(replacement));
#if defined(_MSC_VER)
  __try {
    return InterlockedCompareExchange(reinterpret_cast<volatile LONG*>(address),after,before)==before;
  } __except(GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION ||
             GetExceptionCode()==EXCEPTION_IN_PAGE_ERROR ?
             EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH) {return false;}
#else
  return InterlockedCompareExchange(reinterpret_cast<volatile LONG*>(address),after,before)==before;
#endif
}
#endif
#ifdef _WIN32
namespace {
template<class Visit>
bool VisitReadableGuestRanges(void* state,uint32_t address,size_t length,Visit&& visit) noexcept {
  const auto range=memory::PlanGuestMemoryRange(reinterpret_cast<uintptr_t>(state),address,length);
  if(!range)return false;
  // A source allocation may cross the split at E0000000. The two host
  // mappings differ by a page; do not copy across the unmapped gap.
  for(size_t n=0;n<range->count;++n) {
    auto cursor=range->parts[n].address;
    auto remaining=range->parts[n].size;
    // Most shader/material/device reads touch one or two resident pages.
    // Query those exact pages without scanning the rest of the guest arena.
    if(memory::ResidentGuestPagesReadable(cursor,remaining)) {
      if(!visit(reinterpret_cast<const void*>(cursor),remaining))return false;
      continue;
    }
    while(remaining) {
      MEMORY_BASIC_INFORMATION info{};
      if(VirtualQuery(reinterpret_cast<const void*>(cursor),&info,
                      sizeof(info))!=sizeof(info) ||
         info.State!=MEM_COMMIT || !memory::IsReadableHostProtection(info.Protect))
        return false;
      const uintptr_t region=uintptr_t(info.BaseAddress);
      if(info.RegionSize>UINTPTR_MAX-region)return false;
      const uintptr_t end=region+info.RegionSize;
      if(cursor<region || cursor>=end)return false;
      const auto chunk=std::min<size_t>(remaining,end-cursor);
      if(!visit(reinterpret_cast<const void*>(cursor),chunk))return false;
      remaining-=chunk;
      cursor+=chunk;
    }
  }
  return true;
}
} // namespace
#endif
bool ReadGuest(void* state,uint32_t address,std::byte* output,size_t length) noexcept {
#ifdef _WIN32
  if(!state || !output)return false;
  return VisitReadableGuestRanges(state,address,length,[&](const void* source,size_t chunk) {
    if(!CopyReadableGuestBytes(output,source,chunk))return false;
    output+=chunk;
    return true;
  });
#else
  (void)state;(void)address;(void)output;(void)length;
  return false;
#endif
}
std::optional<bool> CompareGuestBytes(void* state,uint32_t address,const std::byte* expected,size_t length) noexcept {
#ifdef _WIN32
  if(!state || !expected)return {};
  bool equal=true;
  const bool readable=VisitReadableGuestRanges(state,address,length,[&](const void* source,size_t chunk) {
    // After a mismatch the caller needs a fresh full read, not more
    // comparisons. Keep the remainder's page-protection validation in
    // VisitReadableGuestRanges and preserve the inaccessible result.
    if(equal) {
      const int result=CompareReadableGuestBytes(source,expected,chunk);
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
// Pinned SDK's xmemory.cpp maps physical RAM at virtual_membase + 4 GiB.
// Use the same guarded reader as original PPC snapshots, without guessing
// whether the CPU resource was allocated through the A/C/E virtual alias.
bool ReadOriginalPhysical(void* base,uint32_t address,std::byte* out,size_t size) noexcept {
#ifdef _WIN32
  constexpr uint64_t offset=0x100000000ull;
  const auto host=reinterpret_cast<uintptr_t>(base);
  if(!base || !size || uint64_t(address)+size>0x20000000ull ||
     uint64_t(host)>UINTPTR_MAX-offset)return false;
  return ReadGuest(reinterpret_cast<void*>(host+static_cast<uintptr_t>(offset)),address,out,size);
#else
  (void)base;(void)address;(void)out;(void)size;return false;
#endif
}

bool TryNativeEorFencePending(uint32_t method,PPCContext& ctx,uint8_t* base) noexcept {
  if(!base)return false;
  const auto read=[base](uint32_t address,std::byte* out,size_t size) noexcept {
    return ReadGuest(base,address,out,size);
  };
  if(method==0x82885c00u) {
    // Void API. Bypass only the source-proven early returns without side
    // effects. A required Kick or actual wait remains with its owner.
    // True does not assert GPU completion for the original mode exception.
    const auto satisfied=ReadOriginalFenceWaitSatisfied(ctx.r3.u32,ctx.r4.u32,read);
    return satisfied && *satisfied;
  }
  if(method==0x82885b20u) {
    const auto satisfied=ReadOriginalGlobalFenceWaitSatisfied(ctx.r3.u32,read);
    return satisfied && *satisfied;
  }
  std::optional<bool> result;
  if(method==0x8287b230u)result=ReadOriginalGpuWatchdogNoMutation(ctx.r3.u32,ctx.r13.u32,read);
  else if(method==0x82885bc0u)result=ReadOriginalFencePending(ctx.r3.u32,read);
  else if(method==0x82886530u)
    result=ReadOriginalFenceOutstandingWithoutKick(ctx.r3.u32,read);
  else if(method==0x828865c8u)
    result=ReadOriginalFencePollWithoutKick(ctx.r3.u32,read);
  if(!result)return false;
  ctx.r3.u64=*result?1u:0u;
  return true;
}

bool TryNativeEorSaveCrc(uint32_t method,PPCContext& ctx,uint8_t* base) noexcept {
  if(!base)return false;
  const auto result=NativeSaveCrcRoute(method,ctx.lr,ctx.r3.u64,ctx.r4.u64,
      [base](uint32_t address,std::byte* out,size_t size) noexcept {
        return ReadGuest(base,address,out,size);
      });
  if(!result)return false;
  ctx.r3.u64=*result;
  return true;
}

bool TryNativeEorSaveExtent(uint32_t method,PPCContext& ctx,uint8_t* base) noexcept {
  if(!base)return false;
  const auto result=NativeSaveExtentRoute(method,ctx.lr,
      [base](uint32_t address,std::byte* out,size_t size) noexcept {
        return ReadGuest(base,address,out,size);
      });
  if(!result)return false;
  ctx.r3.u64=*result;
  return true;
}

} // namespace hulk::eor::xdk
