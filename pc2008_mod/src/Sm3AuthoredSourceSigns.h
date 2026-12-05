#pragma once
#include "Sm3WorldGammaPlan.h"

namespace hulkpc::sm3 {
inline constexpr size_t AuthoredSignBytes=16+8*6669;
inline constexpr wchar_t AuthoredSignSha[]=L"58ae75638c9d82834f5bfd39182ada8378ad45a3409eda7754f4a044c3e668c3";
class AuthoredSourceSigns {
    std::vector<std::pair<uint32_t,WorldSourceSign>> rows_;
public:
    bool Parse(std::span<const uint8_t> b){
        auto u=[](const uint8_t* p){return uint32_t(p[0])|uint32_t(p[1])<<8|uint32_t(p[2])<<16|uint32_t(p[3])<<24;};
        if(b.size()!=AuthoredSignBytes||std::memcmp(b.data(),"HSM3SGN2",8)||
           u(b.data()+8)!=2||u(b.data()+12)!=6669)return false;
        std::vector<std::pair<uint32_t,WorldSourceSign>> rows;
        rows.reserve(6669);std::array<unsigned,3> counts{};
        for(size_t at=16;at<b.size();at+=8){
            const uint32_t id=u(b.data()+at),mode=u(b.data()+at+4);
            if(!id||mode>2||(!rows.empty()&&id<=rows.back().first))return false;
            rows.emplace_back(id,static_cast<WorldSourceSign>(mode));++counts[mode];
        }
        if(counts!=std::array<unsigned,3>{2756,3897,16})return false;
        rows_=std::move(rows);return true;
    }
    bool Sign(uint32_t id,WorldSourceSign& out)const noexcept{
        auto i=std::lower_bound(rows_.begin(),rows_.end(),id,[](const auto& row,uint32_t key){return row.first<key;});
        if(i==rows_.end()||i->first!=id)return false;
        out=i->second;return true;
    }
    bool Empty()const noexcept{return rows_.empty();}
};
}
