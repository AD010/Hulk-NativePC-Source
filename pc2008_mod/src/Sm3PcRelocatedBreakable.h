#pragma once
#include "Sm3PcBreakableResource.h"
#include <string_view>

namespace hulkpc::sm3 {
// Original 580CE2 reads a 72-byte header and payload separately.
// 580C34 applies relocation tokens: 0/2/3 = one/two/three adjacent
// pointers, 1 = a count followed by the offset. 582DD0 resolves the
// class fixups (all six Breakable types start with '&') via 582D48.
// 5C9F90 returns the metadata resource's embedded +21C descriptor.
struct PcBreakableClassFixup {uint32_t offset{},key{};};
struct PcRelocatedBreakableImage {
    std::vector<uint8_t> payload;
    std::vector<PcBreakableClassFixup> classes;
    uint32_t classTable{},classCount{};
};
inline constexpr uint32_t PcQdMetadataManager=0x008896a8;
inline uint32_t PcBreakableClassKey(std::string_view name)noexcept{
    constexpr std::string_view prefix="&bruceclasslib_BruceBreakable";
    if(!name.starts_with(prefix))return 0;
    name.remove_prefix(prefix.size());
    if(name=="Data")return 0x9e3a10afu;
    if(name=="Stage")return 0x6bf3f4d9u;
    if(name=="Particle")return 0x52664003u;
    if(name=="AlignedParticle")return 0xbd344f53u;
    if(name=="Pickups")return 0x41ba2835u;
    if(name=="BreakForce")return 0xbab06b49u;
    return 0;
}
inline void PcPutWord(std::span<uint8_t> b,size_t at,uint32_t value)noexcept{
    for(unsigned i=0;i<4;++i)b[at+i]=uint8_t(value>>(i*8));
}
// Input must already be the SHA-authenticated canonical BreakableData record.
// This is a bounded reconstruction, never a write to the game allocation.
inline bool BuildPcRelocatedBreakableImage(std::span<const uint8_t> raw,uint32_t base,
                                          PcRelocatedBreakableImage& output){
    if(!base||base%4||raw.size()<136||raw.size()>4u*1024u*1024u||
       GeoU32(raw.data())!=72||GeoU32(raw.data()+4)!=72)return false;
    const auto extent=GeoU32(raw.data()+8),reloc=GeoU32(raw.data()+12),relocBytes=GeoU32(raw.data()+16);
    const auto table=GeoU32(raw.data()+24),tableBytes=GeoU32(raw.data()+28);
    if(GeoU32(raw.data()+20)||GeoU32(raw.data()+32)||GeoU32(raw.data()+36)||
       extent>raw.size()-72||uint64_t(base)+extent>uint64_t(UINT32_MAX)+1||
       reloc!=((72u+extent+3u)&~3u)||reloc>raw.size()||relocBytes!=raw.size()-reloc||
       relocBytes<12||relocBytes%4||table%4||table<60||table>extent||
       !tableBytes||tableBytes%8||tableBytes>extent-table)return false;
    if(!std::all_of(raw.begin()+72+extent,raw.begin()+reloc,[](uint8_t v){return v==0;}))return false;
    PcRelocatedBreakableImage candidate;
    const auto source=raw.subspan(72,extent);
    candidate.payload.assign(source.begin(),source.end());
    candidate.classTable=table;candidate.classCount=tableBytes/8;
    std::vector<uint8_t> used((extent+3u)/4u);
    // The entire type table is relocated, as proved by the typed codec.
    if(GeoU32(raw.data()+reloc)!=tableBytes+1||GeoU32(raw.data()+reloc+4)!=table)return false;
    for(size_t pos=reloc;pos<raw.size();){
        const auto token=GeoU32(raw.data()+pos);pos+=4;
        uint32_t count=token&3u,offset=token&~3u;
        if(count==1){
            if(raw.size()-pos<4)return false;
            count=token>>2;offset=GeoU32(raw.data()+pos);pos+=4;
        }else if(!count)count=1;
        if(offset%4||offset>table+tableBytes||!count||count>(table+tableBytes-offset)/4)return false;
        for(uint32_t i=0;i<count;++i){
            const size_t at=size_t(offset)+4u*i;
            const auto v=GeoU32(source.data()+at);
            if(used[at/4]||v>=extent||uint64_t(base)+v>UINT32_MAX)return false;
            used[at/4]=1;PcPutWord(candidate.payload,at,base+v);
        }
    }
    bool root=false;
    for(uint32_t i=0;i<tableBytes;i+=8){
        const auto at=table+i;
        if(!used[at/4]||!used[at/4+1])return false;
        const auto field=GeoU32(source.data()+at),str=GeoU32(source.data()+at+4);
        if(field%4||field>=table||table-field<4||used[field/4]||GeoU32(source.data()+field)||
           str<table+tableBytes||str>=extent)return false;
        const auto begin=source.begin()+str,end=std::find(begin,source.end(),uint8_t(0));
        if(end==source.end())return false;
        const auto key=PcBreakableClassKey(std::string_view(reinterpret_cast<const char*>(source.data()+str),size_t(end-begin)));
        if(!key||(field==0)!=(key==0x9e3a10afu))return false;
        root|=field==0;used[field/4]=1;candidate.classes.push_back({field,key});
    }
    if(!root)return false;
    output=std::move(candidate);return true;
}
// Validate the original metadata descriptor's owner and current allocation.
// The type pointer is not accepted merely because it is non-null.
template<class Read>
bool ReadPcBreakableMetadataOwner(Read& read,uint32_t descriptor,uint32_t key){
    if(descriptor<=0x21c||descriptor%4||!key)return false;
    const uint32_t resource=descriptor-0x21c;
    uint32_t manager=0,id=0,tagged=0,descriptorTag=0,descriptorKey=0,base=0,lastBase=0;
    if(!ReadPcBreakableWord(read,resource,8,manager)||manager!=PcQdMetadataManager||
       !ReadPcBreakableWord(read,resource,12,id)||id!=key||
       !ReadPcBreakableWord(read,resource,0x1fc,tagged)||!tagged||
       !ReadPcBreakableWord(read,resource,0x200,lastBase)||
       !ReadPcBreakableWord(read,resource,0x21c,descriptorTag)||descriptorTag!=tagged||
       !ReadPcBreakableWord(read,resource,0x220,descriptorKey)||descriptorKey!=key)return false;
    if(tagged&1u)base=tagged&~1u;
    else if(!ReadPcBreakableWord(read,tagged,0,base))return false;
    return base&&base==lastBase;
}
template<class Read>
bool MatchPcRelocatedBreakableImage(Read& read,const PcBreakableResourceWitness& w,
                                   const PcRelocatedBreakableImage& image){
    // The typed original root is at offset zero. Reject nonroot handles.
    const uint32_t base=w.stage.data,resource=w.stage.resource;
    if(!base||!resource||w.relative||image.payload.empty()||image.classes.empty()||
       uint64_t(base)+image.payload.size()>uint64_t(UINT32_MAX)+1)return false;
    uint32_t lastBase=0,size=0,table=0,count=0,other=0,otherCount=0;
    std::array<uint8_t,1> pending{};
    if(!ReadPcBreakableWord(read,resource,0x200,lastBase)||lastBase!=base||
       !ReadPcBreakableWord(read,resource,0x204,size)||size!=image.payload.size()||
       uint64_t(resource)+0x208>UINT32_MAX||!read(resource+0x208,std::span<uint8_t>(pending))||pending[0]||
       !ReadPcBreakableWord(read,resource,0x210,table)||uint64_t(base)+image.classTable!=table||
       !ReadPcBreakableWord(read,resource,0x214,count)||count!=image.classCount||
       !ReadPcBreakableWord(read,resource,0x218,other)||other||
       !ReadPcBreakableWord(read,resource,0x21c,otherCount)||otherCount)return false;
    std::vector<uint8_t> actual(image.payload.size());
    if(!read(base,std::span<uint8_t>(actual)))return false;
    for(const auto& f:image.classes){
        if(f.offset>actual.size()||actual.size()-f.offset<4||
           !ReadPcBreakableMetadataOwner(read,GeoU32(actual.data()+f.offset),f.key))return false;
        // Only the exact class descriptor words are normalized. No other
        // live payload bytes, flags, counts, pointers or fields are ignored.
        PcPutWord(actual,f.offset,0);
    }
    return actual==image.payload;
}
// Alternative to capturing a file stream: compare the actual relocated
// allocation and typed descriptor ownership against the source record.
// Must run on the game thread with lifetimes protected externally. This
// proves payload equivalence, not the exact original serialized header.
template<class Read,class Hash>
bool ResolveRelocatedPcSourceStage(Read&& read,uint32_t object,
    const SourceBreakableRecordBank& originals,const SourceBreakableStageCatalog& catalog,
    const GeometryCatalog& geometry,Hash&& hash,SourceBreakableStage& output,
    std::span<const GeometryCatalogRecord>& meshes){
    PcBreakableResourceWitness w{},after{};
    if(!ReadPcBreakableResourceOnce(read,object,w)||w.relative)return false;
    const auto raw=originals.Find(w.qd);const auto* record=catalog.Find(w.qd);
    if(!record||raw.empty()||w.stage.count!=record->count)return false;
    SourceBreakableStage stage{};std::span<const GeometryCatalogRecord> selected;
    if(!catalog.Resolve(w.qd,w.stage.ordinal,raw,geometry,hash,stage,selected)||
       !MatchesPcSourceStageFields(w.stage,w.stage.ordinal,stage))return false;
    PcRelocatedBreakableImage image;
    if(!BuildPcRelocatedBreakableImage(raw,w.stage.data,image)||
       uint64_t(w.stage.data)+stage.offset!=w.stage.record||
       !MatchPcRelocatedBreakableImage(read,w,image)||
       !ReadPcBreakableResourceOnce(read,object,after)||after!=w||
       !MatchPcRelocatedBreakableImage(read,after,image))return false;
    output=stage;meshes=selected;return true;
}
}
