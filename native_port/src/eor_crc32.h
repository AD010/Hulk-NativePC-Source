#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace hulk::eor {
// Shared PC 0x5fefc0 and USA 0x826b45b8 buffer CRC semantics.
// Both original 256-entry tables were checked against the reflected
// polynomial in HULK_PC_USA_SAVE_SERIALIZER_2026-12-04.md. Generate the
// table from the polynomial, without copying original executable bytes.
inline constexpr auto kCrc32Table=[] {
  std::array<uint32_t,256> table{};
  for(uint32_t i=0;i<table.size();++i) {
    uint32_t v=i;
    for(unsigned bit=0;bit<8;++bit)
      v=(v>>1)^((v&1u)?0xedb88320u:0u);
    table[i]=v;
  }
  return table;
}();
// An incremental native byte-buffer implementation. All state is owned
// by the caller; no PPC registers, guest address space or runtime hooks.
class Crc32 {
 public:
  constexpr void Update(std::span<const std::byte> bytes) noexcept {
    for(const auto b:bytes)
      state_=(state_>>8)^kCrc32Table[(state_^std::to_integer<uint8_t>(b))&255u];
  }
  constexpr uint32_t Value() const noexcept {return state_^0xffffffffu;}
 private:
  uint32_t state_=0xffffffffu;
};
inline constexpr uint32_t BufferCrc32(std::span<const std::byte> bytes) noexcept {
  Crc32 crc;
  crc.Update(bytes);
  return crc.Value();
}
} // namespace hulk::eor
