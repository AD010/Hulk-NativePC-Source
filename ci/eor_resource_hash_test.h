#pragma once
#include "../native_port/src/eor_resource_hash.h"
#include <cassert>
#include <string>

inline void TestNativeArchiveResourceHash() {
  using hulk::eor::detail::ArchiveResourceHash;
  const auto previous=[](std::string_view input) {
    if(input.empty() || input.size()>128u)
      throw std::invalid_argument("EoR resource name length");
    std::string upper;
    upper.reserve(input.size());
    for(unsigned char byte:input) {
      if(byte<0x21u || byte>0x7eu || byte=='/' || byte=='\\')
        throw std::invalid_argument("EoR resource name must be safe ASCII");
      upper.push_back(static_cast<char>(byte>='a' && byte<='z'?byte-32:byte));
    }
    if(upper.size()>7 && (upper.compare(0,4,"TXFL")==0 ||
        upper.compare(0,4,"LFXT")==0) && upper.compare(4,3,"UI_")==0)
      upper.erase(0,4);
    uint32_t crc=0xffffffffu;
    for(unsigned char byte:upper) {
      crc^=byte;
      for(unsigned bit=0;bit<8;++bit)
        crc=(crc>>1)^((crc&1u)?0xedb88320u:0u);
    }
    return crc^0xffffffffu;
  };
  const auto compare=[&](std::string_view text) {
    bool rejected=false;
    uint32_t expected=0;
    try {expected=previous(text);}catch(const std::invalid_argument&){rejected=true;}
    try {const auto actual=ArchiveResourceHash(text);assert(!rejected && actual==expected);}
    catch(const std::invalid_argument&){assert(rejected);}
  };
  // All byte pairs, including embedded NUL, slash and high bytes.
  for(unsigned a=0;a<256u;++a)for(unsigned b=0;b<256u;++b) {
    const char text[]{static_cast<char>(a),static_cast<char>(b)};
    compare(std::string_view(text,2));
  }
  compare("");
  for(size_t n=0;n<=129u;++n) {
    const std::string body(n,'a');
    compare(body);compare("TxFlUi_"+body);compare("LfXtUi_"+body);
    compare("TXFLUI-"+body);compare("1_"+body);
  }
  // The exact seven-byte prefix without a suffix is NOT stripped.
  assert(ArchiveResourceHash("TXFLUI_")!=ArchiveResourceHash("UI_"));
  assert(ArchiveResourceHash("TXFLui_menuitems_da")==0x2f95a2b1u);
  assert(ArchiveResourceHash("LFXTui_xbox360_a_da")==0x16feb6a7u);
}
