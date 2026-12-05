#pragma once
#include <cstddef>
#include <cstdint>
#include <string_view>
#include "Sm3OwnerGeneration.h"

namespace hulkpc::sm3 {
struct WorldTextureGeneration {
    unsigned category{};
    uint64_t archiveBytes{};
    uint32_t footer{};
    std::wstring_view catalogSha,archiveSha;
    bool operator==(const WorldTextureGeneration&)const noexcept=default;
};
// One source of truth: the owner generation pins also authenticate texture index identity.
// A direct generation has an exact read bound; redirect has only the old maximum.
inline constexpr size_t WorldTextureIndexReadLimit(bool direct,unsigned requested) noexcept {
    OwnerGeneration g{};
    if(direct)return SelectOwnerGeneration(false,true,requested,g)?g.indexBytes:0;
    if(requested)return 0;
    size_t limit=0;
    for(unsigned c=8;c<=10;++c){
        if(!SelectOwnerGeneration(true,false,c,g))return 0;
        if(g.indexBytes>limit)limit=g.indexBytes;
    }
    return limit;
}
inline constexpr bool SelectWorldTextureGeneration(bool direct,unsigned requested,
    size_t indexBytes,std::wstring_view indexSha,WorldTextureGeneration& out)noexcept{
    const auto limit=WorldTextureIndexReadLimit(direct,requested);
    if(!limit||!indexBytes||indexBytes>limit)return false;
    unsigned c=0;OwnerGeneration g{};
    if(direct){
        if(!SelectOwnerGeneration(false,true,requested,g)||g.indexBytes!=indexBytes||g.indexSha!=indexSha)return false;
        c=requested;
    }else{
        for(unsigned candidate=8;candidate<=10;++candidate){
            if(SelectOwnerGeneration(true,false,candidate,g)&&g.indexBytes==indexBytes&&g.indexSha==indexSha){
                c=candidate;break;
            }
        }
    }
    if(!c)return false;
    if(c==8)out={c,1452233408u,0x568a78aeu,
        L"dbea2c07e56e02dccc8263d2ee38bdf1f8a3ea96d8b712515a300a0c1325daa5",
        L"74f457f1f6c4aed21ebd6b376ee503e841229d97dc5c127936dae75dc3fddb5c"};
    else out={c,1461133856u,0x57124812u,
        L"fd058d5e16f133b995bac366828e35c5d94681ff8db090f9fa9e39ca90115b3c",
        L"0527b730296e742f8a0a3fc80d9acf3238ec61c39cf3047495c50ec466c5838c"};
    return true;
}
}
