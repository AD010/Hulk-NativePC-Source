#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>
#include <utility>

namespace hulkpc::sm3 {
// Retail HULK.EXE: 005a3e05 selects (pass*groupCount+group)*12
// from effect+28c (VS) and +298 (PS). The shared four-byte run
// array at +280 contains {slot:u16, (count<<9)|register:u16}.
// The three consecutive lists are floats, textures, booleans. The
// fourth descriptor count byte is not consumed by this function.
struct OriginalPcRoute {
    uint32_t stage{},kind{},group{},slot{},reg{},count{};
    bool operator==(const OriginalPcRoute&)const noexcept=default;
};
struct OriginalPcRoutes {
    uint32_t effect{},ordinal{},passes{};
    std::vector<OriginalPcRoute> rows;
    bool operator==(const OriginalPcRoutes&)const noexcept=default;
};
// Caller authenticates the fixed original executable and active effect.
// Read-only, double snapshot; no interpretation of the actual slot values.
template<class Reader>
bool ReadOriginalPcRoutes(Reader&& read,uint32_t effect,OriginalPcRoutes& out){
    auto at=[&](uint32_t base,uint64_t off,void* dst,size_t bytes){
        return base>=0x10000u&&bytes&&off<=0xffffffffu-base&&
            bytes-1<=0xffffffffu-base-off&&read(base+static_cast<uint32_t>(off),dst,bytes);
    };
    auto u16=[](const uint8_t* p){return unsigned(p[0])|(unsigned(p[1])<<8);};
    auto u32=[](const uint8_t* p){return uint32_t(p[0])|(uint32_t(p[1])<<8)|(uint32_t(p[2])<<16)|(uint32_t(p[3])<<24);};
    auto snapshot=[&](OriginalPcRoutes& v){
        std::array<uint8_t,14> header{};uint32_t ordinal=0;
        if(!at(effect,0x240,header.data(),header.size())||!at(effect,0x2c8,&ordinal,4)||
           !header[0]||header[3]!=3||ordinal>=header[0])return false;
        std::array<uint32_t,3> groups{},runs{},vs{},ps{};
        if(!at(effect,0x274,groups.data(),12)||!at(effect,0x280,runs.data(),12)||
           !at(effect,0x28c,vs.data(),12)||!at(effect,0x298,ps.data(),12))return false;
        auto vectorOk=[](const auto& a,unsigned n){return a[1]==n&&a[1]<=a[2]&&(!n||a[0]>=0x10000u);};
        if(!vectorOk(groups,3)||!vectorOk(runs,u16(header.data()+12))||
           !vectorOk(vs,u16(header.data()+8))||!vectorOk(ps,u16(header.data()+10)))return false;
        if(vs[1]!=unsigned(header[0])*3||ps[1]!=unsigned(header[0])*3)return false;
        v.effect=effect;v.ordinal=ordinal;v.passes=header[0];
        for(unsigned group=0;group<3;++group){
            std::array<uint8_t,8> desc{};
            if(!at(groups[0],group*36,desc.data(),desc.size())||u32(desc.data())!=group)return false;
            const unsigned bytes=u16(desc.data()+6);
            if(bytes%16)return false;
            const unsigned slots=bytes/16;
            for(unsigned stage=1;stage<=2;++stage){
                const auto& table=stage==1?vs:ps;
                std::array<uint8_t,12> route{};
                if(!at(table[0],(ordinal*3+group)*12,route.data(),route.size()))return false;
                unsigned first=u32(route.data());
                const unsigned total=unsigned(route[8])+route[9]+route[10];
                if(!total)continue;
                if(first>runs[1]||total>runs[1]-first)return false;
                for(unsigned kind=0;kind<3;++kind){
                    const unsigned limit=kind==0?(stage==1?256:224):kind==1?(stage==1?4:16):16;
                    for(unsigned i=0;i<route[8+kind];++i,++first){
                        std::array<uint8_t,4> r{};
                        if(!at(runs[0],uint64_t(first)*4,r.data(),4))return false;
                        const unsigned slot=u16(r.data()),packed=u16(r.data()+2),reg=packed&511,count=packed>>9;
                        if(!count||slot>=slots||count>slots-slot||reg>=limit||count>limit-reg)return false;
                        v.rows.push_back({stage,kind,group,slot,reg,count});
                    }
                }
            }
        }
        return true;
    };
    OriginalPcRoutes a,b;
    if(!snapshot(a)||!snapshot(b)||a!=b)return false;
    out=std::move(a);return true;
}
}
