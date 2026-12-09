#pragma once
#include "eor_original_disposal_archive_stream.h"
#include "eor_original_vm_string_storage.h"

namespace hulk::eor::source_fields {
inline constexpr std::uint32_t OriginalDatasetVtable=0x8206fe30u;
inline constexpr std::uint32_t OriginalDatasetType=0x82e7c9c0u;
// USA 825CC188: key at +12 is deliberately untouched by construction.
template<class Ops> std::uint32_t ConstructOriginalResourceBase(std::uint32_t p,Ops& ops){
  ops.WriteWord(p,0x820638f8u);ops.WriteWord(p+4u,kOriginalEmptyString);ops.WriteWord(p+8u,0u);ops.WriteWord(p+16u,1u);return p;
}
// USA 82671DA0.
template<class Ops> std::uint32_t ConstructOriginalDataset(std::uint32_t p,Ops& ops){
  ConstructOriginalResourceBase(p,ops);ops.WriteWord(p,OriginalDatasetVtable);ops.WriteWord(p+20u,0u);return p;
}
// USA 82671A90. Read successor after release, as in original; release
// callbacks must keep the dataset list nodes valid until the final clear.
template<class Ops,class Release> void ClearOriginalDatasetResources(std::uint32_t p,Ops& ops,Release release){
  for(auto n=ops.ReadWord(p+20u);n;n=ops.ReadWord(n+8u))release(ops.ReadWord(n));
  ClearOriginalEmitterQueue(p+20u,ops);
}
// USA 825CBF38: owner callback 825B5AA8 is literally blr. String token
// release uses the previously recovered 826C1168 body.
template<class Ops> void DestroyOriginalResourceBase(std::uint32_t p,Ops& ops){
  ops.WriteWord(p,0x820638f8u);ClearOriginalVmStringStorage(p+4u,ops);ops.WriteWord(p,0x82001288u);
}
// USA 82671D58 / 82671E98. Original performs a second empty-list clear.
template<class Ops,class Release> void DestroyOriginalDataset(std::uint32_t p,Ops& ops,Release release){
  ops.WriteWord(p,OriginalDatasetVtable);ClearOriginalDatasetResources(p,ops,release);ClearOriginalEmitterQueue(p+20u,ops);DestroyOriginalResourceBase(p,ops);
}
template<class Ops,class Release> std::uint32_t DeleteOriginalDataset(std::uint32_t p,std::uint32_t flags,Ops& ops,Release release){
  DestroyOriginalDataset(p,ops,release);if(flags&1u)ops.ReleaseVmValue(p,24u,24u);return p;
}
// USA 825E7008. The original calls 82671AE8 even on allocation failure.
// Source path requires successful allocation and a valid stream. Keep
// the loader explicit until all serialized dataset modes are recovered.
template<class Ops,class Load> std::uint32_t CreateOriginalDataset(std::uint32_t stream,std::uint32_t size,Ops& ops,Load load){
  auto p=ops.AllocateVmValue(24u,24u);if(p)ConstructOriginalDataset(p,ops);load(p,stream,size);return p;
}
// USA 826719A0, mode 2 reference-list loader. Scratch: two 4-byte words
// followed by 128 bytes of name storage. Counts must fit available input;
// source ignores read return values. No native malformed-input policy here.
template<class Ops> void LoadOriginalDatasetReferences(std::uint32_t p,std::uint32_t reader,std::uint32_t count,std::uint32_t scratch,Ops& ops){
  const auto prior=ops.ReadByte(0x82e2c6dcu);ops.WriteByte(0x82e2c6dcu,0u);
  for(;count;--count){
    ops.CallOriginalDatasetReadName(reader,scratch+8u,128u);
    const auto manager=ops.ReadWord(0x82e72ddcu);
    const auto owner=ops.CallOriginalDatasetFindOwner(ops.ReadWord(ops.ReadWord(manager)+76u),manager,scratch+8u);
    ops.CallOriginalDatasetRead(ops.ReadWord(ops.ReadWord(reader)+8u),reader,scratch,4u);
    for(;;){const auto left=ops.ReadWord(scratch);ops.WriteWord(scratch,left-1u);if(!left)break;
      ops.CallOriginalDatasetRead(ops.ReadWord(ops.ReadWord(reader)+8u),reader,scratch+4u,4u);
      const auto resource=ops.CallOriginalDatasetLoadReference(owner,ops.ReadWord(scratch+4u),0u,0u);
      if(resource)QueueOriginalWorldActivation(p+20u,resource,ops);
    }
  }
  ops.WriteByte(0x82e2c6dcu,prior);
}
// USA 82671AE8: serialized dataset header and format selection. The two
// reader objects, decompression stream and nested reference-name scratch
// are caller-owned private storage. Format 3 and higher have no body.
// Reader, compressed stream, name deserialization and entry loader 82671790
// remain typed original boundaries; no substitute for their algorithms.
template<class Ops,class Release,class Entries> void LoadOriginalDatasetPayloadWithEntries(std::uint32_t p,std::uint32_t stream,std::uint32_t size,std::uint32_t scratch,Ops& ops,Release release,Entries entries){
  const auto start=ops.CallOriginalDatasetTell(ops.ReadWord(ops.ReadWord(stream)+16u),stream);
  const auto prior=ops.ReadByte(0x82e2c6dcu);ops.WriteWord(0x82e68584u+84u,ops.ReadWord(0x820005a0u));ops.WriteByte(0x82e2c6dcu,0u);
  ClearOriginalDatasetResources(p,ops,release);
  const auto reader=scratch+16u,second=scratch+48u,compressed=scratch+80u;
  ops.CallOriginalDatasetReaderConstruct(reader);
  auto attach=[&](auto r,auto s){const auto pos=ops.CallOriginalDatasetTell(ops.ReadWord(ops.ReadWord(s)+16u),s);ops.CallOriginalDatasetReaderAttach(r,s,0u,pos,0u);};
  attach(reader,stream);
  auto read=[&](auto dst,auto n){ops.CallOriginalDatasetRead(ops.ReadWord(ops.ReadWord(reader)+8u),reader,dst,n);};
  read(scratch+12u,4u);read(scratch,1u);read(scratch+8u,4u);read(scratch+4u,4u);
  ops.CallOriginalDatasetReadResourceName(reader,p+4u);ClearOriginalVmStringStorage(p+4u,ops);
  const auto mode=ops.ReadByte(scratch);
  if(!mode)entries(p,stream,reader,start,size,ops.ReadWord(scratch+4u),0xffffffffu);
  else if(mode==1u){
    const auto end=ops.ReadWord(scratch+12u);auto remaining=ops.ReadWord(scratch+4u);
    if(ops.CallOriginalDatasetReaderTell(reader)-start<end)remaining=entries(p,stream,reader,start,size,remaining,end);
    if(remaining){
      auto world=ops.ReadWord(0x82e680c0u);
      if(!ops.ReadWord(world+376u)){ops.CallOriginalDatasetAllocateWorkspace(ops.ReadWord(ops.ReadWord(world)+80u),world,ops.ReadWord(scratch+8u));world=ops.ReadWord(0x82e680c0u);}
      ops.CallOriginalDatasetCompressedConstruct(compressed,stream,ops.ReadWord(world+376u),ops.ReadWord(scratch+8u));
      ops.CallOriginalDatasetReaderConstruct(second);attach(second,compressed);
      entries(p,compressed,second,start,size,remaining,0xffffffffu);
      ops.CallOriginalDatasetReaderDestroy(second);ops.CallOriginalDatasetCompressedDestroy(compressed);
    }
  }else if(mode==2u)LoadOriginalDatasetReferences(p,reader,ops.ReadWord(scratch+4u),scratch+256u,ops);
  ops.WriteByte(0x82e2c6dcu,prior);ops.WriteWord(0x82e68584u+84u,ops.ReadWord(0x820005d0u));ops.CallOriginalDatasetReaderDestroy(reader);
}
template<class Ops,class Release> void LoadOriginalDatasetPayload(std::uint32_t p,std::uint32_t stream,std::uint32_t size,std::uint32_t scratch,Ops& ops,Release release){
  LoadOriginalDatasetPayloadWithEntries(p,stream,size,scratch,ops,release,[&](auto... args){return ops.CallOriginalDatasetLoadEntries(args...);});
}
} // namespace hulk::eor::source_fields
