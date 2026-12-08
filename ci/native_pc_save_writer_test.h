#pragma once
#include "../native_port/src/native_pc_save_writer.h"
#include <cassert>
#include <random>

inline void TestRetailPcSaveWriter() {
  using namespace hulk::save::format;
  using hulk::eor::OriginalSaveExtentCounts;
  std::mt19937 rng(0x4c4c80u);
  const auto word=[](const std::vector<std::byte>& data,size_t at) {
    uint32_t v=0;
    for(unsigned i=0;i<4u;++i)v|=uint32_t(std::to_integer<uint8_t>(data[at+i]))<<(8u*i);
    return v;
  };
  for(unsigned n=0;n<4096u;++n) {
    OriginalSaveExtentCounts counts;
    for(auto& x:counts.lists)x=rng()%32u;
    counts.records12=rng()%32u;counts.records8a=rng()%32u;
    counts.records8b=rng()%32u;counts.records20=rng()%32u;
    const size_t declared=2181u+8u*(counts.lists[0]+counts.lists[1]+counts.lists[2]+counts.lists[3])+12u*counts.records12+8u*(counts.records8a+counts.records8b)+20u*counts.records20;
    std::vector<std::byte> payload(declared-12u);
    for(auto& b:payload)b=std::byte(rng()&255u);
    const auto bytes=EncodeRetailPcSaveEnvelope(counts,payload);
    assert(bytes && bytes->size()==((declared+31u)/32u)*32u);
    assert(word(*bytes,4u)==declared && word(*bytes,8u)==0x14485c10u);
    assert(std::equal(payload.begin(),payload.end(),bytes->begin()+12u));
    assert(std::all_of(bytes->begin()+declared,bytes->end(),[](std::byte b){return b==std::byte{0};}));
    uint32_t crc=0xffffffffu;
    for(size_t p=12u;p<bytes->size();++p) {
      crc^=std::to_integer<uint8_t>((*bytes)[p]);
      for(unsigned bit=0;bit<8u;++bit)crc=(crc>>1)^((crc&1u)?0xedb88320u:0u);
    }
    assert(word(*bytes,0u)==(crc^0xffffffffu));
    assert(!EncodeRetailPcSaveEnvelope(counts,std::span<const std::byte>(payload).first(payload.size()-1u)));
    payload.push_back(std::byte{0});
    assert(!EncodeRetailPcSaveEnvelope(counts,payload));
  }
  OriginalSaveExtentCounts too_large;
  too_large.records20=UINT32_MAX;
  assert(!EncodeRetailPcSaveEnvelope(too_large,{}));
}
