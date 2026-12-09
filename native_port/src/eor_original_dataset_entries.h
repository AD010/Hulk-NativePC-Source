#pragma once
#include "eor_original_dataset_lifecycle.h"
#include <bit>

namespace hulk::eor::source_fields {
// USA 82671790. Group count and entry count are signed; the consumed-byte
// boundary comparison is unsigned. Return the number of unprocessed groups.
// Scratch: 128-byte name followed by four word outputs. Serialized sizes,
// live stream positions and successful read/manager services are preconditions.
// The source does not check short reads and does not free a reference if list
// node allocation fails. That exact path is retained for matching.
template<class Ops> std::uint32_t LoadOriginalDatasetEntries(std::uint32_t p,std::uint32_t stream,std::uint32_t reader,std::uint32_t start,std::uint32_t size,std::uint32_t count,std::uint32_t limit,std::uint32_t scratch,Ops& ops){
  auto remaining=count;
  const auto signed_word=[](auto v){return std::bit_cast<std::int32_t>(v);};
  auto read=[&](auto dst,auto n){ops.CallOriginalDatasetRead(ops.ReadWord(ops.ReadWord(reader)+8u),reader,dst,n);};
  for(std::uint32_t i=0;signed_word(i)<signed_word(count);++i){
    if(ops.CallOriginalDatasetReaderPosition(ops.ReadWord(ops.ReadWord(reader)+4u),reader)-start>=limit)break;
    ops.CallOriginalDatasetReadName(reader,scratch,128u);--remaining;
    bool equal=true;
    for(std::uint32_t j=0;;++j){const auto a=ops.ReadByte(scratch+j),b=ops.ReadByte(0x8206fe28u+j);if(a!=b){equal=false;break;}if(!a)break;}
    if(equal)continue;
    const auto manager=ops.ReadWord(0x82e72ddcu);
    const auto owner=ops.CallOriginalDatasetFindOwner(ops.ReadWord(ops.ReadWord(manager)+76u),manager,scratch);
    read(scratch+128u,4u);
    for(std::uint32_t entry=0;signed_word(entry)<signed_word(ops.ReadWord(scratch+128u));++entry){
      const auto pos=ops.CallOriginalDatasetTell(ops.ReadWord(ops.ReadWord(stream)+16u),stream);
      const float numerator=static_cast<float>(signed_word(pos-start)),denominator=static_cast<float>(size);
      ops.WriteWord(0x82e68584u+84u,std::bit_cast<std::uint32_t>(numerator/denominator));
      read(scratch+132u,4u);read(scratch+136u,4u);read(scratch+140u,4u);
      if(const auto skip=ops.ReadWord(scratch+140u))read(0u,skip);
      const auto resource=ops.CallOriginalDatasetLoadEmbedded(owner,ops.ReadWord(scratch+132u),stream,ops.ReadWord(scratch+136u));
      if(resource)QueueOriginalWorldActivation(p+20u,resource,ops);
    }
  }
  return remaining;
}
// Compose the two actual recovered functions. Scratch regions must be
// exclusive and large enough for the source objects and name buffers.
template<class Ops,class Release> void LoadOriginalDatasetPayloadWithDecoder(std::uint32_t p,std::uint32_t stream,std::uint32_t size,std::uint32_t scratch,std::uint32_t entries_scratch,Ops& ops,Release release){
  LoadOriginalDatasetPayloadWithEntries(p,stream,size,scratch,ops,release,[&](auto a,auto b,auto c,auto d,auto e,auto f,auto g){return LoadOriginalDatasetEntries(a,b,c,d,e,f,g,entries_scratch,ops);});
}
} // namespace hulk::eor::source_fields
