#pragma once
#include "Sm3PcBreakableStageWitness.h"

namespace hulkpc::sm3 {
// PC manager 583C94 stores the lookup owner and key at resource +8/+12
// (583DC3, 583DCB). 426B47 passes the original QuickData manager to
// 583DFD. The serialized QD name is not an identity: it can be truncated.
inline constexpr uint32_t PcBreakableQdManager=0x008776d0;
inline constexpr size_t SourceBreakableCanonicalBytes=505220;
inline constexpr wchar_t SourceBreakableCanonicalSha[]=L"9a82e669a4735bc5b7696d05e592c8b888b3f8b1ac2ebeb80f564b7c53fa8015";

struct PcBreakableResourceWitness {
    PcBreakableStageWitness stage;
    uint32_t qd{},relative{};
    bool operator==(const PcBreakableResourceWitness&)const=default;
};
template<class Read>
bool ReadPcBreakableResourceOnce(Read& read,uint32_t object,PcBreakableResourceWitness& output){
    PcBreakableResourceWitness w{};
    uint32_t manager=0;
    if(!ReadPcBreakableStageOnce(read,object,w.stage)||
       !ReadPcBreakableWord(read,w.stage.resource,8,manager)||manager!=PcBreakableQdManager||
       !ReadPcBreakableWord(read,w.stage.resource,12,w.qd)||!w.qd||
       !ReadPcBreakableWord(read,object,0x118,w.relative))return false;
    output=w;return true;
}
// Lifetime protection and game-thread ownership remain the caller's contract.
template<class Read>
bool ObservePcBreakableResource(Read&& read,uint32_t object,PcBreakableResourceWitness& output){
    PcBreakableResourceWitness a{},b{};
    if(!ReadPcBreakableResourceOnce(read,object,a)||
       !ReadPcBreakableResourceOnce(read,object,b)||a!=b)return false;
    output=a;return true;
}

// Own the authenticated original pre-relocation records, not game pointers.
// The concatenated bank is NOT proof that a record is loaded in the game.
class SourceBreakableRecordBank {
    std::vector<uint8_t> bytes_;
    struct Entry {uint32_t qd;size_t offset,bytes;};
    std::vector<Entry> entries_;
public:
    template<class Hash>
    bool Load(std::vector<uint8_t> bytes,const SourceBreakableStageCatalog& catalog,
              const GeometryCatalog& geometry,Hash&& hash){
        if(bytes.size()!=SourceBreakableCanonicalBytes||
           catalog.Records().size()!=SourceBreakableRecordCount)return false;
        std::vector<Entry> entries;entries.reserve(SourceBreakableRecordCount);
        size_t offset=0;
        for(const auto& r:catalog.Records()){
            if(r.bytes>bytes.size()-offset)return false;
            const auto raw=std::span<const uint8_t>(bytes).subspan(offset,r.bytes);
            SourceBreakableStage stage{};std::span<const GeometryCatalogRecord> meshes;
            // Resolve authenticates the whole QD and every serialized stage.
            if(!catalog.Resolve(r.qd,0,raw,geometry,hash,stage,meshes))return false;
            entries.push_back({r.qd,offset,r.bytes});offset+=r.bytes;
        }
        if(offset!=bytes.size())return false;
        entries_.swap(entries);bytes_.swap(bytes);return true;
    }
    std::span<const uint8_t> Find(uint32_t qd)const noexcept{
        const auto it=std::lower_bound(entries_.begin(),entries_.end(),qd,
            [](const Entry& e,uint32_t key){return e.qd<key;});
        if(it==entries_.end()||it->qd!=qd)return {};
        return std::span<const uint8_t>(bytes_).subspan(it->offset,it->bytes);
    }
};

// loadedBytes must be captured from the original loader before relocation,
// not obtained from the canonical source bank. loadedResource and loadedQd
// plus loadedRelative must identify that same allocation, root offset and lifetime. The resource owner
// witness alone does not prove content, especially for legacy PC QD aliases.
template<class Hash>
bool ResolveObservedPcSourceStage(const PcBreakableResourceWitness& w,
    uint32_t loadedResource,uint32_t loadedQd,uint32_t loadedRelative,std::span<const uint8_t> loadedBytes,
    const SourceBreakableRecordBank& originals,const SourceBreakableStageCatalog& catalog,
    const GeometryCatalog& geometry,Hash&& hash,SourceBreakableStage& output,
    std::span<const GeometryCatalogRecord>& meshes){
    if(!w.stage.object||!w.stage.resource||w.stage.resource!=loadedResource||
       !w.qd||w.qd!=loadedQd||w.relative!=loadedRelative)return false;
    const auto* r=catalog.Find(w.qd);
    const auto expected=originals.Find(w.qd);
    if(!r||w.stage.count!=r->count||expected.empty()||loadedBytes.size()!=expected.size()||
       !std::equal(expected.begin(),expected.end(),loadedBytes.begin()))return false;
    SourceBreakableStage stage{};std::span<const GeometryCatalogRecord> selected;
    if(!catalog.Resolve(w.qd,w.stage.ordinal,loadedBytes,geometry,hash,stage,selected)||
       !MatchesPcSourceStageFields(w.stage,w.stage.ordinal,stage))return false;
    const size_t offset=72+size_t(stage.offset);
    if(offset>loadedBytes.size()||loadedBytes.size()-offset<92||
       GeoU32(loadedBytes.data()+offset+0x18)!=w.stage.field18||
       GeoU32(loadedBytes.data()+offset+0x1c)!=w.stage.field1c)return false;
    output=stage;meshes=selected;return true;
}
}
