#pragma once
#include "Sm3SourceTextureSlots.h"
#include <bitset>

namespace hulkpc::sm3 {
// A resolver-supplied identity witness for one externally produced source
// slot. The caller must actually own this association; tokens alone do not
// identify a native texture and are never converted to pointers. PWL is
// the original source sign, not a D3D9 sampler state. Signed external
// sources are not supported by the current authored shader path.
template<class T> struct OwnedExternalTextureWitness {
    uint32_t group{},slot{},encoded{};
    SourceTextureReference reference{};
    T native{};
    bool pwl{};
};
// Match all external source routes, exact typed reference, native resource
// and sign in one transaction. Read must return the actual native input
// supplied for this slot, not simply echo the witness. Repeated source
// references must agree across slots. Extra witnesses are rejected.
// This verifies consistency of caller-owned evidence, not its provenance.
template<class Catalog,class Table,class T,class Signs,class Reader>
bool VerifyOwnedExternalTextures(const Catalog& catalog,const Table& table,
    uint32_t effect,uint32_t ordinal,const std::array<OwnedSourceTextureBlock,3>& blocks,
    std::span<const OwnedExternalTextureWitness<T>> witnesses,const Signs& signs,Reader&& read){
    const auto* pass=table.Find(effect,ordinal);if(!pass||witnesses.size()>20)return false;
    if(signs.signedSource[0]||signs.signedSource[1])return false;
    for(unsigned g=0;g<3;++g){
        const auto* layout=catalog.Find(effect,g);
        if(!layout||layout->slots!=pass->slots[g]||!blocks[g].Matches(*layout))return false;
    }
    for(size_t i=0;i<witnesses.size();++i){
        const auto& w=witnesses[i];
        if((w.group!=0&&w.group!=2)||!w.native||!w.reference.token||
           (w.reference.kind!=SourceTextureReferenceKind::Owner&&w.reference.kind!=SourceTextureReferenceKind::Direct))return false;
        for(size_t j=0;j<i;++j){const auto& previous=witnesses[j];
            if(w.group==previous.group&&w.slot==previous.slot)return false;
            if(w.reference==previous.reference&&(w.native!=previous.native||w.pwl!=previous.pwl))return false;
        }
    }
    std::array<uint16_t,2> occupied{},gamma{};
    std::bitset<20> used;
    for(const auto& r:table.Runs(*pass)){
        if(r.registerSet!=3)continue;
        if(r.stage<1||r.stage>2||r.group>=3||!r.count||
           r.reg>=(r.stage==1?4u:16u)||r.count>(r.stage==1?4u:16u)-r.reg||
           r.slot>=pass->slots[r.group]||r.count>pass->slots[r.group]-r.slot)return false;
        if(r.group==1)continue;
        const auto* layout=catalog.Find(effect,r.group);
        if(!layout||layout->slots!=pass->slots[r.group])return false;
        for(unsigned j=0;j<r.count;++j){
            const unsigned slot=r.slot+j,stage=r.stage-1;
            const auto bit=uint16_t(1u<<(r.reg+j));
            if(occupied[stage]&bit)return false;
            const auto* f=layout->Find(slot);SourceTextureReference reference;
            if(!f||(j==0&&f->name!=r.nameCrc)||!blocks[r.group].Reference(f->encoded,reference))return false;
            const auto it=std::find_if(witnesses.begin(),witnesses.end(),[&](const auto& w){return w.group==r.group&&w.slot==slot;});
            if(it==witnesses.end()||it->encoded!=f->encoded||it->reference!=reference)return false;
            const auto at=static_cast<size_t>(it-witnesses.begin());
            if(!used.test(at)){T actual{};if(!read(r.group,slot,actual)||actual!=it->native)return false;used.set(at);}
            if(it->pwl){if(stage==0)return false;gamma[stage]|=bit;}
            occupied[stage]|=bit;
        }
    }
    return used.count()==witnesses.size()&&occupied==signs.known&&gamma==signs.gamma;
}
// Cross-check authored and external references in the same pass after the
// archive has acquired the actual material textures. The earlier external
// verifier authenticates their exact routes and signs. This adds coherence
// across groups: the same source owner cannot resolve to another resource,
// or carry a different source sign, when it occurs in a material slot.
// Native identities are compared only, never constructed from source tokens.
template<class Catalog,class Table,class Record,class T,class Reader,class SignReader>
bool VerifyOwnedMaterialTextureCoherence(const Catalog& catalog,const Table& table,
    const Record& material,uint32_t ordinal,const std::array<OwnedSourceTextureBlock,3>& blocks,
    std::span<const OwnedExternalTextureWitness<T>> external,Reader&& read,SignReader&& sign){
    const auto* pass=table.Find(material.effect,ordinal);
    const auto* layout=catalog.Find(material.effect,1);
    if(!pass||!layout||!blocks[1].Matches(*layout)||layout->slots!=pass->slots[1]||
       material.slots!=layout->slots||external.size()>20)return false;
    struct Entry {SourceTextureReference reference;uint32_t id,sign;T native;};
    std::array<Entry,20> seen{};
    size_t used=0;
    std::bitset<512> slots;
    for(const auto& r:table.Runs(*pass))if(r.registerSet==3&&r.group==1){
        if(!r.count||r.slot>=layout->slots||r.count>layout->slots-r.slot)return false;
        for(unsigned j=0;j<r.count;++j){
            const auto slot=r.slot+j;
            if(slots.test(slot))continue;
            slots.set(slot);
            const auto* f=layout->Find(slot);
            const auto* a=material.Find(slot);
            SourceTextureReference ref;
            if(!f||!a||a->kind!=1||a->width!=1||a->encoded!=f->encoded||
               a->nameCrc!=f->name||!a->words[0]||blocks[1].AuthoredId(f->encoded)!=a->words[0]||
               !blocks[1].Reference(f->encoded,ref)||ref.kind!=SourceTextureReferenceKind::Owner||
               !ref.token||used==seen.size())return false;
            T native{};uint32_t mode=0;
            if(!read(slot,native)||!native||!sign(a->words[0],mode)||mode>2)return false;
            for(size_t i=0;i<used;++i)if(seen[i].reference==ref&&
                (seen[i].id!=a->words[0]||seen[i].sign!=mode||seen[i].native!=native))return false;
            for(const auto& w:external)if(w.reference==ref&&
                (w.native!=native||mode!=uint32_t(w.pwl)))return false;
            seen[used++]={ref,a->words[0],mode,native};
        }
    }
    return true;
}
}
