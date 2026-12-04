#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <cmath>
#include <bit>

namespace hulkpc::sm3 {
struct WorldMaterialWire {
    uint32_t classId{},effect{},materialKey{};
    std::array<uint32_t,4> textures{};
    std::array<uint32_t,5> authoredBits{};
    uint32_t authoredWords{},materialSlots{},firstTextureSlot{};
};
constexpr uint32_t WorldMaterialCrc(std::span<const uint8_t> bytes) noexcept {
    uint32_t crc=0xffffffffu;
    for(uint8_t v:bytes){
        crc^=v;
        for(unsigned j=0;j<8;++j)crc=(crc>>1)^((crc&1u)?0xedb88320u:0u);
    }
    return ~crc;
}
// Exact USA material wire: CRC32 over big-endian class + entire payload.
// Preserve authored scalar bits and texture IDs, without supplying a
// fabricated fourth color component, outline values or blend factors.
inline bool DecodeWorldMaterial(std::span<const uint8_t> wire,uint32_t key,WorldMaterialWire& out) noexcept {
    if(wire.size()!=40&&wire.size()!=52)return false;
    auto u=[&](std::size_t p){return uint32_t(wire[p])<<24|uint32_t(wire[p+1])<<16|
        uint32_t(wire[p+2])<<8|uint32_t(wire[p+3]);};
    const auto c=u(0);
    const bool metal=c==0x4d82b383u;
    if(!metal&&c!=0x2d7fc44cu)return false;
    if(wire.size()!=(metal?52u:40u)||u(4)!=(metal?5u:1u)||u(8)!=(metal?7u:6u)||
       u(12)!=4||WorldMaterialCrc(wire)!=key)return false;
    WorldMaterialWire v;
    v.classId=c;v.effect=metal?0x37363679u:0xdfd34f61u;v.materialKey=key;
    v.authoredWords=metal?5u:2u;v.materialSlots=metal?10u:9u;v.firstTextureSlot=metal?6u:5u;
    for(std::size_t i=0;i<4;++i){v.textures[i]=u(16+4*i);if(!v.textures[i])return false;}
    for(std::size_t i=0;i<v.authoredWords;++i){
        v.authoredBits[i]=u(32+4*i);
        if(!std::isfinite(std::bit_cast<float>(v.authoredBits[i])))return false;
    }
    out=v;return true;
}
// Caller obtains real device-local resources with independently verified IDs.
// The original order is diffuse, normal, lightmap, light-direction map.
// The supplied witness must match every ID, including repeated texture IDs.
template<class T> struct WorldTextureWitness {
    uint32_t id{};
    T input{};
};
template<class T>
bool BuildWorldTextureSlots(const WorldMaterialWire& material,
                            const std::array<WorldTextureWitness<T>,4>& witnesses,
                            std::array<T,10>& output) noexcept {
    const bool metal=material.classId==0x4d82b383u;
    if((!metal&&material.classId!=0x2d7fc44cu)||
       material.effect!=(metal?0x37363679u:0xdfd34f61u)||
       material.materialSlots!=(metal?10u:9u)||
       material.firstTextureSlot!=(metal?6u:5u))return false;
    std::array<T,10> candidate{};
    for(std::size_t i=0;i<4;++i){
        const auto& v=witnesses[i];
        if(!v.id||v.id!=material.textures[i]||!v.input.valid||!v.input.texture)return false;
        candidate[material.firstTextureSlot+i]=v.input;
    }
    output=candidate;
    return true;
}
} // namespace hulkpc::sm3
