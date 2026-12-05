#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
namespace hulk::eor::xdk {
// USA 82640930: r4 is EParticleShaderData2 (80 bytes). The original
// reads ERTexture pointers at +60,+64,+76,+72 and sends their +20
// wrappers to 825F6D58. Return candidates only; the existing owner cache
// must prove ERTexture vtable, archive hash, wrapper and live XDK object.
template<class Read>
std::array<uint32_t,4> ReadOriginalParticleTextureAssets(uint32_t object,Read&& read) noexcept {
  std::array<uint32_t,4> result{};
  if(!object || object>UINT32_MAX-79u)return result;
  const auto word=[&](uint32_t at,uint32_t& v){
    std::array<std::byte,4> b{};
    if(!read(at,b.data(),b.size()))return false;
    v=0;for(auto x:b)v=(v<<8)|std::to_integer<uint32_t>(x);return true;
  };
  uint32_t vt=0;
  if(!word(object,vt) || vt!=0x8206b458u)return result;
  constexpr std::array<uint32_t,4> offsets{60,64,76,72};
  for(size_t i=0;i<offsets.size();++i)
    if(!word(object+offsets[i],result[i]))return {};
  return result;
}
} // namespace hulk::eor::xdk
