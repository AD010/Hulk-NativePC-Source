#pragma once
#include "Sm3PreparedBreakablePhysics.h"
#include "Sm3PcRelocatedBreakable.h"

namespace hulkpc::sm3 {
struct PreparedRelocatedStage {
    SourceBreakableStage source{};
    PreparedPhysicsRoot physicalRoot{};
    uint32_t nativeModel{},nativeHavok{};
};
// This is a read-only proof of a relocated QuickData record. Caller must
// authenticate the source catalog and geometry, actual native model records
// and physical archive payloads/rig compatibility, and protect lifetime and
// game-thread ownership. No resource loading, mutation or Draw occurs here.
// Both authorities are mandatory. Never treat an indexed ID as proof of
// actual resource content or infer skeleton equivalence from a model name.
template<class Read,class Hash,class PhysicsAuthority,class ModelAuthority>
bool ResolvePreparedRelocatedStage(Read&& read,uint32_t object,
    const PreparedBreakablePhysicsBank& bank,const SourceBreakableStageCatalog& catalog,
    const GeometryCatalog& geometry,Hash&& hash,PhysicsAuthority&& physics,ModelAuthority&& model,
    PreparedRelocatedStage& output,std::span<const GeometryCatalogRecord>& meshes){
    PcBreakableResourceWitness w{},after{};
    if(!ReadPcBreakableResourceOnce(read,object,w)||w.relative)return false;
    const auto raw=bank.Canonical(w.qd);const auto stages=bank.Stages(w.qd);const auto* record=catalog.Find(w.qd);
    PreparedPhysicsRoot root{};
    if(raw.empty()||!record||w.stage.count!=record->count||stages.size()!=record->count||
       w.stage.ordinal>=stages.size()||!bank.Root(w.qd,root)||!physics(w.qd,root,stages))return false;
    SourceBreakableStage source{};std::span<const GeometryCatalogRecord> selected;
    if(!catalog.Resolve(w.qd,w.stage.ordinal,raw,geometry,hash,source,selected))return false;
    const auto& route=stages[w.stage.ordinal];
    if(route.offset!=source.offset||route.sourceModel!=source.model||route.sourceHavok!=source.havok)return false;
    std::vector<uint8_t> prepared;
    auto authorize=[&](uint32_t qd,uint32_t ordinal,uint32_t sourceId,uint32_t& native){
        SourceBreakableStage s{};std::span<const GeometryCatalogRecord> rows;
        return catalog.Resolve(qd,ordinal,raw,geometry,hash,s,rows)&&s.model==sourceId&&
               s.offset==stages[ordinal].offset&&model(qd,ordinal,s,rows,native);
    };
    if(!bank.Compose(w.qd,authorize,prepared))return false;
    const size_t offset=72+size_t(source.offset);
    if(offset>prepared.size()||prepared.size()-offset<92)return false;
    SourceBreakableStage native=source;
    native.model=PhysicsBankWord(prepared.data()+offset+44);native.havok=route.targetHavok;
    if(!MatchesPcSourceStageFields(w.stage,w.stage.ordinal,native)||
       w.stage.field18!=PhysicsBankWord(prepared.data()+offset+0x18)||
       w.stage.field1c!=PhysicsBankWord(prepared.data()+offset+0x1c))return false;
    PcRelocatedBreakableImage image;
    if(!BuildPcRelocatedBreakableImage(prepared,w.stage.data,image)||
       uint64_t(w.stage.data)+source.offset!=w.stage.record||
       !MatchPcRelocatedBreakableImage(read,w,image)||
       !ReadPcBreakableResourceOnce(read,object,after)||after!=w||
       !MatchPcRelocatedBreakableImage(read,after,image))return false;
    output={source,root,native.model,native.havok};meshes=selected;return true;
}
}
