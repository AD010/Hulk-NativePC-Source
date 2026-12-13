#include "eor_xdk_guest_memory.h"
#include "eor_native_save_crc_route.h"
#include "eor_native_save_extent.h"
#include "eor_original_fence_pending.h"
#include "eor_native_fence_issue.h"
#include "eor_native_gpu_watchdog.h"
#include <cstdlib>
#include "eor_guest_memory_range.h"
#include "eor_xex_runtime_mode.h"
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
// The direct XEXRecomp runtime and the transitional ReXGlue runtime
// expose different physical-RAM aliases. Never apply the ReX +4 GiB rule
// to XEX guest memory: its pinned VirtualFromPhysical() is the 0xA0000000
// 64 KiB window. Select only while the direct XEX host-services mode owns
// this source callback; the established ReX path remains unchanged.
bool ReadOriginalPhysical(void* base,uint32_t address,std::byte* out,size_t size) noexcept {
#ifdef _WIN32
  if(!base || !out || !size)return false;
  if(xex_runtime::DirectEorSourceCallsActive()) {
    const auto guest=memory::PlanXexPhysicalGuestAddress(address,size);
    return guest && ReadGuest(base,*guest,out,size);
  }
  constexpr uint64_t offset=0x100000000ull;
  const auto host=reinterpret_cast<uintptr_t>(base);
  if(uint64_t(address)+size>0x20000000ull ||
     uint64_t(host)>UINTPTR_MAX-offset)return false;
  return ReadGuest(reinterpret_cast<void*>(host+static_cast<uintptr_t>(offset)),address,out,size);
#else
  (void)base;(void)address;(void)out;(void)size;return false;
#endif
}

std::optional<bool> ReadNativeEorFenceDeliveryMode(uint32_t device,uint8_t* base) noexcept {
  if(!base)return {};
  auto read=[base](uint32_t address,std::byte* out,size_t size) noexcept {
    return ReadGuest(base,address,out,size);
  };
  return ReadOriginalFenceDeliveryMode(device,
      [&](uint32_t address) noexcept {return ReadOriginalFenceWord(address,read);},
      [&](uint32_t address) noexcept -> std::optional<uint8_t> {
        std::byte value{};
        if(!read(address,&value,1u))return {};
        return std::to_integer<uint8_t>(value);
      });
}
bool TryNativeEorFenceIssue(PPCContext& ctx,uint8_t* base) noexcept {
#if defined(_WIN32) && defined(HULK_EOR_ONLY)
  // Experimental direct XDK leaf, not independent physical completion.
  // Keep the proven legacy transport until its consumer is replaced.
  static const bool enabled=[] {
    const auto* mode=std::getenv("HULK_EOR_NATIVE_FENCE_ISSUE");
    return mode && std::strcmp(mode,"1")==0;
  }();
  if(!enabled || !base || ctx.lr!=0x828863acull)return false;
  return gpu::g_original_segment_authority.TryCommit([&]() noexcept {
    const auto device=ctx.r3.u32,packet=ctx.r4.u32;
    const auto read=[base](uint32_t address,std::byte* out,size_t size) noexcept {
      return ReadGuest(base,address,out,size);
    };
    const auto capture=[&]() noexcept -> std::optional<NativeFenceIssueInput> {
      const auto words=ReadOriginalFenceIssueWords(device,read);
      if(!words || !OriginalFenceIssueCallMatches(ctx.lr,packet,*words))return {};
      const auto external=ReadNativeEorFenceDeliveryMode(device,base);
      // The immediate CPU completion branch remains with its original
      // owner. Never mistake it for a completed Vulkan segment.
      if(!external || !*external)return {};
      return NativeFenceIssueInput{device,packet,words->writeback.address,
          words->writeback.segment,words->writeback.cursor,words->ticket,true};
    };
    const auto input=capture();
    if(!input)return false;
    const auto plan=BuildNativeFenceIssuePlan(*input);
    if(!plan)return false;
    std::array<uintptr_t,15> destinations{};
    for(size_t i=0;i<plan->count;++i) {
      const auto range=memory::PlanGuestMemoryRange(
          reinterpret_cast<uintptr_t>(base),plan->writes[i].address,4u);
      if(!range || range->count!=1u)return false;
      const auto address=range->parts[0].address;
      MEMORY_BASIC_INFORMATION info{};
      if(VirtualQuery(reinterpret_cast<void*>(address),&info,sizeof(info))!=sizeof(info) ||
         info.State!=MEM_COMMIT || (info.Protect&PAGE_GUARD))return false;
      const auto protection=info.Protect&0xffu;
      if(protection!=PAGE_READWRITE && protection!=PAGE_WRITECOPY &&
         protection!=PAGE_EXECUTE_READWRITE && protection!=PAGE_EXECUTE_WRITECOPY)return false;
      const auto start=uintptr_t(info.BaseAddress);
      if(address<start || address-start>info.RegionSize || info.RegionSize-(address-start)<4u)return false;
      destinations[i]=address;
    }
    // Preflight is side-effect-free. Do not retry the original after
    // the first store; the original PPC ABI also requires valid mappings.
    if(capture()!=input)return false;
    for(size_t i=0;i<plan->count;++i)
      *reinterpret_cast<volatile uint32_t*>(destinations[i])=
          memory::BigEndianWordForLittleHost(plan->writes[i].value);
    ctx.r3.u64=plan->returned;
    return true;
  });
#else
  (void)ctx;(void)base;return false;
#endif
}

static bool TryNativeEorWatchdog(PPCContext& ctx,uint8_t* base) noexcept {
#if defined(_WIN32) && defined(HULK_EOR_ONLY)
  const auto watchdog=ctx.r3.u32;
  if(!NativeWatchdogCallMatches(ctx.lr,ctx.r1.u32,watchdog))return false;
  auto read=[base](uint32_t address,std::byte* out,size_t size) noexcept {
    return ReadGuest(base,address,out,size);
  };
  // The object's clock and completion slots are stack-local. Reject
  // aliases from the independently owned device/TLS/completion reads
  // after a planned mutation; the original body handles any such case.
  unsigned local_reads=0;
  const auto word=[&](uint32_t address) noexcept -> std::optional<uint32_t> {
    if(address==watchdog+8u || address==watchdog+12u) {
      const unsigned bit=address==watchdog+8u?1u:2u;
      if(local_reads&bit)return {};
      local_reads|=bit;
    }
    return ReadOriginalFenceWord(address,read);
  };
  const auto step=PlanNativeWatchdogStep(watchdog,ctx.r13.u32,word,
      [&](uint32_t address) noexcept -> std::optional<uint8_t> {
        std::byte value{};
        if(!read(address,&value,1u))return {};
        return std::to_integer<uint8_t>(value);
      });
  if(!step)return false; // timeout: retain genuine original recovery
  std::array<uintptr_t,3> destinations{};
  for(size_t i=0;i<step->count;++i) {
    const auto range=memory::PlanGuestMemoryRange(
        reinterpret_cast<uintptr_t>(base),step->writes[i].address,4u);
    if(!range || range->count!=1u)return false;
    const auto address=range->parts[0].address;
    MEMORY_BASIC_INFORMATION info{};
    if(VirtualQuery(reinterpret_cast<void*>(address),&info,sizeof(info))!=sizeof(info) ||
       info.State!=MEM_COMMIT || (info.Protect&PAGE_GUARD))return false;
    const auto protection=info.Protect&0xffu;
    if(protection!=PAGE_READWRITE && protection!=PAGE_WRITECOPY &&
       protection!=PAGE_EXECUTE_READWRITE && protection!=PAGE_EXECUTE_WRITECOPY)return false;
    const auto start=uintptr_t(info.BaseAddress);
    if(address<start || address-start>info.RegionSize || info.RegionSize-(address-start)<4u)return false;
    destinations[i]=address;
  }
  for(size_t i=0;i<step->count;++i)
    *reinterpret_cast<volatile uint32_t*>(destinations[i])=
        memory::BigEndianWordForLittleHost(step->writes[i].value);
  ctx.r3.u64=step->keep_waiting?1u:0u;
  return true;
#else
  (void)ctx;(void)base;return false;
#endif
}

bool TryNativeEorFencePending(uint32_t method,PPCContext& ctx,uint8_t* base) noexcept {
  if(!base)return false;
  const auto read=[base](uint32_t address,std::byte* out,size_t size) noexcept {
    return ReadGuest(base,address,out,size);
  };
  if(method==0x82885b18u) {
    // Exact USA issued-ticket getter (lwz r3,10908(r3); blr).
    const auto device=ctx.r3.u32;
    if(!device || (device&3u) || uint64_t(device)+10912u>0x100000000ull)return false;
    const auto ticket=ReadOriginalFenceWord(device+10908u,read);
    if(!ticket)return false;
    ctx.r3.u64=*ticket;return true;
  }
  if(method==0x82885150u) {
    const auto external=ReadNativeEorFenceDeliveryMode(ctx.r3.u32,base);
    if(!external)return false;
    ctx.r3.u64=*external?1u:0u;return true;
  }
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
  if(method==0x8287b230u) {
    if(TryNativeEorWatchdog(ctx,base))return true;
    result=ReadOriginalGpuWatchdogNoMutation(ctx.r3.u32,ctx.r13.u32,read);
  }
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
