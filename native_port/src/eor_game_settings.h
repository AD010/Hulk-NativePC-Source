#pragma once
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace hulk::eor {
// Host representation of the recovered 36-byte EoR settings block.
// Only +3 and +5..+7 remain opaque; this is not a packed overlay of
// either original executable.
struct GameSettings {
  bool invert_pitch=false,invert_yaw=false,subtitles=true;
  float horizontal_speed=1.f,vertical_speed=1.f;
  float music_gain=1.f,sfx_gain=1.f,dialog_gain=1.f;
  bool vibration=false;
  float horizontal_dead_zone=0.8f,vertical_dead_zone=0.8f;
  bool operator==(const GameSettings&) const = default;
};
enum class SettingsByteOrder { Little,Big };
inline constexpr size_t kOriginalGameSettingsSize=36u;
inline bool ValidGameSettings(const GameSettings& s) noexcept {
  const auto speed=[](float v){return std::isfinite(v)&&v>=0.01f&&v<=3.f;};
  const auto gain=[](float v){return std::isfinite(v)&&v>=0.f&&v<=1.f;};
  const auto dead_zone=[](float v){return std::isfinite(v)&&v>=0.01f&&v<=1.f;};
  return speed(s.horizontal_speed)&&speed(s.vertical_speed)&&
      gain(s.music_gain)&&gain(s.sfx_gain)&&gain(s.dialog_gain)&&
      dead_zone(s.horizontal_dead_zone)&&dead_zone(s.vertical_dead_zone);
}
namespace settings_detail {
inline constexpr bool ValidOrder(SettingsByteOrder order) noexcept {
  return order==SettingsByteOrder::Little||order==SettingsByteOrder::Big;
}
inline uint32_t Word(std::span<const std::byte> b,size_t at,SettingsByteOrder order) noexcept {
  uint32_t value=0;
  for(unsigned i=0;i<4u;++i)
    value|=uint32_t(std::to_integer<uint8_t>(b[at+i]))<<
        (8u*(order==SettingsByteOrder::Big?3u-i:i));
  return value;
}
inline void Put(std::span<std::byte> b,size_t at,float value,SettingsByteOrder order) noexcept {
  const auto bits=std::bit_cast<uint32_t>(value);
  for(unsigned i=0;i<4u;++i)
    b[at+i]=std::byte((bits>>(8u*(order==SettingsByteOrder::Big?3u-i:i)))&255u);
}
}
// PC writer 0x4c4920 and USA writer 0x8230cd30 copy exactly 36 bytes.
// PC base 0x852088; USA base 0x82e53b3c. Both use the same offsets.
// Registered VM getters and setters establish +0 pitch, +1 yaw,
// +2 subtitles, +4 vibration, +8 vertical speed, +12 horizontal speed,
// +16 vertical dead zone and +20 horizontal dead zone.
// Both original readers restore music/SFX/dialog from +24/+28/+32.
inline std::optional<GameSettings> DecodeGameSettingsBlock(
    std::span<const std::byte> bytes,SettingsByteOrder order) noexcept {
  if(bytes.size()!=kOriginalGameSettingsSize||!settings_detail::ValidOrder(order))return {};
  for(size_t i=0;i<3u;++i)if(std::to_integer<uint8_t>(bytes[i])>1u)return {};
  if(std::to_integer<uint8_t>(bytes[4])>1u)return {};
  const auto f=[&](size_t at){return std::bit_cast<float>(settings_detail::Word(bytes,at,order));};
  const GameSettings value{bytes[0]!=std::byte{0},bytes[1]!=std::byte{0},bytes[2]!=std::byte{0},
      f(12),f(8),f(24),f(28),f(32),bytes[4]!=std::byte{0},f(20),f(16)};
  if(!ValidGameSettings(value))return {};
  return value;
}
// Update only the eleven established fields; preserve every other byte
// including platform-specific padding and flags not yet recovered.
// A rejected update has no side effects. The enclosing save codec owns
// the checksum and original save identity/length validation.
inline bool UpdateGameSettingsBlock(std::span<std::byte> bytes,SettingsByteOrder order,
    const GameSettings& value) noexcept {
  if(!ValidGameSettings(value)||!DecodeGameSettingsBlock(bytes,order))return false;
  bytes[0]=std::byte(value.invert_pitch?1u:0u);
  bytes[1]=std::byte(value.invert_yaw?1u:0u);
  bytes[2]=std::byte(value.subtitles?1u:0u);
  bytes[4]=std::byte(value.vibration?1u:0u);
  settings_detail::Put(bytes,8,value.vertical_speed,order);
  settings_detail::Put(bytes,12,value.horizontal_speed,order);
  settings_detail::Put(bytes,16,value.vertical_dead_zone,order);
  settings_detail::Put(bytes,20,value.horizontal_dead_zone,order);
  settings_detail::Put(bytes,24,value.music_gain,order);
  settings_detail::Put(bytes,28,value.sfx_gain,order);
  settings_detail::Put(bytes,32,value.dialog_gain,order);
  return true;
}
} // namespace hulk::eor
