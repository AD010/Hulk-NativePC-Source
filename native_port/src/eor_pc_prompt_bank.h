#pragma once
// Private, offline-decoded original PC artwork. No proprietary bytes in source.
#include "eor_ui_original_dds.h"
#include <array>
#include <algorithm>
#include <utility>
#include <fstream>
#include <map>
#include <stdexcept>

namespace hulk::eor::ui {
struct PcPromptBankRecord { uint32_t hash,width,height; };
inline constexpr std::array<PcPromptBankRecord,24> kPcPromptBankRecords{{
    {0x014994ebu,64,32},{0x127d726cu,32,32},{0x1af9f921u,32,32},
    {0x44b33c0bu,64,32},{0x4b17b61fu,32,32},{0x4e9c22c2u,32,32},
    {0x511fb37eu,32,32},{0x6274200au,64,32},{0x672b004bu,32,32},
    {0x79c7fc69u,64,32},{0x79ffd3e8u,32,32},{0x88ffcf5du,32,32},
    {0x8ac04c29u,32,32},{0x9529e146u,64,32},{0x9fdfd516u,64,32},
    {0xb2796cdcu,32,32},{0xc57cf56du,32,32},{0xd0e5a631u,32,32},
    {0xd34b1a7bu,32,32},{0xd813ea9au,128,32},{0xe495ea49u,32,32},
    {0xe4c157f5u,64,32},{0xf2aefbeau,64,32},{0xf62045a7u,32,32}
}};
inline constexpr size_t kPcPromptBankBytes=143756u;
using PcPromptBank=std::map<uint32_t,OriginalPcUiImage>;
inline PcPromptBank DecodePcPromptBank(std::span<const uint8_t> bytes) {
  constexpr std::array<uint8_t,8> magic{'H','E','O','R','P','C','U','1'};
  if(bytes.size()!=kPcPromptBankBytes ||
     !std::equal(magic.begin(),magic.end(),bytes.begin()))
    throw std::invalid_argument("Invalid HEORPCU1 bank size or signature");
  size_t pos=magic.size();
  auto u32=[&]() -> uint32_t {
    if(pos>bytes.size() || bytes.size()-pos<4u)
      throw std::invalid_argument("Truncated HEORPCU1 field");
    const uint32_t v=uint32_t(bytes[pos]) | (uint32_t(bytes[pos+1])<<8u) |
        (uint32_t(bytes[pos+2])<<16u) | (uint32_t(bytes[pos+3])<<24u);
    pos+=4u;return v;
  };
  if(u32()!=kPcPromptBankRecords.size())
    throw std::invalid_argument("Unexpected HEORPCU1 record count");
  PcPromptBank result;
  for(const auto& expected:kPcPromptBankRecords) {
    const uint32_t hash=u32(),w=u32(),h=u32(),size=u32();
    if(hash!=expected.hash || w!=expected.width || h!=expected.height ||
       size!=uint64_t(w)*h*4u || pos>bytes.size() || size>bytes.size()-pos)
      throw std::invalid_argument("Invalid HEORPCU1 record identity or bounds");
    OriginalPcUiImage image;
    image.width=w;image.height=h;
    image.rgba.assign(bytes.data()+pos,bytes.data()+pos+size);
    pos+=size;
    if(!result.emplace(hash,std::move(image)).second)
      throw std::invalid_argument("Duplicate HEORPCU1 resource");
  }
  if(pos!=bytes.size())throw std::invalid_argument("Trailing HEORPCU1 bytes");
  return result;
}
inline PcPromptBank ReadPcPromptBank(const std::filesystem::path& path) {
  std::ifstream file(path,std::ios::binary|std::ios::ate);
  if(!file || file.tellg()!=static_cast<std::streamoff>(kPcPromptBankBytes))
    throw std::invalid_argument("Missing or invalid HEORPCU1 bank");
  std::vector<uint8_t> bytes(kPcPromptBankBytes);
  file.seekg(0);
  file.read(reinterpret_cast<char*>(bytes.data()),static_cast<std::streamsize>(bytes.size()));
  if(!file)throw std::invalid_argument("Incomplete HEORPCU1 bank read");
  return DecodePcPromptBank(bytes);
}
// Resolve relative to the running EXE on Windows; no original PC install needed.
const PcPromptBank& InstalledPcPromptBank() noexcept;
}
