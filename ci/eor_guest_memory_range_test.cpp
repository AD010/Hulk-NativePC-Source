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
  // Pinned XEXRecomp physical alias: 512 MiB at guest VA 0xA0000000.
  auto xex=PlanXexPhysicalGuestAddress(0u,4u);
  Check(xex && *xex==0xA0000000u);
  xex=PlanXexPhysicalGuestAddress(0x12345678u,16u);
  Check(xex && *xex==0xB2345678u);
  xex=PlanXexPhysicalGuestAddress(0x1FFFFFFFu,1u);
  Check(xex && *xex==0xBFFFFFFFu);
  Check(!PlanXexPhysicalGuestAddress(0x20000000u,1u));
  Check(!PlanXexPhysicalGuestAddress(0x1FFFFFFFu,2u));
  Check(!PlanXexPhysicalGuestAddress(0u,0u));
  Check(!PlanXexPhysicalGuestAddress(0xFFFFFFFFu,1u));
  Check(BigEndianWordForLittleHost(0x3c888889u)==0x8988883cu);
  Check(BigEndianWordForLittleHost(0x01234567u)==0x67452301u);
  Check(BigEndianWordForLittleHost(BigEndianWordForLittleHost(0x12345678u))==0x12345678u);
#ifdef _WIN32
  Check(IsReadableHostProtection(PAGE_READWRITE));
  Check(IsReadableHostProtection(PAGE_EXECUTE_READ));
  Check(!IsReadableHostProtection(PAGE_NOACCESS));
  Check(!IsReadableHostProtection(PAGE_EXECUTE));
  Check(!IsReadableHostProtection(PAGE_READWRITE|PAGE_GUARD));
  SYSTEM_INFO si{};GetSystemInfo(&si);
  const size_t page=si.dwPageSize;
  auto* p=static_cast<volatile unsigned char*>(VirtualAlloc(nullptr,page*3,
      MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE));
  Check(p!=nullptr);
  p[0]=1;p[page]=2;p[2*page]=3;
  const auto start=reinterpret_cast<uintptr_t>(p);
  DWORD old=0;
  // Warm pages are a fast-path candidate, but trimming by the OS is
  // allowed. The actual protection changes MUST never be admitted.
  (void)ResidentGuestPagesReadable(start,page*3);
  Check(VirtualProtect(const_cast<unsigned char*>(p)+page,page,PAGE_NOACCESS,&old)!=0);
  Check(!ResidentGuestPagesReadable(start+page-1,2));
  Check(!ResidentGuestPagesReadable(start+page,1));
  Check(VirtualProtect(const_cast<unsigned char*>(p)+page,page,PAGE_READWRITE|PAGE_GUARD,&old)!=0);
  Check(!ResidentGuestPagesReadable(start+page,1));
  MEMORY_BASIC_INFORMATION info{};
  Check(VirtualQuery(const_cast<unsigned char*>(p)+page,&info,sizeof(info))==sizeof(info));
  Check((info.Protect&PAGE_GUARD)!=0);
  Check(!ResidentGuestPagesReadable(UINTPTR_MAX-1,4));
  Check(VirtualFree(const_cast<unsigned char*>(p),0,MEM_RELEASE)!=0);
  // Exercise both sides of a 256-page batch boundary. A guard in a
  // later batch must not be admitted based on the earlier readable one.
  auto* large=static_cast<volatile unsigned char*>(VirtualAlloc(nullptr,page*260,
      MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE));
  Check(large!=nullptr);
  for(size_t i=0;i<260;++i)large[page*i]=static_cast<unsigned char>(i);
  const auto large_start=reinterpret_cast<uintptr_t>(large);
  (void)ResidentGuestPagesReadable(large_start,page*260);
  Check(VirtualProtect(const_cast<unsigned char*>(large)+page*257,page,PAGE_NOACCESS,&old)!=0);
  Check(!ResidentGuestPagesReadable(large_start,page*260));
  Check(VirtualProtect(const_cast<unsigned char*>(large)+page*257,page,PAGE_READWRITE|PAGE_GUARD,&old)!=0);
  Check(!ResidentGuestPagesReadable(large_start,page*260));
  Check(VirtualQuery(const_cast<unsigned char*>(large)+page*257,&info,sizeof(info))==sizeof(info));
  Check((info.Protect&PAGE_GUARD)!=0);
  Check(VirtualFree(const_cast<unsigned char*>(large),0,MEM_RELEASE)!=0);
#endif
}
