#pragma once
#include "Sm3WorldMaterialWire.h"
#include <algorithm>
#include <bitset>
#include <cstring>
#include <map>
#include <utility>
#include <vector>

namespace hulkpc::sm3 {
// Exact original serialized fields, not a live shader parameter block.
// Width denotes authored components; padded words are not live witnesses.
struct AuthoredMaterialField {
    uint32_t slot{},kind{},width{},nameCrc{},encoded{};
    std::array<uint32_t,4> words{};
};
struct AuthoredMaterialRecord {
    uint32_t model{},ordinal{},classId{},effect{},key{},slots{},header0{},header1{};
    std::vector<AuthoredMaterialField> fields;
    const AuthoredMaterialField* Find(uint32_t slot)const noexcept {
        const auto i=std::find_if(fields.begin(),fields.end(),[slot](const auto& f){return f.slot==slot;});
        return i==fields.end()?nullptr:&*i;
    }
};
inline constexpr size_t AuthoredMaterialBankBytes=3320488;
inline constexpr wchar_t AuthoredMaterialBankSha[]=L"ea924a650020c22097dd3ae6341af7052f6500a53f30245bfea770bac95b36b5";

class AuthoredMaterialCatalog {
    std::vector<AuthoredMaterialRecord> rows_;
public:
    bool Parse(std::span<const uint8_t> b) {
        auto u=[](const uint8_t* p){return uint32_t(p[0])|(uint32_t(p[1])<<8)|(uint32_t(p[2])<<16)|(uint32_t(p[3])<<24);};
        if(b.size()!=AuthoredMaterialBankBytes||std::memcmp(b.data(),"HSM3WIR2",8)||
           u(b.data()+8)!=2||u(b.data()+12)!=11622)return false;
        std::vector<AuthoredMaterialRecord> tmp;tmp.reserve(11622);
        std::map<uint32_t,uint32_t> classes;
        std::map<uint32_t,std::vector<std::array<uint32_t,5>>> schemas;
        std::map<uint32_t,uint32_t> sizes;
        size_t pos=16,fields=0,tex=0,numeric=0,extra=0,words=0;
        auto append=[](std::vector<uint8_t>& wire,uint32_t v){
            for(unsigned n=4;n;--n)wire.push_back(uint8_t(v>>(8*(n-1))));
        };
        for(unsigned i=0;i<11622;++i){
            if(b.size()-pos<40)return false;
            const auto p=b.data()+pos;pos+=40;
            AuthoredMaterialRecord r{u(p),u(p+4),u(p+8),u(p+12),u(p+16),u(p+20),u(p+24),u(p+28),{}};
            const uint32_t count=u(p+32),nt=u(p+36);
            if(!r.model||r.ordinal>=1024||!r.classId||!r.effect||r.slots>512||
               count>r.slots||nt>7||nt>count||count>(b.size()-pos)/36||
               (!tmp.empty()&&std::pair{r.model,r.ordinal}<=std::pair{tmp.back().model,tmp.back().ordinal}))return false;
            auto [ci,added]=classes.emplace(r.classId,r.effect);
            if(!added&&ci->second!=r.effect)return false;
            auto [si,newSize]=sizes.emplace(r.effect,r.slots);
            if(!newSize&&si->second!=r.slots)return false;
            std::bitset<512> occupied;
            std::vector<std::array<uint32_t,5>> schema;schema.reserve(count);
            std::vector<uint8_t> wire,tail;append(wire,r.classId);append(wire,r.header0);append(wire,r.header1);append(wire,nt);
            unsigned textures=0;
            r.fields.reserve(count);
            for(uint32_t j=0;j<count;++j,pos+=36){
                const auto q=b.data()+pos;
                AuthoredMaterialField f{u(q),u(q+4),u(q+8),u(q+12),u(q+16),{u(q+20),u(q+24),u(q+28),u(q+32)}};
                if(f.slot>=r.slots||occupied.test(f.slot)||f.slot!=(f.encoded&511)||
                   f.kind>2||f.width<1||f.width>4)return false;
                occupied.set(f.slot);
                for(unsigned n=f.width;n<4;++n)if(f.words[n])return false;
                const uint32_t type=f.encoded>>16;
                if(f.kind==0){
                    constexpr std::array<uint32_t,4> types{0x22,0x124,0x226,0x328};
                    if(type!=types[f.width-1])return false;
                    for(unsigned n=0;n<f.width;++n){
                        if(!std::isfinite(std::bit_cast<float>(f.words[n])))return false;
                        append(tail,f.words[n]);
                    }
                    ++numeric;words+=f.width;
                }else if(f.kind==1){
                    if(f.width!=1||type!=0x2a||!f.words[0])return false;
                    append(wire,f.words[0]);++textures;++tex;
                }else{
                    if(f.width!=1||(type!=0x2c&&type!=0x2e))return false;
                    append(tail,f.words[0]);++extra;
                }
                schema.push_back({f.slot,f.kind,f.width,f.nameCrc,f.encoded});
                r.fields.push_back(f);++fields;
            }
            if(textures!=nt)return false;
            wire.insert(wire.end(),tail.begin(),tail.end());
            if(WorldMaterialCrc(wire)!=r.key)return false;
            auto [mi,newSchema]=schemas.emplace(r.effect,schema);
            if(!newSchema&&mi->second!=schema)return false;
            tmp.push_back(std::move(r));
        }
        if(pos!=b.size()||classes.size()!=77||schemas.size()!=77||fields!=79322||
           tex!=42357||numeric!=36212||extra!=753||words!=53481)return false;
        rows_=std::move(tmp);return true;
    }
    const AuthoredMaterialRecord* Find(uint32_t model,uint32_t ordinal)const noexcept {
        auto key=std::pair{model,ordinal};
        auto i=std::lower_bound(rows_.begin(),rows_.end(),key,[](const auto& r,auto k){
            return std::pair{r.model,r.ordinal}<k;});
        return i!=rows_.end()&&std::pair{i->model,i->ordinal}==key?&*i:nullptr;
    }
    const auto& Rows()const noexcept{return rows_;}
};
}
