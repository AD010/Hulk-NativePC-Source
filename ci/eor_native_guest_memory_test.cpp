#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "eor_guest_memory.h"
#include "eor_guest_memory_range.h"
#include "eor_xex_runtime_mode.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>

namespace {
void Check(bool value) { if(!value)std::abort(); }
}
int main() {
  using namespace hulk::eor;
  constexpr uintptr_t fake_base=0x10000000u;
  const auto split=xdk::memory::PlanGuestMemoryRange(fake_base,0xDFFFFFF0u,32u);
  Check(split && split->count==2u);
  Check(split->parts[0].address==fake_base+0xDFFFFFF0u && split->parts[0].size==16u);
  Check(split->parts[1].address==fake_base+0xE0001000u && split->parts[1].size==16u);
  Check(!xdk::memory::PlanGuestMemoryRange(fake_base,0xFFFFFFFFu,2u));
  Check(!xdk::memory::PlanGuestMemoryRange(fake_base,0u,0u));

  const auto physical=xdk::memory::PlanXexPhysicalGuestAddress(0x3000u,16u);
  Check(physical && *physical==0xA0003000u);
  Check(xdk::memory::PlanXexPhysicalGuestAddress(0x1FFFFFFFu,1u)==0xBFFFFFFFu);
  Check(!xdk::memory::PlanXexPhysicalGuestAddress(0x1FFFFFFFu,2u));
  Check(!xdk::memory::PlanXexPhysicalGuestAddress(0x20000000u,1u));

  // Reserve a sparse 2.5 GiB guest address space without committing it.
  // Only the low guest pages and the real 0xA0000000 physical alias are committed.
  constexpr size_t guest_reservation=0xA0010000ull;
  auto* base=static_cast<std::byte*>(VirtualAlloc(nullptr,guest_reservation,
      MEM_RESERVE,PAGE_NOACCESS));
  Check(base!=nullptr);
  auto release=[&] { if(base)VirtualFree(base,0,MEM_RELEASE); };
  auto* low=static_cast<std::byte*>(VirtualAlloc(base+0x1000u,0x1000u,
      MEM_COMMIT,PAGE_READWRITE));
  Check(low==base+0x1000u);
  std::array<std::byte,16> expected{};
  for(size_t i=0;i<expected.size();++i)expected[i]=std::byte(0x30u+i);
  std::memcpy(low,expected.data(),expected.size());
  std::array<std::byte,16> copied{};
  Check(guest_memory::Read(base,0x1000u,copied.data(),copied.size()));
  Check(copied==expected);
  const auto equal=guest_memory::Compare(base,0x1000u,expected.data(),expected.size());
  Check(equal && *equal);
  auto changed=expected;
  changed[3]^=std::byte{0x55};
  const auto unequal=guest_memory::Compare(base,0x1000u,changed.data(),changed.size());
  Check(unequal && !*unequal);

  auto* denied=static_cast<std::byte*>(VirtualAlloc(base+0x5000u,0x1000u,
      MEM_COMMIT,PAGE_READWRITE));
  Check(denied==base+0x5000u);
  DWORD previous=0;
  Check(VirtualProtect(denied,0x1000u,PAGE_NOACCESS,&previous)!=FALSE);
  Check(!guest_memory::Read(base,0x5000u,copied.data(),copied.size()));
  Check(!guest_memory::Compare(base,0x5000u,expected.data(),expected.size()));

  auto* physical_page=static_cast<std::byte*>(VirtualAlloc(base+0xA0003000ull,
      0x1000u,MEM_COMMIT,PAGE_READWRITE));
  Check(physical_page==base+0xA0003000ull);
  std::memcpy(physical_page,expected.data(),expected.size());
  xdk::xex_runtime::ActivateDirectEor();
  const bool physical_read=guest_memory::ReadOriginalPhysical(
      base,0x3000u,copied.data(),copied.size());
  xdk::xex_runtime::DeactivateDirectEor();
  Check(physical_read && copied==expected);
  release();
}
