#pragma once
#include "../native_port/src/eor_original_pixel_group_owners.h"
#include <cstdlib>
#include <vector>
#include <algorithm>
namespace hulk::eor::tests {
inline void TestOriginalPixelGroupOwners() {
  using namespace native;
  const auto check=[](bool ok){if(!ok)std::abort();};
  std::vector<std::byte> mem(0x10000);
  uint32_t blocked=0xffffffffu;
  const auto read=[&](uint32_t addr,std::byte* dest,size_t n) noexcept {
    if(uint64_t(addr)+n>mem.size() || (blocked>=addr && uint64_t(blocked)<uint64_t(addr)+n))return false;
    std::copy_n(mem.data()+addr,n,dest);return true;
  };
  const auto put=[&](uint32_t at,uint32_t word) {
    for(unsigned i=0;i<4;++i)mem[at+i]=std::byte(word>>(24u-8u*i));
  };
  constexpr uint32_t ctx=0x100,rows=0x400,row=rows+12,groups=0x800,params=0x2000;
  put(ctx+160,groups);put(ctx+164,8);put(ctx+184,rows);put(ctx+188,3);
  put(row,1);mem[row+8]=std::byte{1};mem[row+9]=std::byte{3};
  const auto pack=[](uint32_t slot,uint32_t count,uint32_t index){return slot|(count<<9)|(index<<16);};
  for(uint32_t i=0;i<128;++i)put(params+i*16,0x11000000u+i);
  // Exhaust all 16 pixel slots and zero-length, overlapping and raw-wrapper
  // cases. Groups outside the host pixel slot range are not treated as assets.
  for(uint32_t slot=0;slot<32;++slot)for(uint32_t count=0;count<24;++count) {
    put(groups+8,pack(slot,count,4));put(groups+12,pack(5,4,64));put(groups+16,pack(7,1,100));
    put(params+100*16,0); // raw wrapper-only parameter, not ERTexture
    const auto actual=ReadOriginalPixelGroupAssets(ctx,row,params,2,read);
    check(bool(actual));OriginalPixelGroupAssets expected{};
    for(uint32_t j=0;j<count && slot+j<16;++j){expected.written|=uint16_t(1u<<(slot+j));expected.assets[slot+j]=0x11000004u+j;}
    for(uint32_t j=0;j<4;++j){expected.written|=uint16_t(1u<<(5+j));expected.assets[5+j]=0x11000040u+j;}
    expected.assets[7]=0;
    check(actual->written==expected.written && actual->assets==expected.assets);
  }
  check(!ReadOriginalPixelGroupAssets(ctx,row,params,1,read));
  check(!ReadOriginalPixelGroupAssets(ctx,row+1,params,2,read));
  check(!ReadOriginalPixelGroupAssets(ctx,rows+36,params,2,read));
  check(!ReadOriginalPixelGroupAssets(ctx,row,0,2,read));
  check(!ReadOriginalPixelGroupAssets(0xfffffff0u,row,params,2,read));
  check(!ReadOriginalPixelGroupAssets(ctx,row,0xfffffff0u,2,read));
  for(uint32_t at:{ctx+160,row+9,groups+12,params+64*16}) {
    blocked=at;check(!ReadOriginalPixelGroupAssets(ctx,row,params,2,read));
  }
  blocked=0xffffffffu;put(ctx+164,4);
  check(!ReadOriginalPixelGroupAssets(ctx,row,params,2,read));
  put(ctx+164,8);put(row,0xffffffffu);
  check(!ReadOriginalPixelGroupAssets(ctx,row,params,0,read));
  check(OriginalPixelGroupCaller(0x825f89f0u));check(OriginalPixelGroupCaller(0x825f8b40u));
  check(!OriginalPixelGroupCaller(0x825f89ecu));
}
} // namespace hulk::eor::tests
