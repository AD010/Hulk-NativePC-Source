#pragma once
#include "../native_port/src/eor_engine_material_pass.h"
#include <algorithm>
#include <cstring>
#include <stdexcept>
#include <vector>
#include <iostream>
namespace hulk::eor::tests {
inline void TestEngineMaterialPass() {
  using namespace hulk::eor::native;
  const auto check=[](bool b){if(!b)throw std::runtime_error("Engine material pass mismatch");};
  constexpr uint32_t ctx=0x100,records=0x1000,vs=0xd000,ps=0xe000,samplers=0xf000;
  std::vector<std::byte> mem(0x12000);
  const auto word=[&](uint32_t at,uint32_t v){for(unsigned i=0;i<4;++i)mem[at+i]=std::byte((v>>(24-8*i))&255u);};
  bool sparse=false;uint32_t fail=0;
  const auto read=[&](uint32_t at,std::byte* dst,size_t n){
    if(uint64_t(at)+n>mem.size() || (fail && at<=fail && uint64_t(at)+n>fail) ||
       (sparse && at>=samplers && n>4))return false;
    std::memcpy(dst,mem.data()+at,n);return true;
  };
  word(ctx+112,records);word(ctx+124,vs);word(ctx+136,ps);word(ctx+196,samplers);
  for(uint32_t i=0;i<256;++i){word(vs+i*8,0x200000+i);word(ps+i*8,0x300000+i);}
  for(uint32_t i=0;i<255;++i)mem[samplers+4*i]=std::byte(0x80u|(i%16));
  uint64_t cases=0;
  for(uint32_t state=1;state<=512;++state)for(uint32_t count=0;count<=255;++count){
    const uint32_t at=records+(state-1)*92,vi=state%256,pi=(state+count)%256;
    const uint32_t first=255-count;
    mem[at+84]=std::byte(vi);mem[at+85]=std::byte(pi);mem[at+87]=std::byte(count);
    mem[at+80]=std::byte(first>>8);mem[at+81]=std::byte(first&255);
    uint16_t expected=0;for(uint32_t j=first;j<first+count;++j)expected|=uint16_t(1u<<(j%16));
    sparse=bool(state&1u);
    const auto pass=ReadEngineMaterialPass(ctx,state,read);
    check(pass && pass->context==ctx && pass->state==state && pass->vertex_entry==vs+vi*8 &&
      pass->pixel_entry==ps+pi*8 && pass->vertex_object==0x200000+vi &&
      pass->pixel_object==0x300000+pi && pass->sampler_write_mask==expected &&
      std::equal(pass->record.begin(),pass->record.end(),mem.begin()+at));++cases;
  }
  sparse=false;
  check(!ReadEngineMaterialPass(ctx,0,read));++cases;
  check(!ReadEngineMaterialPass(ctx,513,read));++cases;
  check(!ReadEngineMaterialPass(0xffffffffu,1,read));++cases;
  check(!ReadEngineMaterialPass(0,1,read));++cases;
  fail=ctx+124;check(!ReadEngineMaterialPass(ctx,1,read));++cases;fail=0;
  word(ctx+112,0xfffffff0u);check(!ReadEngineMaterialPass(ctx,1,read));++cases;word(ctx+112,records);
  word(ctx+136,0xfffffffcu);check(!ReadEngineMaterialPass(ctx,1,read));++cases;word(ctx+136,ps);
  fail=samplers;auto pass=ReadEngineMaterialPass(ctx,1,read);check(pass && !pass->sampler_write_mask);++cases;fail=0;
  mem[samplers]=std::byte{16};pass=ReadEngineMaterialPass(ctx,1,read);check(pass && !pass->sampler_write_mask);++cases;
  check(!ReadEngineSamplerWrites(0xffffffffu,0,1,read));++cases;
  check(ReadEngineSamplerWrites(0,0,0,read)==0);++cases;
  std::cout<<cases<<" engine material pass checks\n";
}
} // namespace hulk::eor::tests
