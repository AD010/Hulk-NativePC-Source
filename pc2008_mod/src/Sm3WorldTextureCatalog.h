#pragma once
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <vector>
#include <utility>
namespace hulkpc::sm3 {
struct WorldTextureRecord {
    uint32_t id{}, offset{}, bytes{}, format{}, width{}, height{}, levels{};
    std::array<uint8_t,32> digest{};
};
inline constexpr uint32_t WorldTextureCount=1328;
inline constexpr uint64_t WorldTextureArchiveBytes=1452233408;
inline constexpr uint64_t WorldTextureArchiveBytes9=1461133856;
inline constexpr uint32_t WorldTextureCatalogBytes=56+60*WorldTextureCount;
inline uint32_t WorldU32(const uint8_t* p) noexcept {
    return uint32_t(p[0])|uint32_t(p[1])<<8|uint32_t(p[2])<<16|uint32_t(p[3])<<24;
}
struct WorldMip { uint32_t width{},height{},rowBytes{},rows{}; size_t offset{}; };
inline bool WorldMipLayout(const WorldTextureRecord& r,std::array<WorldMip,14>& out) noexcept {
    if(!r.width||!r.height||r.width>8192||r.height>8192||!r.levels||r.levels>out.size()||
       r.bytes<128||r.bytes>(64u<<20))return false;
    unsigned block=0,bpp=0;
    switch(r.format){
        case 0x31545844u:block=8;break;
        case 0x35545844u:block=16;break;
        case 113:bpp=8;break;
        case 21:bpp=4;break;
        default:return false;
    }
    std::array<WorldMip,14> candidate{};
    uint32_t w=r.width,h=r.height;size_t at=128;
    for(unsigned i=0;i<r.levels;++i){
        uint32_t rb=block?((w+3)/4)*block:w*bpp, nr=block?(h+3)/4:h;
        const uint64_t n=uint64_t(rb)*nr;
        if(n>r.bytes-at)return false;
        candidate[i]={w,h,rb,nr,at};at+=size_t(n);
        if(w==1&&h==1&&i+1<r.levels)return false;
        w=std::max(1u,w/2);h=std::max(1u,h/2);
    }
    if(at!=r.bytes)return false;
    out=candidate;return true;
}
inline bool ValidateWorldDds(const WorldTextureRecord& r,std::span<const uint8_t> d,
                             std::array<WorldMip,14>& mips) noexcept {
    if(d.size()!=r.bytes||d.size()<128||std::memcmp(d.data(),"DDS ",4))return false;
    auto u=[&](size_t n){return WorldU32(d.data()+n);};
    if(u(4)!=124||u(76)!=32||u(12)!=r.height||u(16)!=r.width||
       std::max(1u,u(28))!=r.levels||u(24)>1||u(112)!=0)return false;
    if(r.format==21){
        if(u(80)!=65||u(84)||u(88)!=32||u(92)!=0xff0000u||u(96)!=0xff00u||
           u(100)!=0xffu||u(104)!=0xff000000u)return false;
    }else if(u(80)!=4||u(84)!=r.format||u(88)||u(92)||u(96)||u(100)||u(104))return false;
    return WorldMipLayout(r,mips);
}
inline bool CopyWorldMip(std::span<const uint8_t> d,const WorldMip& m,void* dst,int pitch) noexcept {
    if(!dst||pitch<=0||uint32_t(pitch)<m.rowBytes||!m.rows||!m.rowBytes||
       m.offset>d.size()||uint64_t(m.rows)*m.rowBytes>d.size()-m.offset||
       uint64_t(m.rows-1)*uint32_t(pitch)+m.rowBytes>SIZE_MAX)return false;
    auto* p=static_cast<uint8_t*>(dst);
    for(unsigned i=0;i<m.rows;++i)
        std::memcpy(p+size_t(i)*uint32_t(pitch),d.data()+m.offset+size_t(i)*m.rowBytes,m.rowBytes);
    return true;
}
// Verify the source payload rather than row padding in a native locked mip.
inline bool EqualWorldMip(std::span<const uint8_t> d,const WorldMip& m,const void* src,int pitch) noexcept {
    if(!src||pitch<=0||uint32_t(pitch)<m.rowBytes||!m.rows||!m.rowBytes||
       m.offset>d.size()||uint64_t(m.rows)*m.rowBytes>d.size()-m.offset||
       uint64_t(m.rows-1)*uint32_t(pitch)+m.rowBytes>SIZE_MAX)return false;
    const auto* p=static_cast<const uint8_t*>(src);
    for(unsigned i=0;i<m.rows;++i)
        if(std::memcmp(p+size_t(i)*uint32_t(pitch),d.data()+m.offset+size_t(i)*m.rowBytes,m.rowBytes))return false;
    return true;
}
class WorldTextureCatalog {
    std::vector<WorldTextureRecord> rows_;
    std::array<uint8_t,32> archiveDigest_{};
public:
    bool Parse(std::span<const uint8_t> b,uint64_t expectedArchiveBytes=WorldTextureArchiveBytes) {
        if(expectedArchiveBytes!=WorldTextureArchiveBytes&&expectedArchiveBytes!=WorldTextureArchiveBytes9)return false;
        if(b.size()!=WorldTextureCatalogBytes||std::memcmp(b.data(),"HSM3TEX1",8)||
           WorldU32(b.data()+8)!=1||WorldU32(b.data()+12)!=WorldTextureCount||
           (uint64_t(WorldU32(b.data()+20))<<32|WorldU32(b.data()+16))!=expectedArchiveBytes)return false;
        std::vector<WorldTextureRecord> rows;rows.reserve(WorldTextureCount);
        for(size_t at=56;at<b.size();at+=60){
            const auto* p=b.data()+at;
            WorldTextureRecord r{WorldU32(p),WorldU32(p+4),WorldU32(p+8),
                WorldU32(p+12),WorldU32(p+16),WorldU32(p+20),WorldU32(p+24),{}};
            std::copy_n(p+28,32,r.digest.begin());
            std::array<WorldMip,14> layout{};
            if(!r.id||(!rows.empty()&&r.id<=rows.back().id)||r.offset<4||
               uint64_t(r.offset)+r.bytes>expectedArchiveBytes||!WorldMipLayout(r,layout)||
               std::all_of(r.digest.begin(),r.digest.end(),[](auto x){return x==0;}))return false;
            rows.push_back(r);
        }
        std::vector<const WorldTextureRecord*> order;order.reserve(rows.size());
        for(const auto& r:rows)order.push_back(&r);
        std::sort(order.begin(),order.end(),[](auto a,auto b){return a->offset<b->offset;});
        uint64_t end=4;
        for(auto r:order){if(r->offset<end)return false;end=uint64_t(r->offset)+r->bytes;}
        std::copy_n(b.data()+24,32,archiveDigest_.begin());
        rows_=std::move(rows);return true;
    }
    const WorldTextureRecord* Find(uint32_t id)const noexcept {
        const auto it=std::lower_bound(rows_.begin(),rows_.end(),id,[](const auto& r,uint32_t k){return r.id<k;});
        return it!=rows_.end()&&it->id==id?&*it:nullptr;
    }
    const auto& Rows()const noexcept{return rows_;}
    const auto& ArchiveDigest()const noexcept{return archiveDigest_;}
};
}
