#pragma once
#include "../native_port/src/eor_normalized_name_crc.h"
#include <cassert>

inline void TestOriginalNormalizedNameCrc() {
  using hulk::eor::NormalizedNameCrc;
  static_assert(NormalizedNameCrc("PC_LOW: 6.10.299530")==0x14485c10u);
  static_assert(NormalizedNameCrc("XENON: 5.8.294792")==0x3e911208u);
  static_assert(NormalizedNameCrc("1abc")==NormalizedNameCrc("_1ABC"));
  static_assert(NormalizedNameCrc("1abc")!=NormalizedNameCrc("A1ABC"));
  static_assert(NormalizedNameCrc("")==0u);
  // Independently model the PC instruction-level initial state and byte
  // classification, including signed char comparisons on high bytes.
  // Original routine is not executed by this portable source test.
  const auto reference=[](std::string_view text) {
    uint32_t value=0xffffffffu;
    const auto consume=[&](uint32_t byte) {
      value^=byte;
      for(unsigned bit=0;bit<8;++bit)
        value=(value>>1)^((value&1u)?0xedb88320u:0u);
    };
    if(!text.empty() && static_cast<uint8_t>(text.front())>=48u &&
       static_cast<uint8_t>(text.front())<=57u)value=0xd6295c17u;
    for(unsigned char b:text) {
      if(!b)break;
      const int signed_byte=b<128u?int(b):int(b)-256;
      uint32_t mapped=95u;
      if(static_cast<uint8_t>(b+0x9fu)<=0x19u)mapped=b-32u;
      else if((signed_byte>=65 && signed_byte<=90) ||
              (signed_byte>=48 && signed_byte<=57))mapped=b;
      consume(mapped);
    }
    return ~value;
  };
  for(unsigned a=0;a<256;++a)for(unsigned b=0;b<256;++b) {
    const char bytes[]{static_cast<char>(a),static_cast<char>(b)};
    const std::string_view input(bytes,2);
    assert(NormalizedNameCrc(input)==reference(input));
  }
}
