#include "../native_port/src/eor_guest_memory_range.h"
#include <cstdlib>
using namespace hulk::eor::xdk::memory;
static void Check(bool ok){if(!ok)std::abort();}
int main(){
  constexpr uintptr_t base=0x100000000ull;
  auto r=PlanGuestMemoryRange(base,0x1234,16);
  Check(r&&r->count==1&&r->parts[0].address==base+0x1234&&r->parts[0].size==16);
  r=PlanGuestMemoryRange(base,0xdffffffcu,8);
  Check(r&&r->count==2&&r->parts[0].size==4&&r->parts[1].size==4);
  Check(r->parts[0].address==base+0xdffffffcu&&r->parts[1].address==base+0xe0001000u);
  r=PlanGuestMemoryRange(base,0xdffffffcu,4);
  Check(r&&r->count==1&&r->parts[0].size==4);
  r=PlanGuestMemoryRange(base,0xe0000000u,4);
  Check(r&&r->count==1&&r->parts[0].address==base+0xe0001000u);
  r=PlanGuestMemoryRange(base,0xfffffffcu,4);
  Check(r&&r->parts[0].address==base+0x100000ffCull);
  Check(!PlanGuestMemoryRange(base,0xfffffffcu,5));
  Check(!PlanGuestMemoryRange(base,0,0));
  Check(!PlanGuestMemoryRange(0,0,4));
  Check(!PlanGuestMemoryRange(UINTPTR_MAX-3,0,4));
  Check(!PlanGuestMemoryRange(UINTPTR_MAX-8,16,4));
  Check(BigEndianWordForLittleHost(0x3c888889u)==0x8988883cu);
  Check(BigEndianWordForLittleHost(0x01234567u)==0x67452301u);
  Check(BigEndianWordForLittleHost(BigEndianWordForLittleHost(0x12345678u))==0x12345678u);
}
