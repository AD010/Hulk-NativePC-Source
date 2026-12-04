#pragma once
#include "Sm3WorldTextureCatalog.h"

namespace hulkpc::sm3 {
inline constexpr uint32_t WorldHdCount=53;
inline constexpr uint32_t WorldHdDirectoryBytes=16+60*WorldHdCount;
inline constexpr uint64_t WorldHdArchiveBytes=36293476;
class WorldHdOverrides {
    std::vector<WorldTextureRecord> rows_;
public:
    // The caller authenticates the exact directory and file length; each
    // payload is separately authenticated before resource creation.
    bool Parse(std::span<const uint8_t> b,const WorldTextureCatalog& base){
        if(b.size()!=WorldHdDirectoryBytes||std::memcmp(b.data(),"HSM3HDX1",8)||
           WorldU32(b.data()+8)!=1||WorldU32(b.data()+12)!=WorldHdCount)return false;
        std::vector<WorldTextureRecord> rows;rows.reserve(WorldHdCount);
        uint64_t next=b.size();
        for(size_t at=16;at<b.size();at+=60){
            const auto* p=b.data()+at;
            WorldTextureRecord r{WorldU32(p),WorldU32(p+4),WorldU32(p+8),
                WorldU32(p+12),WorldU32(p+16),WorldU32(p+20),WorldU32(p+24),{}};
            std::copy_n(p+28,32,r.digest.begin());
            const auto* old=base.Find(r.id);
            std::array<WorldMip,14> layout{};
            if(!old||(!rows.empty()&&r.id<=rows.back().id)||r.offset!=next||
               r.width<old->width||r.height<old->height||r.digest==old->digest||
               std::all_of(r.digest.begin(),r.digest.end(),[](auto v){return v==0;})||
               !WorldMipLayout(r,layout))return false;
            next+=r.bytes;
            if(next>WorldHdArchiveBytes)return false;
            rows.push_back(r);
        }
        if(rows.size()!=WorldHdCount||next!=WorldHdArchiveBytes)return false;
        rows_=std::move(rows);return true;
    }
    const WorldTextureRecord* Find(uint32_t id)const noexcept{
        const auto it=std::lower_bound(rows_.begin(),rows_.end(),id,[](const auto& r,uint32_t k){return r.id<k;});
        return it!=rows_.end()&&it->id==id?&*it:nullptr;
    }
    const WorldTextureRecord* Effective(const WorldTextureCatalog& base,uint32_t id)const noexcept{
        if(const auto* r=Find(id))return r;
        return base.Find(id);
    }
    const auto& Rows()const noexcept{return rows_;}
};
}
