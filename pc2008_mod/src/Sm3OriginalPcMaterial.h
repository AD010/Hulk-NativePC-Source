#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <string_view>
#include <vector>
#include <utility>
#include "Sm3PcDescriptorLayout.h"

namespace hulkpc::sm3 {
// SHA256 of the serialized group-1 descriptor (28 bytes), name hashes and
// encoded slot words, in original order. All 36 retail effects, 19 schemas.
inline constexpr std::array<std::string_view,19> OriginalPcMaterialSchemas{{
    "bf6e670081e5ae0ebf772b34cc8627b3e6b74624ac7f3cfb5bd8f4419844fcab",
    "e8773eec93ec9d772969b19e5ea9e37c74429ccc9b626d65be70d35fa3dc66c0",
    "73f3be3024d4c239fd5c5ec2fb8a6819b1807f82f54b4b3bd06ec46592a1c554",
    "3b1698aa185f50b1e3c225e8d0053fd02be2a74c0e2bd5b62aca930f6a653dd4",
    "15b5d6c70d27f6673a60f0a5af8d0a9c7a0daea7ae4693fd5d398521792414a6",
    "c7799b755893699304f3a5fc44dda20924d9247a41e6a529baa708d71fd3998e",
    "6f4c903c5e0674d44b13ff53768254973543fa589c6eab8d219d5d2a4359758f",
    "57e3877379c8c10326b560f030f1e7af43843d1e4a794f926d4ab44db74a6c09",
    "609667e407f5384c8c9ffead3fee635ebc644c24c1815538153a6e87bd2a025a",
    "687cc8021741aee49a0d9ccfbf7605b6db501d6e8b35900d35416a537d9cba41",
    "c862c73f63c71ae8a53eab7e3edf84e34af4a2a8b3992c3b5eeee4f936e45267",
    "731bc7250388ff9e8c0fa6ec7a624f97399bd9b82285df076166f174be9cf108",
    "73d03449697b6de3355e2b4781a6687e3bed2893bd722cc6de78e0a7cb573cbc",
    "a9c851a8fe72a588913d14ae4b22b8454a1069ff89184c5293902b82cebc15df",
    "895c607361d12436b3c82f8e233278f594d1de2ac032fd9534670a26f9bd5ce5",
    "3b3d46a63c4c5dc386a08a2a4ce90cd177d51e01349395f37311ece0eea6e3db",
    "f7de9871557816b0ecc6cbd35ce7bdbff72b4284d688bfcc7eae567a29ba3139",
    "b258ce9bffa95e888639c77da53ee5c42f0ea788e48a34c1208395655b8a3996",
    "323c9e679fd1d09f69061716e689bc8774ab34588d83227d6202874194151aff"
}};
struct OriginalPcMaterialParameter {
    uint32_t name{},encoded{};
    unsigned Slot()const noexcept{return encoded&1023u;}
    bool operator==(const OriginalPcMaterialParameter&)const noexcept=default;
};
struct OriginalPcMaterialSnapshot {
    uint32_t effect{},wrapper{},descriptor{},block{},ordinal{};
    std::vector<OriginalPcMaterialParameter> parameters;
    std::vector<std::array<uint32_t,4>> slots;
    bool operator==(const OriginalPcMaterialSnapshot&)const noexcept=default;
};
// Original 005c6428 obtains the wrapper from the render item; 005a403a
// forwards wrapper+0 and wrapper+8 to 005a3e05. Only read the original
// material group; no interpretation of padding or COM pointer words.
// Hash returns lowercase SHA256 as a string. No source or runtime slot is
// considered an Xbox parameter merely because the ordinal is identical.
template<class Reader,class Hash>
bool ReadOriginalPcMaterial(Reader&& read,Hash&& hash,uint32_t effect,uint32_t wrapper,
                            OriginalPcMaterialSnapshot& output){
    auto at=[&](uint32_t base,uint32_t off,void* dst,size_t n){
        return base>=0x10000u&&off<=0xffffffffu-base&&n&&n-1<=0xffffffffu-base-off&&read(base+off,dst,n);
    };
    auto u16=[](const uint8_t* p){return unsigned(p[0])|(unsigned(p[1])<<8);};
    auto u32=[](const uint8_t* p){return uint32_t(p[0])|(uint32_t(p[1])<<8)|(uint32_t(p[2])<<16)|(uint32_t(p[3])<<24);};
    auto capture=[&](OriginalPcMaterialSnapshot& s){
        std::array<uint8_t,4> counts{};uint32_t descriptors=0;
        std::array<uint32_t,3> w{};
        if(!at(effect,0x240,counts.data(),4)||!counts[0]||counts[0]!=counts[1]||
           counts[0]!=counts[2]||counts[3]!=3||!at(effect,0x2c8,&s.ordinal,4)||s.ordinal>=counts[0]||
           !at(effect,0x274,&descriptors,4)||descriptors<0x10000u||descriptors>0xffffffdbu||
           !at(wrapper,0,w.data(),12)||w[0]!=descriptors+36)return false;
        std::array<uint8_t,36> d{};
        if(!at(w[0],0,d.data(),d.size())||u32(d.data())!=1)return false;
        const unsigned n=u16(d.data()+4),bytes=u16(d.data()+6);
        if(!n||n>64||!bytes||bytes%16||bytes/16>512)return false;
        std::vector<uint8_t> schema(28+8*n);
        const auto wire=PcDescriptorToWire(std::span<const uint8_t,28>(d.data(),28));
        std::memcpy(schema.data(),wire.data(),wire.size());
        if(!at(u32(d.data()+28),0,schema.data()+28,4*n)||!at(u32(d.data()+32),0,schema.data()+28+4*n,4*n))return false;
        const auto digest=hash(std::span<const uint8_t>(schema));
        bool known=false;for(auto pin:OriginalPcMaterialSchemas)if(digest==pin){known=true;break;}
        if(!known)return false;
        s.effect=effect;s.wrapper=wrapper;s.descriptor=w[0];s.block=w[2];s.parameters.reserve(n);
        for(unsigned i=0;i<n;++i){
            OriginalPcMaterialParameter p{u32(schema.data()+28+4*i),u32(schema.data()+28+4*n+4*i)};
            if(p.Slot()>=bytes/16)return false;
            for(const auto& q:s.parameters)if(q.name==p.name)return false;
            s.parameters.push_back(p);
        }
        s.slots.resize(bytes/16);
        return at(s.block,0,s.slots.data(),bytes);
    };
    OriginalPcMaterialSnapshot a,b;
    if(!capture(a)||!capture(b)||a!=b)return false;
    output=std::move(a);return true;
}
}
