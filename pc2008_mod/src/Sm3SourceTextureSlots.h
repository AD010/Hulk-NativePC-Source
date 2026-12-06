#pragma once
#include "Sm3SourceSamplerCatalog.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace hulkpc::sm3 {
inline constexpr size_t SourceTextureGroupCount=699,SourceTextureFieldCount=3976;
inline constexpr size_t SourceTextureSlotBankBytes=20+20*SourceTextureGroupCount+12*SourceTextureFieldCount;
inline constexpr wchar_t SourceTextureSlotBankSha[]=L"5ea8691580e4530d8cf833408fe3d974a669caa043a24935a3593c9f320b01ac";
inline constexpr bool IsSourceTextureType(unsigned group,uint32_t encoded)noexcept{
    const auto type=encoded>>16;
    return group==0?type==0x100a:group==1?(type==0x2a||type==0x102a):group==2&&type==0x4a;
}
struct SourceTextureField {
    uint32_t slot{},encoded{},name{};
    bool operator==(const SourceTextureField&)const noexcept=default;
};
struct SourceTextureLayout {
    uint32_t effect{},group{},slots{};
    std::vector<SourceTextureField> fields;
    bool operator==(const SourceTextureLayout&)const noexcept=default;
    const SourceTextureField* Find(unsigned slot)const noexcept{
        const auto i=std::lower_bound(fields.begin(),fields.end(),slot,[](const auto& f,unsigned s){return f.slot<s;});
        return i!=fields.end()&&i->slot==slot?&*i:nullptr;
    }
    bool Valid()const noexcept{
        if(!effect||group>=3||slots>512||fields.size()>slots)return false;
        unsigned previous=0;bool first=true;
        for(const auto& f:fields){
            if(f.slot>=slots||f.slot!=(f.encoded&1023u)||!IsSourceTextureType(group,f.encoded)||
               (!first&&f.slot<=previous))return false;
            first=false;previous=f.slot;
        }
        return true;
    }
};
class SourceTextureSlotCatalog {
    std::vector<SourceTextureLayout> layouts_;
    static uint32_t U(const uint8_t* p)noexcept{return uint32_t(p[0])|uint32_t(p[1])<<8|uint32_t(p[2])<<16|uint32_t(p[3])<<24;}
    static auto Key(const SourceTextureLayout& l)noexcept{return std::pair{l.effect,l.group};}
public:
    const SourceTextureLayout* Find(uint32_t effect,unsigned group)const noexcept{
        const auto key=std::pair{effect,group};
        const auto i=std::lower_bound(layouts_.begin(),layouts_.end(),key,[](const auto& r,const auto& k){return Key(r)<k;});
        return i!=layouts_.end()&&Key(*i)==key?&*i:nullptr;
    }
    const auto& Layouts()const noexcept{return layouts_;}
    // Validate against the independently authenticated MAT1 routes, including
    // their first parameter name and all slots of multi-register runs.
    template<class Table> bool Parse(std::span<const uint8_t> b,const Table& table){
        if(b.size()!=SourceTextureSlotBankBytes||std::memcmp(b.data(),"HSM3TSL1",8)||
           U(b.data()+8)!=1||U(b.data()+12)!=SourceTextureGroupCount||
           U(b.data()+16)!=SourceTextureFieldCount||table.PassCount()!=SourceSamplerPassCount)return false;
        SourceTextureSlotCatalog next;next.layouts_.reserve(SourceTextureGroupCount);
        unsigned first=0;std::array<unsigned,3> types{};unsigned dynamicMaterial=0;
        for(unsigned n=0;n<SourceTextureGroupCount;++n){
            const auto* p=b.data()+20+20*n;
            SourceTextureLayout l{U(p),U(p+4),U(p+8),{}};
            const unsigned count=U(p+16);
            if(l.group!=n%3||U(p+12)!=first||count>SourceTextureFieldCount-first||
               (!next.layouts_.empty()&&Key(l)<=Key(next.layouts_.back()))||
               (l.group&&l.effect!=next.layouts_.back().effect))return false;
            for(unsigned j=0;j<count;++j){
                const auto* f=b.data()+20+20*SourceTextureGroupCount+12*(first+j);
                l.fields.push_back({U(f),U(f+4),U(f+8)});
            }
            if(!l.Valid())return false;
            types[l.group]+=count;
            if(l.group==1)for(const auto& f:l.fields)dynamicMaterial+=(f.encoded>>16)==0x102a;
            first+=count;next.layouts_.push_back(std::move(l));
        }
        if(first!=SourceTextureFieldCount||types!=std::array<unsigned,3>{3029,714,233}||dynamicMaterial!=18)return false;
        unsigned passes=0,routes=0;
        for(size_t i=0;i<next.layouts_.size();i+=3){
            const auto effect=next.layouts_[i].effect;
            unsigned ordinal=0;
            for(;ordinal<256;++ordinal){
                const auto* p=table.Find(effect,ordinal);if(!p)break;
                for(unsigned g=0;g<3;++g)if(p->slots[g]!=next.layouts_[i+g].slots)return false;
                for(const auto& r:table.Runs(*p))if(r.registerSet==3){
                    if(r.stage<1||r.stage>2||r.group>=3||!r.count||
                       r.slot>=p->slots[r.group]||r.count>p->slots[r.group]-r.slot)return false;
                    for(unsigned j=0;j<r.count;++j){
                        const auto* field=next.layouts_[i+r.group].Find(r.slot+j);
                        if(!field||(j==0&&field->name!=r.nameCrc))return false;
                        ++routes;
                    }
                }
                ++passes;
            }
            if(ordinal==256)return false;
        }
        if(passes!=SourceSamplerPassCount||routes!=4420)return false;
        *this=std::move(next);return true;
    }
};
// Original 825f6d38: store owner at +0, zero direct at +4.
// Original 825f6d58: zero owner, store direct at +4.
// Original 825f6d20: store preset|0x80000000 at +8.
// The fourth word is untouched by all three setters. The tokens are
// SOURCE-side opaque identifiers, not dereferenceable PC/COM pointers.
// The original consumer resolves owner+14h; this state never dereferences it.
struct SourceTextureSlotWords {
    uint32_t owner{},direct{},preset{},opaque{};
    bool operator==(const SourceTextureSlotWords&)const noexcept=default;
};
enum class SourceTextureReferenceKind:uint8_t {None,Owner,Direct};
struct SourceTextureReference {
    SourceTextureReferenceKind kind{};
    uint32_t token{};
    bool operator==(const SourceTextureReference&)const noexcept=default;
};
class OwnedSourceTextureBlock {
    SourceTextureLayout layout_;
    std::vector<SourceTextureSlotWords> words_;
    std::vector<uint32_t> presets_,authoredIds_;
    std::vector<uint8_t> known_;
    SourceTextureSlotWords* Writable(uint32_t encoded)noexcept{
        const auto slot=encoded&1023u;
        const auto* f=layout_.Find(slot);
        return f&&f->encoded==encoded&&slot<words_.size()&&known_[slot]?&words_[slot]:nullptr;
    }
public:
    // This creates a NEW source-owned block, following the source allocator
    // 825f81a0/82738ba0 zero-fill. It is not a capture of an existing PC Draw.
    bool InitializeZeroed(const SourceTextureLayout& layout){
        if(!layout.Valid())return false;
        OwnedSourceTextureBlock next;next.layout_=layout;
        next.words_.resize(layout.slots);next.presets_.resize(layout.slots);next.authoredIds_.resize(layout.slots);next.known_.resize(layout.slots);
        for(const auto& f:layout.fields)next.known_[f.slot]=1;
        *this=std::move(next);return true;
    }
    bool Matches(const SourceTextureLayout& layout)const noexcept{return layout_==layout&&words_.size()==layout.slots;}
    const SourceTextureSlotWords* Get(uint32_t encoded)const noexcept{
        const auto slot=encoded&1023u;
        const auto* f=layout_.Find(slot);
        return f&&f->encoded==encoded&&slot<words_.size()&&known_[slot]?&words_[slot]:nullptr;
    }
    bool SetOwner(uint32_t encoded,uint32_t token)noexcept{
        auto* s=Writable(encoded);if(!s)return false;
        s->owner=token;s->direct=0;authoredIds_[encoded&1023u]=0;return true;
    }
    bool SetDirect(uint32_t encoded,uint32_t token)noexcept{
        auto* s=Writable(encoded);if(!s)return false;
        s->owner=0;s->direct=token;authoredIds_[encoded&1023u]=0;return true;
    }
    // Explicit caller-owned resolver result, never a resource ID cast to a pointer.
    // Other binding writes revoke the authored identity.
    bool SetResolvedAuthoredOwner(uint32_t encoded,uint32_t id,uint32_t token)noexcept{
        if(layout_.group!=1||(encoded>>16)!=0x2a||!id||!token||!Get(encoded))return false;
        const auto slot=encoded&1023u;
        // A single owner reference cannot denote two different serialized
        // resource IDs within this source-owned block. Check before writing.
        for(size_t i=0;i<words_.size();++i)
            if(i!=slot&&authoredIds_[i]&&words_[i].owner==token&&authoredIds_[i]!=id)return false;
        if(!SetOwner(encoded,token))return false;
        authoredIds_[slot]=id;return true;
    }
    uint32_t AuthoredId(uint32_t encoded)const noexcept{
        const auto* s=Get(encoded);
        return s&&s->owner&&!s->direct?authoredIds_[encoded&1023u]:0;
    }
    bool SetPreset(uint32_t encoded,unsigned preset)noexcept{
        auto* s=Writable(encoded);if(!s||preset>=SourceSamplerPresets.size())return false;
        s->preset=0x80000000u|preset;presets_[encoded&1023u]=s->preset;return true;
    }
    bool Reference(uint32_t encoded,SourceTextureReference& out)const noexcept{
        const auto* s=Get(encoded);if(!s)return false;
        out=s->owner?SourceTextureReference{SourceTextureReferenceKind::Owner,s->owner}:
            s->direct?SourceTextureReference{SourceTextureReferenceKind::Direct,s->direct}:SourceTextureReference{};
        return true;
    }
    SourceSamplerOverrideBlock Overrides()const noexcept{return {presets_,known_};}
};
// The caller owns the three source blocks. A layout match only authenticates
// their type/identity; it does not prove their values correspond to a live
// original PC render item. No default data is generated for missing blocks.
inline bool OwnedSourceSamplerBlocks(const SourceTextureSlotCatalog& catalog,uint32_t effect,
    const std::array<OwnedSourceTextureBlock,3>& blocks,
    std::array<SourceSamplerOverrideBlock,3>& out)noexcept{
    std::array<SourceSamplerOverrideBlock,3> next;
    for(unsigned g=0;g<3;++g){
        const auto* layout=catalog.Find(effect,g);
        if(!layout||!blocks[g].Matches(*layout))return false;
        next[g]=blocks[g].Overrides();
    }
    out=next;return true;
}
// Restore serialized source material texture owners into a NEW block.
// The caller resolves each original resource ID to an opaque source owner
// token. Failed resolution or a mismatched descriptor is transactional.
// A token is never treated as the ID itself or converted to an IUnknown*.
template<class Record,class Resolve>
bool InitializeOwnedAuthoredTextureBlock(const SourceTextureLayout& layout,const Record& material,
    Resolve&& resolve,OwnedSourceTextureBlock& out){
    if(layout.group!=1||layout.effect!=material.effect||layout.slots!=material.slots)return false;
    OwnedSourceTextureBlock next;if(!next.InitializeZeroed(layout))return false;
    unsigned expected=0,seen=0;for(const auto& f:layout.fields)expected+=(f.encoded>>16)==0x2a;
    std::vector<uint8_t> used(layout.slots);
    for(const auto& f:material.fields)if(f.kind==1){
        if(f.width!=1||!f.words[0]||f.slot>=layout.slots||used[f.slot])return false;
        const auto* schema=layout.Find(f.slot);
        if(!schema||schema->encoded!=f.encoded||schema->name!=f.nameCrc||(f.encoded>>16)!=0x2a)return false;
        uint32_t owner=0;if(!resolve(f.words[0],owner)||!owner||!next.SetResolvedAuthoredOwner(f.encoded,f.words[0],owner))return false;
        used[f.slot]=1;++seen;
    }
    if(seen!=expected)return false;
    out=std::move(next);return true;
}

// The filter resolver can analyze a new block with null resources. An
// execution caller must instead bind every required slot and retain exact
// authored material IDs. External resource identity still needs a separate
// witness; this function never dereferences source tokens.
template<class Table,class Record>
bool VerifyOwnedSourceTextureBindings(const SourceTextureSlotCatalog& catalog,const Table& table,
    const Record& material,uint32_t ordinal,const std::array<OwnedSourceTextureBlock,3>& blocks){
    const auto* pass=table.Find(material.effect,ordinal);if(!pass)return false;
    std::array<SourceSamplerOverrideBlock,3> overrides;
    if(!OwnedSourceSamplerBlocks(catalog,material.effect,blocks,overrides))return false;
    for(const auto& r:table.Runs(*pass))if(r.registerSet==3){
        if(r.group>=3||!r.count||r.slot>=pass->slots[r.group]||r.count>pass->slots[r.group]-r.slot)return false;
        const auto* layout=catalog.Find(material.effect,r.group);
        if(!layout||layout->slots!=pass->slots[r.group])return false;
        for(unsigned j=0;j<r.count;++j){
            const auto* f=layout->Find(r.slot+j);
            SourceTextureReference ref;
            if(!f||!blocks[r.group].Reference(f->encoded,ref)||ref.kind==SourceTextureReferenceKind::None||!ref.token)return false;
            if(r.group==1){
                const auto* a=material.Find(f->slot);
                if(!a||a->kind!=1||a->width!=1||a->encoded!=f->encoded||a->nameCrc!=f->name||
                   blocks[1].AuthoredId(f->encoded)!=a->words[0])return false;
            }
        }
    }
    return true;
}
}
