#pragma once
#include "Sm3WorldTextureCatalog.h"
namespace hulkpc::sm3 {
inline constexpr uint32_t AuthoredTextureCount=5341;
inline constexpr uint32_t AuthoredTextureDirectoryBytes=16+64*AuthoredTextureCount;
inline constexpr uint64_t AuthoredTextureBankBytes=927135896;
inline constexpr wchar_t AuthoredTextureDirectorySha[]=L"1e174b26cd42dc08af39c1627efb84b5cb948346998c17e62a4dbba7577dadbb";
struct AuthoredTextureRecord {WorldTextureRecord texture;uint32_t faces{};};
inline bool AuthoredTextureLayout(const AuthoredTextureRecord& r,std::array<WorldMip,14>& out) noexcept {
    if(r.faces==1)return WorldMipLayout(r.texture,out);
    const auto& t=r.texture;
    if(r.faces!=6||t.width!=t.height||t.levels!=1||t.format!=0x35545844u||
       !t.width||t.width>8192||t.bytes<128||t.bytes>(64u<<20))return false;
    const uint32_t blocks=(t.width+3)/4;
    const uint64_t faceBytes=uint64_t(blocks)*blocks*16;
    if(128+6*faceBytes!=t.bytes)return false;
    out={};out[0]={t.width,t.height,blocks*16,blocks,128};return true;
}
inline bool ValidateAuthoredDds(const AuthoredTextureRecord& r,std::span<const uint8_t> d,
                               std::array<WorldMip,14>& mips) noexcept {
    if(r.faces==1)return ValidateWorldDds(r.texture,d,mips);
    const auto& t=r.texture;
    if(d.size()!=t.bytes||d.size()<128||std::memcmp(d.data(),"DDS ",4)||!AuthoredTextureLayout(r,mips))return false;
    auto u=[&](size_t n){return WorldU32(d.data()+n);};
    return u(4)==124&&u(12)==t.height&&u(16)==t.width&&u(24)<=1&&u(28)==1&&
           u(76)==32&&u(80)==4&&u(84)==t.format&&!u(88)&&!u(92)&&!u(96)&&!u(100)&&!u(104)&&
           u(108)==0x1008u&&u(112)==0xfe00u&&!u(116)&&!u(120);
}
class AuthoredTextureCatalog {
    std::vector<AuthoredTextureRecord> rows_;
public:
    bool Parse(std::span<const uint8_t> b,uint64_t size){
        if(size!=AuthoredTextureBankBytes||b.size()!=AuthoredTextureDirectoryBytes||
           std::memcmp(b.data(),"HSM3TEX2",8)||WorldU32(b.data()+8)!=2||WorldU32(b.data()+12)!=AuthoredTextureCount)return false;
        std::vector<AuthoredTextureRecord> rows;rows.reserve(AuthoredTextureCount);
        uint64_t end=b.size();unsigned cubes=0;
        for(size_t pos=16;pos<b.size();pos+=64){
            const auto* p=b.data()+pos;
            AuthoredTextureRecord r{{WorldU32(p),WorldU32(p+4),WorldU32(p+8),WorldU32(p+12),WorldU32(p+16),WorldU32(p+20),WorldU32(p+24),{}},WorldU32(p+28)};
            auto& t=r.texture;std::copy_n(p+32,32,t.digest.begin());
            std::array<WorldMip,14> mips{};
            if(!t.id||(!rows.empty()&&t.id<=rows.back().texture.id)||t.offset!=end||
               t.bytes>size-end||!AuthoredTextureLayout(r,mips)||
               std::all_of(t.digest.begin(),t.digest.end(),[](auto v){return v==0;}))return false;
            end+=t.bytes;cubes+=r.faces==6;rows.push_back(r);
        }
        if(end!=size||cubes!=11)return false;
        rows_=std::move(rows);return true;
    }
    const AuthoredTextureRecord* Find(uint32_t id)const noexcept {
        auto i=std::lower_bound(rows_.begin(),rows_.end(),id,[](const auto& r,uint32_t v){return r.texture.id<v;});
        return i!=rows_.end()&&i->texture.id==id?&*i:nullptr;
    }
    const auto& Rows()const noexcept{return rows_;}
};
}
