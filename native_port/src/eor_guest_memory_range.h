#pragma once
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace hulk::eor::xdk::memory {
// Map a bounded original 32-bit source address span into the current
// Windows process reservation. The high segment skips one 4 KiB page.
struct GuestMemoryPart {uintptr_t address=0;size_t size=0;};
struct GuestMemoryRange {std::array<GuestMemoryPart,2> parts{};size_t count=0;};
inline std::optional<GuestMemoryRange> PlanGuestMemoryRange(
    uintptr_t base,uint32_t guest,size_t size) noexcept {
  constexpr uint64_t limit=uint64_t{1}<<32;
  constexpr uint64_t split=0xe0000000u;
  if(!base||!size||uint64_t(size)>limit-guest)return {};
  const uint64_t end=uint64_t(guest)+size;
  GuestMemoryRange out;
  const auto add=[&](uint64_t first,uint64_t last) noexcept {
    const uint64_t offset=first+(first>=split?4096u:0u);
    const uint64_t count=last-first;
    if(offset>UINTPTR_MAX-base||count>UINTPTR_MAX-(base+uintptr_t(offset)))
      return false;
    out.parts[out.count++]={base+uintptr_t(offset),size_t(count)};
    return true;
  };
  if(guest<split&&end>split) {
    if(!add(guest,split)||!add(split,end))return {};
  } else if(!add(guest,end))return {};
  return out;
}
inline constexpr uint32_t kXexPhysicalGuestWindow=0xA0000000u;
inline constexpr uint64_t kXexPhysicalMemoryBytes=0x20000000ull;
// XEXRecomp's pinned kernel::VirtualFromPhysical maps the 512 MiB physical
// RAM into the 64 KiB virtual alias at 0xA0000000. Reject wrap and spans
// beyond RAM before forming the guest virtual address.
inline std::optional<uint32_t> PlanXexPhysicalGuestAddress(
    uint32_t physical_address,size_t size) noexcept {
  if(!size || uint64_t(physical_address)>=kXexPhysicalMemoryBytes ||
     uint64_t(size)>kXexPhysicalMemoryBytes-physical_address)return {};
  const uint64_t guest=uint64_t(kXexPhysicalGuestWindow)+physical_address;
  if(guest>UINT32_MAX || uint64_t(size)>(uint64_t{1}<<32)-guest)return {};
  return static_cast<uint32_t>(guest);
}

constexpr uint32_t BigEndianWordForLittleHost(uint32_t value) noexcept {
  return ((value&0xff000000u)>>24)|((value&0x00ff0000u)>>8)|
      ((value&0x0000ff00u)<<8)|((value&0x000000ffu)<<24);
}
}

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <psapi.h>
namespace hulk::eor::xdk::memory {
// QueryWorkingSetEx reports the protection of specific resident pages,
// unlike VirtualQuery which scans a potentially enormous contiguous region.
// No persistent permission cache: check each page on every read. On cold,
// unknown, guarded or inaccessible pages the caller MUST use VirtualQuery.
// https://learn.microsoft.com/windows/win32/api/psapi/ns-psapi-psapi_working_set_ex_block
inline bool IsReadableHostProtection(DWORD protect) noexcept {
  if(protect&PAGE_GUARD)return false;
  switch(protect&0xffu) {
    case PAGE_READONLY: case PAGE_READWRITE: case PAGE_WRITECOPY:
    case PAGE_EXECUTE_READ: case PAGE_EXECUTE_READWRITE:
    case PAGE_EXECUTE_WRITECOPY:return true;
    default:return false;
  }
}
inline bool ResidentGuestPagesReadable(uintptr_t address,size_t length) noexcept {
  using Query=BOOL (WINAPI*)(HANDLE,PVOID,DWORD);
  static const Query query=[]() noexcept -> Query {
    const auto module=GetModuleHandleW(L"kernel32.dll");
    return module?std::bit_cast<Query>(GetProcAddress(module,"K32QueryWorkingSetEx")):nullptr;
  }();
  static const uintptr_t page=[]() noexcept -> uintptr_t {
    SYSTEM_INFO info{};GetSystemInfo(&info);return info.dwPageSize;
  }();
  if(!query || !page || (page&(page-1u)) || !length ||
      length-1u>UINTPTR_MAX-address)return false;
  const auto first=address&~(page-1u),last=(address+length-1u)&~(page-1u);
  const auto count=(last-first)/page+1u;
  // #361 geometry capture dominated the original Draw hook. A large VB
  // previously forced VirtualQuery to walk the full contiguous guest
  // reservation on every comparison. Query only the pages touched by
  // this allocation, in bounded batches. No persistent protection cache:
  // cold/unknown/guarded pages still take the original checked fallback.
  const auto checked=[&](auto& pages) noexcept {
    for(size_t base=0;base<count;) {
      const size_t n=(count-base<pages.size())?count-base:pages.size();
      for(size_t i=0;i<n;++i) {
        pages[i].VirtualAddress=reinterpret_cast<void*>(first+(base+i)*page);
        pages[i].VirtualAttributes.Flags=0;
      }
      if(!query(GetCurrentProcess(),pages.data(),static_cast<DWORD>(n*sizeof(pages[0]))))return false;
      for(size_t i=0;i<n;++i) {
        const auto& attributes=pages[i].VirtualAttributes;
        if(!attributes.Valid || !IsReadableHostProtection(static_cast<DWORD>(attributes.Win32Protection)))
          return false;
      }
      base+=n;
    }
    return true;
  };
  if(count<=4u) {
    std::array<PSAPI_WORKING_SET_EX_INFORMATION,4> pages{};
    return checked(pages);
  }
  // All original guest buffer snapshots are bounded at 8 MiB. Avoid
  // unbounded page queries for unrelated large memory research requests.
  if(length>(8u<<20))return false;
  std::array<PSAPI_WORKING_SET_EX_INFORMATION,256> pages{};
  return checked(pages);
}
} // namespace hulk::eor::xdk::memory
#endif
