#pragma once
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <tuple>
#include <utility>
#include <vector>

namespace hulkpc::sm3 {
// Separate serialized rig catalog. The rigid draw catalog must continue to
// reject nonzero palettes. This validates exact model bytes and ordered bone
// indices, NOT the live skeleton pointer, matrices, lifetime or shader parity.
inline constexpr size_t PreparedRigOwnerBytes=1292;
inline constexpr std::array<uint8_t,32> PreparedRigOwnerDigest{
    0x27,0x03,0x00,0x92,0xa2,0x36,0x1e,0x73,0xb6,0x80,0x14,0x7a,0x93,0x53,0xa8,0xad,
    0x82,0xc9,0x48,0x8e,0x5e,0x98,0x80,0xa6,0x0a,0xc2,0x63,0xde,0x5b,0x59,0x6f,0x16};
inline uint32_t RigOwnerWord(const uint8_t* p) noexcept {
    return uint32_t(p[0])|uint32_t(p[1])<<8|uint32_t(p[2])<<16|uint32_t(p[3])<<24;
}
struct PreparedRigOwnerModel {
    uint32_t native{},source{},count{}; size_t first{};
    std::array<uint8_t,32> sourceDigest{},nativeDigest{};
};
struct PreparedRigOwnerMesh {
    uint32_t native{},source{},group{},mesh{},surface{},nameHash{},pcKey{},pcClass{},sourceKey{},sourceClass{},effect{},vertices{},indices{},paletteCount{};
    std::array<uint16_t,32> palette{};
    auto Key() const noexcept { return std::tuple{native,group,mesh}; }
};
class PreparedRigOwnerCatalog {
    std::vector<PreparedRigOwnerModel> models_;
    std::vector<PreparedRigOwnerMesh> meshes_;
public:
    const auto& Models() const noexcept {return models_;}
    const auto& Meshes() const noexcept {return meshes_;}
    // Geometry and materials must be authenticated original source catalogs.
    // Their Find methods are the same as GeometryCatalog/AuthoredMaterialCatalog.
    template<class Geometry,class Materials,class Hash>
    bool Load(std::span<const uint8_t> bytes,const Geometry& geometry,const Materials& materials,Hash&& hash) {
        std::array<uint8_t,32> digest{};
        if(bytes.size()!=PreparedRigOwnerBytes||!hash(bytes,digest)||digest!=PreparedRigOwnerDigest||
           std::memcmp(bytes.data(),"HSM3RAO1",8)||RigOwnerWord(bytes.data()+8)!=1||
           RigOwnerWord(bytes.data()+12)!=2||RigOwnerWord(bytes.data()+16)!=9||RigOwnerWord(bytes.data()+20))return false;
        PreparedRigOwnerCatalog next;
        size_t first=0;
        for(size_t i=0;i<2;++i){
            const auto* p=bytes.data()+24+i*76;
            PreparedRigOwnerModel m{RigOwnerWord(p),RigOwnerWord(p+4),RigOwnerWord(p+8),first,{},{}};
            if(!m.native||!m.source||!m.count||m.count>9-first||
               (!next.models_.empty()&&(m.native<=next.models_.back().native||m.source==next.models_.back().source)))return false;
            std::copy_n(p+12,32,m.sourceDigest.begin());std::copy_n(p+44,32,m.nativeDigest.begin());
            if(std::all_of(m.sourceDigest.begin(),m.sourceDigest.end(),[](uint8_t v){return !v;})||
               std::all_of(m.nativeDigest.begin(),m.nativeDigest.end(),[](uint8_t v){return !v;}))return false;
            first+=m.count;next.models_.push_back(m);
        }
        if(first!=9)return false;
        size_t model=0;
        for(size_t i=0;i<9;++i){
            const auto* p=bytes.data()+24+2*76+i*56;
            const auto* pal=bytes.data()+24+2*76+9*56+i*68;
            PreparedRigOwnerMesh m{RigOwnerWord(p),RigOwnerWord(p+4),RigOwnerWord(p+8),RigOwnerWord(p+12),RigOwnerWord(p+16),RigOwnerWord(p+20),RigOwnerWord(p+24),RigOwnerWord(p+28),RigOwnerWord(p+32),RigOwnerWord(p+36),RigOwnerWord(p+40),RigOwnerWord(p+44),RigOwnerWord(p+48),RigOwnerWord(p+52),{}};
            const auto& owner=next.models_[model];
            if(m.native!=owner.native||m.source!=owner.source||!m.nameHash||!m.pcKey||!m.pcClass||!m.sourceKey||!m.sourceClass||!m.effect||
               m.group>=10000||m.mesh>=10000||m.surface>=1024||m.vertices<3||m.vertices>65535||!m.indices||m.indices>65535||m.indices%3||
               !m.paletteCount||m.paletteCount>31||RigOwnerWord(pal)!=m.paletteCount||
               (!next.meshes_.empty()&&next.meshes_.back().Key()>=m.Key()))return false;
            std::array<bool,122> seen{};
            for(size_t j=0;j<32;++j){
                const uint16_t bone=uint16_t(uint16_t(pal[4+2*j])|(uint16_t(pal[5+2*j])<<8));
                if(j<m.paletteCount){if(bone>=seen.size()||seen[bone])return false;seen[bone]=true;}
                else if(bone)return false;
                m.palette[j]=bone;
            }
            const auto* g=geometry.Find(m.source,m.group,m.mesh);const auto* s=materials.Find(m.source,m.surface);
            if(!g||!s||g->source!=owner.sourceDigest||g->surface!=m.surface||g->classId!=m.sourceClass||g->vertices!=m.vertices||g->indices!=m.indices||
               g->paletteCount!=m.paletteCount||g->palette!=m.palette||s->classId!=m.sourceClass||s->effect!=m.effect||s->key!=m.sourceKey)return false;
            next.meshes_.push_back(m);
            if(i+1==owner.first+owner.count)++model;
        }
        if(model!=next.models_.size())return false;
        *this=std::move(next);return true;
    }
    // Input stage and mesh span must come from the authenticated source stage
    // catalog. Provider must supply the actual native serialized model bytes.
    // Successful resolution is only serialized model authority; callers must
    // separately establish live rig, physical resource and render ownership.
    template<class Stage,class GeometryRecord,class Provider,class Hash>
    bool Verify(const Stage& source,std::span<const GeometryRecord> meshes,Provider&& provider,Hash&& hash,uint32_t& native) const {
        if(!source.model||meshes.empty()||meshes.size()!=source.geometryCount)return false;
        const auto it=std::find_if(models_.begin(),models_.end(),[&](const auto& m){return m.source==source.model;});
        if(it==models_.end()||it->sourceDigest!=source.sourceModel||it->count!=meshes.size())return false;
        for(size_t i=0;i<meshes.size();++i){
            const auto& g=meshes[i];const auto& m=meshes_[it->first+i];
            if(g.model!=it->source||g.source!=it->sourceDigest||g.group!=m.group||g.mesh!=m.mesh||g.surface!=m.surface||
               g.classId!=m.sourceClass||g.vertices!=m.vertices||g.indices!=m.indices||g.paletteCount!=m.paletteCount||g.palette!=m.palette)return false;
        }
        const auto raw=provider(it->native);std::array<uint8_t,32> actual{};
        if(raw.empty()||!hash(raw,actual)||actual!=it->nativeDigest)return false;
        native=it->native;return true;
    }
};
}
