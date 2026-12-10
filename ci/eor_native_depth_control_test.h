#pragma once
#include "../native_port/src/eor_usa_material_textures.h"
#include <array>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <vector>
namespace hulk::eor::tests {
inline void TestNativeDepthControl() {
  using namespace hulk::eor::native;
  const auto check=[](bool pass){if(!pass)throw std::runtime_error("Native original depth control mismatch");};
  // Independent field-insertion oracle from the original USA rlwimi
  // operands, including the zero-DSV branch of the two enable setters.
  struct Setter {uint32_t method,shift,width;bool requires_dsv;};
  constexpr std::array<Setter,13> setters{{
      {0x8287c758u,1u,1u,true},{0x8287c798u,2u,1u,false},{0x8287c7c8u,4u,3u,false},
      {0x8287c800u,0u,1u,true},{0x8287c840u,7u,1u,false},{0x8287c878u,8u,3u,false},
      {0x8287c8a8u,11u,3u,false},{0x8287c8e0u,17u,3u,false},{0x8287c918u,14u,3u,false},
      {0x8287c948u,20u,3u,false},{0x8287c978u,23u,3u,false},{0x8287c9b0u,29u,3u,false},
      {0x8287c9e8u,26u,3u,false}}};
  const auto encode=[](const NativeDepthControl& s) {
    const auto face=[](const NativeStencilFace& f) {
      return uint32_t(f.compare)|(uint32_t(f.fail)<<3u)|(uint32_t(f.pass)<<6u)|(uint32_t(f.depth_fail)<<9u);
    };
    return uint32_t(s.stencil_test)|(uint32_t(s.depth_test)<<1u)|(uint32_t(s.depth_write)<<2u)|
        (uint32_t(s.compare)<<4u)|(uint32_t(s.two_sided)<<7u)|(face(s.front)<<8u)|(face(s.back)<<20u);
  };
  uint32_t rng=0x825f84c0u;
  const auto random=[&](){rng=rng*1664525u+1013904223u;return rng;};
  uint64_t cases=0;
  for(const auto& setter:setters)for(bool bound:{false,true})for(uint32_t arg=0;arg<65536u;++arg) {
    const uint32_t prior=random();
    const uint32_t mask=((1u<<setter.width)-1u)<<setter.shift;
    const uint32_t effective=setter.requires_dsv && !bound?0u:arg;
    const uint32_t expected=(prior&~mask)|((effective<<setter.shift)&mask);
    NativeDepthWrites writes;
    check(writes.Apply(setter.method,arg,bound));
    check(encode(writes.Overlay(DecodeLegacyDepthControl(prior)))==(expected&~8u));
    check(writes.Matches(DecodeLegacyDepthControl(expected)));
    check(!writes.Matches(DecodeLegacyDepthControl(expected^(1u<<setter.shift))));
    check(encode(ResolveNativeDepthControl(expected,writes))==(expected&~8u));
    check(encode(ResolveNativeDepthControl(expected^mask,writes))==((expected^mask)&~8u));
    ++cases;
  }
  // Actual material record layout: count byte 88; first BE16 at 82;
  // table at context+208. Use noncontiguous dispatch offsets and
  // deliberately interleave an unclassified method and repeated writes.
  struct Memory {
    std::vector<std::byte> bytes=std::vector<std::byte>(0x10000);
    uint32_t root=0x800u,fail=0u,reads=0u;
    bool sparse=false;
  } mem;
  constexpr uint32_t ctx=0x100u,records=0x1000u,table=0x1400u,vs=0x2000u,ps=0x3000u,device=0x4000u;
  constexpr uint32_t renderer=0xc00u;
  const auto put=[](Memory& m,uint32_t at,uint32_t value) {
    for(uint32_t j=0;j<4u;++j)m.bytes.at(at+j)=std::byte((value>>(24u-8u*j))&255u);
  };
  const auto read=[](void* opaque,uint32_t at,std::byte* dst,size_t n) noexcept {
    auto& m=*static_cast<Memory*>(opaque);++m.reads;
    if(at==0x82e78710u && n==4u) {
      for(uint32_t j=0;j<4u;++j)dst[j]=std::byte((m.root>>(24u-8u*j))&255u);
      return true;
    }
    if(uint64_t(at)+n>m.bytes.size() || (m.fail && at<=m.fail && uint64_t(at)+n>m.fail) ||
       (m.sparse && at>=table && at<table+1020u && n>4u))return false;
    std::memcpy(dst,m.bytes.data()+at,n);return true;
  };
  const auto reader=[&](uint32_t at,std::byte* dst,size_t n){return read(&mem,at,dst,n);};
  put(mem,ctx+112u,records);put(mem,ctx+124u,vs);put(mem,ctx+136u,ps);put(mem,ctx+208u,table);
  put(mem,mem.root+0x378u,renderer);put(mem,renderer,device);put(mem,device+0x30a8u,0x9000u);
  check(ReadOriginalEorRenderDevice(reader)==device);
  std::array<std::byte,92> record{};record[83]=std::byte{5};record[84]=std::byte{7};
  record[85]=std::byte{9};record[88]=std::byte{17};
  std::memcpy(mem.bytes.data()+records,record.data(),record.size());
  for(uint32_t i=0;i<setters.size();++i) {
    const auto offset=4u*(i*3u+1u);
    put(mem,device+64u+offset,setters[i].method);
    put(mem,table+4u*(i+5u),(offset<<16u)|(0x100u+i));
  }
  // Unknown setter does not prove a state. Repeat the source write for
  // depth and back depth-fail, proving last-write semantics and order.
  put(mem,device+64u+0x200u,0x82870000u);
  put(mem,table+4u*18u,0x02000005u);
  put(mem,table+4u*19u,0x00040000u);
  put(mem,table+4u*20u,((4u*(11u*3u+1u))<<16u)|7u);
  put(mem,table+4u*21u,0x00040001u);
  const auto full=ReadEngineDepthWrites(ctx,record,device,true,reader);
  check(full && full->fields==0x1fffu && full->state.depth_test);
  check(full && uint32_t(full->state.back.depth_fail)==7u);
  mem.sparse=true;
  const auto sparse=ReadEngineDepthWrites(ctx,record,device,true,reader);
  check(sparse && sparse->fields==full->fields && sparse->state==full->state);
  mem.sparse=false;
  const auto detached=ReadEngineDepthWrites(ctx,record,device,false,reader);
  check(detached && !detached->state.depth_test && !detached->state.stencil_test);
  auto empty=record;empty[88]=std::byte{};
  const auto none=ReadEngineDepthWrites(ctx,empty,device,true,reader);
  check(none && !none->fields);
  mem.fail=table+4u*10u;check(!ReadEngineDepthWrites(ctx,record,device,true,reader));mem.fail=0;
  put(mem,table+4u*19u,0x00050000u);check(!ReadEngineDepthWrites(ctx,record,device,true,reader));
  put(mem,table+4u*19u,0x00040000u);
  put(mem,ctx+208u,0xfffffffcu);check(!ReadEngineDepthWrites(ctx,record,device,true,reader));
  put(mem,ctx+208u,table);
  // The production history reads this once at the setter. A Draw must
  // match the device, actual record and stage entries without guest reads.
  xdk::OriginalObservedPassHistory history;
  history.Remember(&mem,ctx,1u,read);
  const auto before=mem.reads;
  const auto captured=history.FindDepthWrites(&mem,ctx,1u,device,record,vs+56u,ps+72u);
  check(captured && captured->fields==full->fields && captured->state==full->state && before==mem.reads);
  check(!history.FindDepthWrites(&mem,ctx,2u,device,record,vs+56u,ps+72u));
  check(!history.FindDepthWrites(&mem,ctx,1u,device+4u,record,vs+56u,ps+72u));
  check(!history.FindDepthWrites(&mem,ctx,1u,device,record,vs+64u,ps+72u));
  check(!history.FindDepthWrites(&mem,ctx,1u,device,empty,vs+56u,ps+72u));
  auto other=mem;check(!history.FindDepthWrites(&other,ctx,1u,device,record,vs+56u,ps+72u));
  history.Remember(&mem,ctx,0u,read);check(!history.FindDepthWrites(&mem,ctx,1u,device,record,vs+56u,ps+72u));
  history.Remember(&mem,ctx,1u,read);mem.root=0u;
  history.Remember(&mem,ctx,1u,read);check(!history.FindDepthWrites(&mem,ctx,1u,device,record,vs+56u,ps+72u));
  check(cases==1703936u);
  std::cout<<cases<<" native depth/stencil setter comparisons; ordered source records and history PASS\n";
}
} // namespace hulk::eor::tests
