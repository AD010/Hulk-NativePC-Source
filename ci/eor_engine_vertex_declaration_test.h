#pragma once
#include "../native_port/src/eor_engine_vertex_declaration.h"
#include <algorithm>
#include <cstring>
#include <random>
#include <stdexcept>
#include <iostream>

namespace hulk::eor::tests {
inline void TestEngineVertexDeclaration() {
  using namespace hulk::eor::native;
  const auto check=[](bool ok){if(!ok)throw std::runtime_error("Engine vertex declaration mismatch");};
  const auto put=[](std::byte* p,uint32_t w){for(unsigned j=0;j<4;++j)p[j]=std::byte((w>>(24-8*j))&255u);};
  std::array<std::byte,64*12> raw{};
  std::mt19937 rng(0x826761d8u);
  uint64_t cases=0;
  // Independently generated host fields provide the expected exact decoder result.
  for(uint32_t count=1;count<=64;++count)for(uint32_t iteration=0;iteration<256;++iteration) {
    std::vector<EngineVertexElement> expected;
    uint16_t mask=0;
    for(uint32_t i=0;i<count;++i){
      const auto stream=uint16_t(rng()%16),offset=uint16_t(rng());
      const auto type=uint32_t(rng()),usage=uint32_t(rng());
      put(raw.data()+i*12,(uint32_t(stream)<<16)|offset);
      put(raw.data()+i*12+4,type);put(raw.data()+i*12+8,usage);
      expected.push_back({stream,offset,type,usage});mask|=uint16_t(1u<<stream);
    }
    auto bytes=std::span(raw).first(count*12);
    auto got=DecodeEngineVertexDeclaration(0x100,bytes);
    check(got && got->object==0x100 && got->streams==mask && got->elements==expected && !got->font_main_elements);++cases;
    const auto slot=iteration%count;
    put(raw.data()+slot*12,(16u<<16)|expected[slot].byte_offset);
    check(!DecodeEngineVertexDeclaration(0x100,bytes));++cases;
    put(raw.data()+slot*12,(uint32_t(expected[slot].stream)<<16)|expected[slot].byte_offset);
    check(!DecodeEngineVertexDeclaration(0x100,bytes.first(bytes.size()-1)));++cases;
    std::array<std::byte,52+64*12> object{};
    put(object.data()+24,count);std::copy(bytes.begin(),bytes.end(),object.begin()+52);
    unsigned calls=0;
    auto read=[&](uint32_t a,std::byte* dst,size_t n){++calls;if(a<0x100 || uint64_t(a-0x100)+n>object.size())return false;std::memcpy(dst,object.data()+a-0x100,n);return true;};
    got=ReadEngineVertexDeclaration(0x100,read);
    check(got && got->elements==expected && calls==2);++cases;
    calls=0;put(object.data()+24,65);
    check(!ReadEngineVertexDeclaration(0x100,read) && calls==1);++cases;
    calls=0;check(!ReadEngineVertexDeclaration(0xfffffff0u,read) && calls==0);++cases;
  }
  constexpr uint32_t font[]={0,0x2A23B9,0,12,0x182886,0xA0000,16,0x2C23A5,0x50000};
  for(size_t i=0;i<9;++i)put(raw.data()+i*4,font[i]);
  check(DecodeEngineVertexDeclaration(1,std::span(raw).first(36))->font_main_elements);++cases;
  raw[35]^=std::byte{1};check(!DecodeEngineVertexDeclaration(1,std::span(raw).first(36))->font_main_elements);++cases;
  check(!DecodeEngineVertexDeclaration(0,std::span(raw).first(36)));++cases;
  std::cout<<cases<<" engine vertex declaration checks\n";
}
} // namespace hulk::eor::tests
