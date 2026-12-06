#pragma once
#include "../native_port/src/eor_engine_material_textures.h"
#include <cstring>
#include <iostream>
#include <random>
#include <stdexcept>
#include <vector>
namespace hulk::eor::tests {
inline void TestEngineMaterialTextures() {
  using namespace hulk::eor::native;
  const auto check=[](bool ok){if(!ok)throw std::runtime_error("Engine texture parameter mismatch");};
  constexpr uint32_t material=0x100,selector=0x400,rows=0x500,groups=0x900,params=0x2000;
  std::vector<std::byte> mem(0x4000);
  const auto word=[&](uint32_t at,uint32_t value){for(unsigned i=0;i<4;++i)mem[at+i]=std::byte((value>>(24-i*8))&255u);};
  uint32_t missing=0;
  const auto read=[&](uint32_t at,std::byte* dst,size_t size){
    if(uint64_t(at)+size>mem.size() || (missing && at<=missing && uint64_t(at)+size>missing))return false;
    std::memcpy(dst,mem.data()+at,size);return true;
  };
  std::mt19937 rng(0x825f87b0u);
  word(material+160,groups);word(material+164,32);word(material+184,rows);word(material+188,32);
  uint64_t cases=0;
  for(uint32_t iteration=0;iteration<16384;++iteration) {
    const uint32_t state=rng()%4,pass=rng()%4,selection=rng()%4;
    const auto row=pass*state+selection;
    mem[material+99]=std::byte(pass);word(material+232,state);word(selector,selection);
    const uint32_t start=rng()%8,skip=rng()%4,count=rng()%17;
    word(rows+row*12,start);mem[rows+row*12+8]=std::byte(skip);mem[rows+row*12+9]=std::byte(count);
    for(uint32_t p=0;p<256;++p)word(params+p*16,(p%5)?0x800000u+p:0);
    missing=(iteration%3==0)?params+(rng()%256)*16:0;
    const uint16_t mask=uint16_t(rng());
    EnginePixelTextureParameters expected{};
    for(uint32_t i=0;i<count;++i){
      const uint32_t slot=rng()%24,n=rng()%32,base=rng()%224;
      word(groups+(start+skip+i)*4,(base<<16)|(n<<9)|slot);
      for(uint32_t j=0;j<n;++j){
        if(slot+j>=16 || !(mask&(1u<<(slot+j))))continue;
        expected.written|=uint16_t(1u<<(slot+j));
        const auto p=base+j;
        expected.asset[slot+j]=(p%5 && missing!=params+p*16)?0x800000u+p:0;
      }
    }
    const auto actual=ReadEnginePixelTextureParameters(material,selector,params,read,mask);
    check(actual && actual->asset==expected.asset && actual->written==expected.written);++cases;
  }
  missing=0;mem[material+99]=std::byte{0};word(selector,0);word(rows,0);mem[rows+8]=std::byte{0};mem[rows+9]=std::byte{2};
  word(groups,1u<<9 | 1u<<16);word(groups+4,1u<<9 | 2u<<16);word(params+16,0x1234);word(params+32,0);
  auto a=ReadEnginePixelTextureParameters(material,selector,params,read);
  check(a && a->written==1 && !a->asset[0]);++cases;
  word(params+32,0x5678);missing=params+32;
  a=ReadEnginePixelTextureParameters(material,selector,params,read);check(a && a->written==1 && !a->asset[0]);++cases;
  missing=groups+4;check(!ReadEnginePixelTextureParameters(material,selector,params,read));++cases;
  missing=0;word(material+188,0);check(!ReadEnginePixelTextureParameters(material,selector,params,read));++cases;
  check(!ReadEnginePixelTextureParameters(0xfffffff0u,selector,params,read));++cases;
  std::cout<<cases<<" engine material texture comparisons\n";
}
} // namespace hulk::eor::tests
