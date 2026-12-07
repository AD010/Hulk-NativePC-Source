#pragma once
// Explicit native-model/source-model identity. A projected PC material is
// not the original Xbox shader. No original draw activation here.
#include "Sm3OriginalModelOwner.h"
#include "Sm3GeometryCatalog.h"
#include "Sm3AuthoredMaterialCatalog.h"
#include <algorithm>
#include <set>
#include <tuple>
namespace hulkpc::sm3 {
// Only these audited, content-addressed candidate generations are accepted.
// Retain earlier candidates; scoped402 adds 11 rigid source owners.
struct AliasOwnerGeneration {
    size_t models,meshes;
    std::array<uint8_t,32> digest;
    size_t aliases=120,aliasMeshes=535;
    constexpr size_t Bytes()const noexcept{return 24+models*76+meshes*56;}
};
inline constexpr AliasOwnerGeneration AliasOwnerGenerations[]={
    {697,2806,{0xae,0x17,0xc6,0xe4,0x27,0xa7,0x61,0x86,0x92,0x15,0x4d,0x5f,0xf0,0x1f,0xbe,0x70,0xce,0x18,0x67,0xaf,0x92,0x6b,0x19,0x56,0xd6,0x08,0x8a,0x25,0xde,0x50,0x59,0xa4}},
    {750,3043,{0x00,0xad,0x42,0x36,0x01,0x2d,0x53,0x9a,0xc3,0x4c,0x9b,0x30,0x64,0x5b,0x45,0xe8,0xb9,0xa0,0xb6,0x73,0xe9,0x1e,0x06,0x1c,0x13,0x60,0xc4,0x11,0x7a,0x70,0xea,0xb3}},
    {774,3120,{0xc5,0xdf,0x62,0x10,0x91,0x62,0xfc,0x51,0x15,0x71,0x56,0xc0,0xc3,0x53,0xba,0x8d,0x13,0xd2,0xed,0x53,0xef,0x0b,0x6d,0xeb,0x21,0xd8,0x2b,0xe8,0x8f,0xfc,0xa2,0x5c}},
    {780,3143,{0x53,0x5c,0x10,0x9a,0xd0,0xfd,0x93,0x78,0xa1,0x09,0xbe,0xcd,0xa0,0xce,0x37,0xc7,0x29,0xa8,0xc4,0x11,0xad,0xbc,0xb5,0x5c,0xfd,0xe2,0x31,0x5f,0x8a,0xea,0x50,0x95}},
    {782,3146,{0x0a,0xfc,0x38,0x8a,0x25,0xfd,0x21,0xf5,0x3c,0xfa,0x8b,0xad,0xb1,0xba,0xe3,0xe7,0x2a,0x94,0xab,0x7b,0xec,0xd4,0xfe,0x34,0x40,0x52,0xfc,0x38,0x85,0xb6,0xa2,0x02}},
    {804,3265,{0x03,0x90,0xae,0x32,0x31,0xeb,0x73,0x18,0xe7,0x11,0x10,0x96,0xa4,0x72,0x75,0x65,0xd4,0x73,0x15,0xb1,0xb2,0xb6,0xbc,0x31,0x1b,0x69,0x16,0xb6,0xfc,0x58,0xfc,0x1d}},
    {810,3280,{0xef,0xcc,0x50,0x89,0x54,0xb7,0xc9,0xa4,0xf9,0x15,0x05,0x3d,0x96,0xcc,0xf3,0xff,0x64,0xeb,0x40,0xc4,0x8e,0x29,0x9e,0x5b,0xea,0x3a,0x26,0xf3,0xc8,0x29,0x7e,0x47},126,550},
    {812,3302,{0x42,0xda,0x72,0xa7,0xbe,0x1f,0x2d,0x31,0x59,0xb2,0x65,0xcd,0x60,0xc5,0x43,0x9b,0x2b,0xc1,0x21,0x82,0x1d,0xe8,0xb7,0x1e,0x0e,0x11,0x96,0x16,0x29,0x68,0xde,0xe2},128,572},
    {814,3316,{0xb5,0x9c,0xd0,0xb3,0xe8,0x9e,0x3d,0xbc,0xf7,0xf9,0xd6,0x65,0x85,0x0f,0x1f,0x62,0xf7,0x77,0x7a,0x90,0x8d,0xb0,0xe9,0x14,0x6b,0xf3,0x5b,0x5d,0xfb,0x23,0x7c,0x2c},129,582},
    {827,3366,{0xcf,0x9d,0x48,0xe0,0x14,0xd9,0x1b,0xde,0x79,0xa8,0xe8,0x53,0x54,0x66,0xd1,0x97,0x16,0xe4,0xff,0x3d,0x73,0x48,0x6d,0x00,0xd1,0x21,0xe1,0x75,0x3e,0x02,0xeb,0x10},129,582},
    {861,3526,{0xcb,0x89,0x68,0xb3,0x76,0x06,0x5f,0x56,0x75,0xfa,0xce,0x18,0xf9,0x8c,0x64,0xc8,0x3f,0x58,0x92,0x29,0x1d,0xfd,0xf0,0x5c,0x21,0x8a,0xe6,0x91,0xc7,0x52,0x51,0x7a},143,615},
    {875,3580,{0xe3,0x35,0x5e,0x84,0x29,0xb1,0x29,0x84,0x9c,0xd9,0xd2,0xfc,0xe2,0x04,0x0c,0x80,0xdc,0xd3,0x30,0x9f,0x7c,0x52,0x11,0x5e,0xdd,0x82,0xaf,0x43,0x5d,0xf0,0xb0,0xf7},147,633},
    {877,3590,{0xe0,0x4e,0xb0,0xd2,0x6c,0x28,0xcd,0xf5,0x0e,0x14,0x37,0xe2,0xca,0xe7,0x73,0x7f,0xf3,0x5f,0x3b,0xbc,0x1e,0x35,0xeb,0x89,0xc9,0x72,0x11,0x87,0xff,0x67,0xb2,0xf4},149,643},
    {888,3674,{0x1c,0xa4,0xac,0x02,0x12,0xbe,0x79,0x1f,0x0d,0x49,0xd1,0x32,0x6c,0x1e,0x43,0x69,0x93,0x22,0xe8,0x46,0xbe,0x45,0x1a,0xbd,0xb2,0xb0,0x6e,0x97,0x11,0x1e,0xb5,0xc1},160,727}
};
inline constexpr size_t AliasOwnerBankBytes=AliasOwnerGenerations[sizeof(AliasOwnerGenerations)/sizeof(AliasOwnerGenerations[0])-1].Bytes();
static_assert(AliasOwnerBankBytes==273256);
struct AliasOwnerModel {
    uint32_t native{},source{},count{};
    std::array<uint8_t,32> sourceDigest{},nativeDigest{};
};
struct AliasOwnerMesh {
    uint32_t native{},source{},group{},mesh{},surface{},nameHash{},pcKey{},pcClass{},sourceKey{},sourceClass{},effect{},vertices{},indices{},paletteCount{};
    auto Key()const noexcept{return std::tuple{native,group,mesh};}
    bool operator==(const AliasOwnerMesh&)const noexcept=default;
};
class AliasOwnerCrosswalk {
    std::vector<AliasOwnerModel> models_;
    std::vector<AliasOwnerMesh> rows_;
public:
    const auto& Models()const noexcept{return models_;}
    const auto& Rows()const noexcept{return rows_;}
    const AliasOwnerModel* Model(uint32_t id)const noexcept{
        const auto i=std::lower_bound(models_.begin(),models_.end(),id,[](const auto& r,uint32_t k){return r.native<k;});
        return i!=models_.end()&&i->native==id?&*i:nullptr;
    }
    template<class Digest>
    bool Load(std::span<const uint8_t> bytes,const GeometryCatalog& geometry,
              const AuthoredMaterialCatalog& materials,Digest&& digest){
        std::array<uint8_t,32> hash{};
        const AliasOwnerGeneration* generation=nullptr;
        if(bytes.size()<24||bytes.size()>AliasOwnerBankBytes||!digest(bytes,hash))return false;
        for(const auto& g:AliasOwnerGenerations)
            if(bytes.size()==g.Bytes()&&hash==g.digest){generation=&g;break;}
        if(!generation||std::memcmp(bytes.data(),"HSM3AOW1",8)||
           GeoU32(bytes.data()+8)!=1||GeoU32(bytes.data()+12)!=generation->models||
           GeoU32(bytes.data()+16)!=generation->meshes||GeoU32(bytes.data()+20)!=0)return false;
        const auto modelCount=generation->models,meshCount=generation->meshes;
        AliasOwnerCrosswalk next;next.models_.reserve(modelCount);next.rows_.reserve(meshCount);
        size_t pos=24,total=0;unsigned aliases=0;
        std::set<uint32_t> sources;
        for(size_t i=0;i<modelCount;++i,pos+=76){
            const auto* p=bytes.data()+pos;AliasOwnerModel r{GeoU32(p),GeoU32(p+4),GeoU32(p+8),{}, {}};
            std::copy_n(p+12,32,r.sourceDigest.begin());std::copy_n(p+44,32,r.nativeDigest.begin());
            if(!r.native||!r.source||!r.count||r.count>meshCount-total||
               (!next.models_.empty()&&next.models_.back().native>=r.native)||!sources.insert(r.source).second)return false;
            if(r.native!=r.source){
                constexpr char hex[]="0123456789abcdef";
                std::string name="hulkpc_xbmodel_";
                for(unsigned j=8;j;--j)name.push_back(hex[(r.source>>(4*(j-1)))&15]);
                if(OriginalModelNameCrc(name)!=r.native)return false;
                ++aliases;
            }
            total+=r.count;next.models_.push_back(r);
        }
        if(total!=meshCount||aliases!=generation->aliases)return false;
        size_t model=0,seen=0;unsigned aliasMeshes=0;
        for(size_t i=0;i<meshCount;++i,pos+=56){
            const auto* p=bytes.data()+pos;
            AliasOwnerMesh r{GeoU32(p),GeoU32(p+4),GeoU32(p+8),GeoU32(p+12),GeoU32(p+16),GeoU32(p+20),GeoU32(p+24),GeoU32(p+28),GeoU32(p+32),GeoU32(p+36),GeoU32(p+40),GeoU32(p+44),GeoU32(p+48),GeoU32(p+52)};
            const auto& m=next.models_[model];
            if(r.native!=m.native||r.source!=m.source||r.group>=10000||r.mesh>=10000||r.surface>=1024||
               !r.nameHash||!r.pcKey||!r.pcClass||!r.sourceKey||!r.sourceClass||!r.effect||r.vertices<3||r.vertices>65535||
               !r.indices||r.indices>65535||r.indices%3||r.paletteCount||(!next.rows_.empty()&&next.rows_.back().Key()>=r.Key()))return false;
            const auto* g=geometry.Find(r.source,r.group,r.mesh);const auto* s=materials.Find(r.source,r.surface);
            if(!g||!s||g->source!=m.sourceDigest||g->surface!=r.surface||g->classId!=r.sourceClass||g->vertices!=r.vertices||
               g->indices!=r.indices||g->paletteCount!=r.paletteCount||s->classId!=r.sourceClass||s->effect!=r.effect||s->key!=r.sourceKey)return false;
            aliasMeshes+=r.native!=r.source;next.rows_.push_back(r);
            if(++seen==m.count){++model;seen=0;}
        }
        if(pos!=bytes.size()||model!=modelCount||seen||aliasMeshes!=generation->aliasMeshes)return false;
        *this=std::move(next);return true;
    }
    const AliasOwnerMesh* Find(const OriginalModelMeshOwner& owner,uint32_t item)const noexcept{
        if(!owner.model||!owner.mesh||!owner.surface||!item||item!=owner.materialObject)return nullptr;
        const auto key=std::tuple{owner.modelId,owner.group,owner.meshOrdinal};
        const auto i=std::lower_bound(rows_.begin(),rows_.end(),key,[](const auto& r,auto k){return r.Key()<k;});
        if(i==rows_.end()||i->Key()!=key||i->surface!=owner.surfaceOrdinal||i->nameHash!=owner.surfaceNameHash||
           i->vertices!=owner.vertices||i->indices/3!=owner.triangles)return nullptr;
        return &*i;
    }
    // The caller must retain the exact serialized record consumed by the
    // original loader (not reread a different archive entry with the same ID),
    // and protect the original model/material lifetime on the render thread.
    template<class Read,class Digest,class FactoryCheck>
    const AliasOwnerMesh* Resolve(Read& read,Digest&& digest,FactoryCheck&& check,
        const OriginalModelMeshOwner& owner,uint32_t item,uint32_t shader,std::span<const uint8_t> loaded)const{
        const auto* row=Find(owner,item);const auto* model=Model(owner.modelId);
        std::array<uint8_t,32> hash{};
        if(!row||!model||loaded.empty()||!digest(loaded,hash)||hash!=model->nativeDigest)return nullptr;
        OriginalModelReader<Read> reader(read);
        if(!reader.Verify(owner)||!check(read,item,shader,row->pcClass)||!reader.Verify(owner))return nullptr;
        return row;
    }
};
}
