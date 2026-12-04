#pragma once
#include "../native_port/src/eor_crc32.h"
#include <cassert>
#include <vector>

inline void TestOriginalBufferCrc32() {
  using namespace hulk::eor;
  constexpr std::array<std::byte,9> standard{std::byte{0x31},std::byte{0x32},
      std::byte{0x33},std::byte{0x34},std::byte{0x35},std::byte{0x36},
      std::byte{0x37},std::byte{0x38},std::byte{0x39}};
  static_assert(BufferCrc32(standard)==0xcbf43926u);
  static_assert(BufferCrc32({})==0u);
  const auto reference=[](std::span<const std::byte> bytes) {
    uint32_t crc=0xffffffffu;
    for(auto b:bytes) {
      crc^=std::to_integer<uint8_t>(b);
      for(unsigned i=0;i<8;++i)crc=(crc>>1)^((crc&1u)?0xedb88320u:0u);
    }
    return crc^0xffffffffu;
  };
  std::vector<std::byte> bytes(65536);
  uint32_t random=0x385b7c19u;
  for(auto& b:bytes) {
    random^=random<<13;random^=random>>17;random^=random<<5;
    b=std::byte(random&255u);
  }
  for(size_t n=0;n<=512;++n) {
    const auto input=std::span<const std::byte>(bytes).first(n);
    const auto expected=reference(input);
    assert(BufferCrc32(input)==expected);
    for(size_t split=0;split<=n;++split) {
      Crc32 crc;crc.Update(input.first(split));crc.Update(input.subspan(split));
      assert(crc.Value()==expected);
    }
  }
  for(size_t offset=0;offset<32;++offset) {
    const auto input=std::span<const std::byte>(bytes).subspan(offset);
    assert(BufferCrc32(input)==reference(input));
  }
}
