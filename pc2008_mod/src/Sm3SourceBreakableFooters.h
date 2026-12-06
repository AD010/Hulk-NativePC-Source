#pragma once
#include "Sm3SourceBreakableStages.h"

namespace hulkpc::sm3 {
// Native-endian original model footers for the 812 generation17 missing
// models. These are not model objects, Havok packfiles or installable ARCs.
inline constexpr size_t SourceBreakableFooterCount=812,SourceBreakableFooterRowBytes=120;
inline constexpr size_t SourceBreakableFooterPayloadBytes=2840871;
inline constexpr size_t SourceBreakableFooterBankBytes=24+SourceBreakableFooterCount*SourceBreakableFooterRowBytes+SourceBreakableFooterPayloadBytes;
inline constexpr wchar_t SourceBreakableFooterBankSha[]=L"d40896e53b9fcc1fd97cd9633708e66e66c13426770c9d94d154f9b1d3531cd6";
inline constexpr std::array<uint8_t,32> SourceBreakableFooterDigest{0xd4,0x08,0x96,0xe5,0x3b,0x9f,0xcc,0x1f,0xd9,0x7c,0xd9,0x63,0x37,0x08,0xe6,0x6e,0x66,0xc1,0x34,0x26,0x77,0x0c,0x9d,0x94,0xd1,0x54,0xf9,0xb1,0xd3,0x53,0x1c,0xd6};
struct SourceBreakableFooterRow {
    uint32_t model{},sourceOffset{},bytes{},blocks{};
    uint64_t offset{};
    std::array<uint8_t,32> sourceModel{},sourceFooter{},nativeFooter{};
};
class SourceBreakableFooterBank {
    std::vector<uint8_t> bytes_;
    std::vector<SourceBreakableFooterRow> rows_;
public:
    template<class Hash>
    bool Load(std::vector<uint8_t> bytes,const GeometryCatalog& geometry,Hash&& hash){
        constexpr size_t payloadStart=24+SourceBreakableFooterCount*SourceBreakableFooterRowBytes;
        if(bytes.size()!=SourceBreakableFooterBankBytes||std::memcmp(bytes.data(),"HSM3BFT1",8)||
           GeoU32(bytes.data()+8)!=1||GeoU32(bytes.data()+12)!=SourceBreakableFooterCount||
           GeoU32(bytes.data()+16)!=SourceBreakableFooterPayloadBytes||GeoU32(bytes.data()+20)!=0||
           geometry.Rows().size()!=GeometryCatalogCount)return false;
        std::array<uint8_t,32> bankDigest{};
        if(!hash(std::span<const uint8_t>(bytes),bankDigest)||bankDigest!=SourceBreakableFooterDigest)return false;
        std::vector<SourceBreakableFooterRow> rows;rows.reserve(SourceBreakableFooterCount);
        size_t next=0;uint32_t blocks=0;
        for(size_t i=0;i<SourceBreakableFooterCount;++i){
            const auto* p=bytes.data()+24+i*SourceBreakableFooterRowBytes;
            SourceBreakableFooterRow r{GeoU32(p),GeoU32(p+4),GeoU32(p+8),GeoU32(p+12),
                uint64_t(GeoU32(p+16))|(uint64_t(GeoU32(p+20))<<32),{},{},{}};
            std::copy_n(p+24,32,r.sourceModel.begin());std::copy_n(p+56,32,r.sourceFooter.begin());
            std::copy_n(p+88,32,r.nativeFooter.begin());
            if(!r.model||(!rows.empty()&&r.model<=rows.back().model)||!r.sourceOffset||r.bytes<116||
               uint64_t(r.sourceOffset)+r.bytes>32u*1024u*1024u||r.blocks>128||r.offset!=next||
               r.bytes>SourceBreakableFooterPayloadBytes-next||!NonzeroSourceDigest(r.sourceModel)||
               !NonzeroSourceDigest(r.sourceFooter)||!NonzeroSourceDigest(r.nativeFooter))return false;
            const auto& geo=geometry.Rows();
            const auto first=std::lower_bound(geo.begin(),geo.end(),r.model,[](const auto& a,uint32_t key){return a.model<key;});
            const auto last=std::upper_bound(first,geo.end(),r.model,[](uint32_t key,const auto& a){return key<a.model;});
            if(first==last||!std::all_of(first,last,[&](const auto& a){return a.source==r.sourceModel&&a.sourceOffset<r.sourceOffset;}))return false;
            std::array<uint8_t,32> actual{};
            if(!hash(std::span<const uint8_t>(bytes).subspan(payloadStart+next,r.bytes),actual)||actual!=r.nativeFooter)return false;
            next+=r.bytes;blocks+=r.blocks;rows.push_back(r);
        }
        if(next!=SourceBreakableFooterPayloadBytes||blocks!=739)return false;
        rows_.swap(rows);bytes_.swap(bytes);return true;
    }
    const auto& Rows()const noexcept{return rows_;}
    // Caller must first resolve the actual loaded, canonical source QD and
    // active stage. Do not infer source collision ownership from a PC ID.
    bool Resolve(const SourceBreakableStage& stage,std::span<const uint8_t>& output)const noexcept{
        const auto it=std::lower_bound(rows_.begin(),rows_.end(),stage.model,
            [](const auto& a,uint32_t key){return a.model<key;});
        if(it==rows_.end()||it->model!=stage.model||it->sourceModel!=stage.sourceModel||!stage.geometryCount)return false;
        constexpr size_t start=24+SourceBreakableFooterCount*SourceBreakableFooterRowBytes;
        output=std::span<const uint8_t>(bytes_).subspan(start+size_t(it->offset),it->bytes);return true;
    }
};
}
