#pragma once
#include "../native_port/src/eor_native_save_crc_route.h"
#include "../native_port/src/eor_native_save_extent.h"
#include <cassert>
#include <cstring>
#include <vector>

inline void TestNativeSaveCrcRoute() {
  using hulk::eor::NativeSaveCrcRoute;
  using hulk::eor::ComputeOriginalSaveExtent;
  hulk::eor::OriginalSaveExtentCounts counts{};
  assert(ComputeOriginalSaveExtent(counts,true)->declared==16521u);
  assert(ComputeOriginalSaveExtent(counts,false)->declared==2181u);
  counts.lists={1,2,3,4};counts.records12=5;counts.records8a=6;
  counts.records8b=7;counts.records20=8;
  const auto extent=ComputeOriginalSaveExtent(counts,true);
  assert(extent && extent->declared==16925u && extent->rounded==16928u);
  assert(ComputeOriginalSaveExtent(counts,false)->declared==2585u);
  counts.records20=UINT32_MAX;
  assert(!ComputeOriginalSaveExtent(counts,true));
  const auto unreadable=[](uint32_t,std::byte*,size_t){return false;};
  assert(!hulk::eor::NativeSaveExtentRoute(0x8230d200u,0x8230ab28u,unreadable));
  constexpr uint32_t base=0x90000000u;
  std::vector<std::byte> bytes(8193);
  for(size_t i=0;i<bytes.size();++i)bytes[i]=std::byte((i*73u+29u)&255u);
  size_t calls=0;
  auto read=[&](uint32_t addr,std::byte* out,size_t size) {
    ++calls;
    if(addr<base || uint64_t{addr-base}+size>bytes.size())return false;
    std::memcpy(out,bytes.data()+(addr-base),size);
    return true;
  };
  for(uint64_t lr:{0x8230aaf0ull,0x8230ab7cull}) {
    for(size_t n:{0u,1u,4095u,4096u,4097u,8193u}) {
      uint64_t expected=hulk::eor::BufferCrc32(std::span(bytes).first(n));
      if(n)expected|=0xffffffff00000000ull;
      assert(NativeSaveCrcRoute(0x826b45b8u,lr,base,n,read)==expected);
      assert(NativeSaveCrcRoute(0x826b45b8u,lr,0xffffffff00000000ull|base,n,read)==expected);
    }
  }
  assert(!NativeSaveCrcRoute(0x826b45b8u,0x8230aaf0u,base,bytes.size()+1,read));
  const auto before=calls;
  assert(!NativeSaveCrcRoute(0x826b45b8u,0x8230aaa0u,base,1,read));
  assert(!NativeSaveCrcRoute(0x826b45b8u,0x8230aaf0u,0xfffffffeu,3,read));
  assert(!NativeSaveCrcRoute(0x826b45b8u,0x8230aaf0u,base,0x1000001u,read));
  assert(!NativeSaveCrcRoute(0x826b45b8u,0x8230aaf0u,0x100000000ull|base,1,read));
  assert(calls==before);
  constexpr char tag[]="XENON: 5.8.294792";
  auto name=[&](uint32_t addr,std::byte* out,size_t size) {
    if(addr<0x8201bd8cu || uint64_t{addr-0x8201bd8cu}+size>sizeof(tag))return false;
    std::memcpy(out,tag+(addr-0x8201bd8cu),size);return true;
  };
  for(uint64_t lr:{0x8230aaa0ull,0x8230ab60ull}) {
    const uint64_t expected=0xffffffff00000000ull|hulk::eor::NormalizedNameCrc(tag);
    assert(NativeSaveCrcRoute(0x826b46b0u,lr,0xffffffff8201bd8cull,0,name)==expected);
  }
  auto unterminated=[](uint32_t,std::byte* out,size_t n){std::memset(out,'X',n);return true;};
  assert(!NativeSaveCrcRoute(0x826b46b0u,0x8230aaa0u,0x8201bd8cu,0,unterminated));
  assert(!NativeSaveCrcRoute(0x826b46b0u,0x8230aaa0u,0x8201bd8du,0,name));
}
