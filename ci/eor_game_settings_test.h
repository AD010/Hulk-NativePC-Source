#pragma once
#include "../native_port/src/eor_game_settings.h"
#include <array>
#include <cassert>
#include <limits>

inline void TestOriginalGameSettingsBlock() {
  using namespace hulk::eor;
  constexpr std::array<size_t,4> opaque{3,5,6,7};
  for(const auto order:{SettingsByteOrder::Little,SettingsByteOrder::Big}) {
    std::array<std::byte,kOriginalGameSettingsSize> bytes{};
    for(auto i:opaque)bytes[i]=std::byte(i*7u);
    bytes[2]=std::byte{1};bytes[4]=std::byte{1};
    settings_detail::Put(bytes,8,0.5f,order);
    settings_detail::Put(bytes,12,0.75f,order);
    settings_detail::Put(bytes,16,0.25f,order);
    settings_detail::Put(bytes,20,0.8f,order);
    settings_detail::Put(bytes,24,0.25f,order);
    settings_detail::Put(bytes,28,0.5f,order);
    settings_detail::Put(bytes,32,1.f,order);
    const auto before=bytes;
    const auto read=DecodeGameSettingsBlock(bytes,order);
    assert(read&&read->subtitles&&!read->invert_pitch&&!read->invert_yaw);
    assert(read->horizontal_speed==0.75f&&read->vertical_speed==0.5f);
    assert(read->music_gain==0.25f&&read->sfx_gain==0.5f&&read->dialog_gain==1.f);
    assert(read->vibration&&read->horizontal_dead_zone==0.8f&&read->vertical_dead_zone==0.25f);
    const GameSettings changed{true,false,false,3.f,0.01f,1.f,0.f,0.75f,false,0.01f,1.f};
    assert(UpdateGameSettingsBlock(bytes,order,changed));
    assert(DecodeGameSettingsBlock(bytes,order)==changed);
    for(auto i:opaque)assert(bytes[i]==before[i]);
    const auto after=bytes;
    auto invalid=changed;invalid.music_gain=std::numeric_limits<float>::quiet_NaN();
    assert(!UpdateGameSettingsBlock(bytes,order,invalid)&&bytes==after);
    invalid=changed;invalid.vertical_speed=0.f;
    assert(!UpdateGameSettingsBlock(bytes,order,invalid)&&bytes==after);
    invalid=changed;invalid.sfx_gain=1.01f;
    assert(!UpdateGameSettingsBlock(bytes,order,invalid)&&bytes==after);
    invalid=changed;invalid.horizontal_dead_zone=0.f;
    assert(!UpdateGameSettingsBlock(bytes,order,invalid)&&bytes==after);
    invalid=changed;invalid.vertical_dead_zone=1.01f;
    assert(!UpdateGameSettingsBlock(bytes,order,invalid)&&bytes==after);
    assert(!UpdateGameSettingsBlock(bytes,static_cast<SettingsByteOrder>(9),changed)&&bytes==after);
    assert(!DecodeGameSettingsBlock(std::span<const std::byte>(bytes).first(35),order));
    bytes[4]=std::byte{2};const auto malformed_vibration=bytes;
    assert(!UpdateGameSettingsBlock(bytes,order,changed)&&bytes==malformed_vibration);
    bytes=after;bytes[0]=std::byte{2};const auto malformed=bytes;
    assert(!UpdateGameSettingsBlock(bytes,order,changed)&&bytes==malformed);
  }
}
