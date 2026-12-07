#pragma once
#include <cstdint>

namespace hulk::eor::source_fields {
// USA 825AE888: the descriptor stores a backing token at +28 and
// the reference stores a byte offset at +4. A null descriptor is valid.
template<class Ops> std::uint32_t ResolveOriginalContextTable(std::uint32_t ref,Ops& ops){
  const auto desc=ops.ReadWord(ref);if(!desc)return 0u;
  const auto token=ops.ReadWord(desc+28u);
  const auto base=(token&1u)?token&~1u:ops.ReadWord(token);
  return base+ops.ReadWord(ref+4u);
}
// USA 821B2260: do not clear count or slots. A virtual release may change
// the count; reload it each time. All visited entries must remain live.
template<class Ops> void ClearOriginalContextLookup(std::uint32_t list,Ops& ops){
  for(std::uint32_t i=0;;++i){
    const auto count=ops.ReadWord(list);
    if(count>0x7fffffffu||i>=count)return;
    const auto p=ops.ReadWord(list+4u+4u*i);
    ops.ReleaseContextLookupItem(ops.ReadWord(ops.ReadWord(p)),p);
  }
}
// USA 826C3598: single-inheritance chain, with parent at metadata+24.
// The first metadata pointer must be live and the chain acyclic.
template<class Ops> bool IsOriginalContextMetadataDerived(std::uint32_t metadata,std::uint32_t expected,Ops& ops){
  do{if(metadata==expected)return true;metadata=ops.ReadWord(metadata+24u);}while(metadata);
  return false;
}
// USA 826B95D8: 826C01C8 is a no-op BLR, then virtual slot8 returns
// metadata. A nonnull object must produce live metadata.
template<class Ops> bool TestOriginalContextOwnerClass(std::uint32_t owner,std::uint32_t expected,Ops& ops){
  if(!owner)return false;
  return IsOriginalContextMetadataDerived(ops.CallContextMetadata(ops.ReadWord(ops.ReadWord(owner)+8u),owner),expected,ops);
}
// USA 826B4648: ASCII case fold only, not the identifier normalization
// at 826B46B0. The signed byte participates in the table address; retain
// source-width address arithmetic (including negative table offsets).
// The caller provides the original initialized table and readable text.
template<class Ops> std::uint32_t HashOriginalContextAttributeName(std::uint32_t text,Ops& ops){
  std::uint32_t state=0xffffffffu;
  for(auto c=ops.ReadByte(text);c;c=ops.ReadByte(++text)){
    if(c>=97u&&c<=122u)c-=32u;
    const auto signed_byte=c<128u?c:c-256u;
    state=(state>>8u)^ops.ReadWord(0x82e30c68u+4u*((state&255u)^signed_byte));
  }
  return ~state;
}
// USA 821B2FB0: search linked registration groups and their 16-byte
// null-name terminated records. Use the original case-fold-only CRC.
// On miss the 16-byte result is untouched. Original source identities.
template<class Ops> bool FindOriginalContextAttributeRecord(std::uint32_t key,std::uint32_t request,std::uint32_t result,Ops& ops){
  for(auto group=ops.ReadWord(0x82e51e3cu);group;group=ops.ReadWord(group+28u)){
    if(ops.ReadWord(group)!=key)continue;
    for(auto rec=ops.ReadWord(group+4u);;rec+=16u){
      const auto name=ops.ReadWord(rec);if(!name)break;
      if(HashOriginalContextAttributeName(name,ops)!=ops.ReadWord(request))continue;
      const auto text=ops.ReadWord(rec+8u);ops.WriteWord(result+4u,text);
      std::uint32_t len=0;while(ops.ReadByte(text+len))++len;
      ops.WriteWord(result+8u,len);
      const auto byte=ops.ReadByte(ops.ReadWord(rec+12u));
      const auto signed_tag=byte<128u?byte:byte-256u;
      ops.WriteWord(result+12u,ops.ReadWord(0x82ed2038u+4u*signed_tag));
      ops.WriteWord(result,ops.ReadWord(rec+4u));
      if(ops.ReadByte(text)==122u){ops.WriteWord(result+4u,0x82000584u);ops.WriteWord(result+8u,0u);}
      return true;
    }
  }
  return false;
}
// USA 821B38D0. The materializer builds a 20-byte private frame.
// If no factory is present (sentinel 82ED2A00), the builder must
// initialize frame+4 before return, as required by the original.
// Other callbacks are original ABI boundaries, not synthetic attributes.
template<class Ops> std::uint32_t MaterializeOriginalContextAttribute(std::uint32_t context,std::uint32_t record,std::uint32_t request,std::uint32_t frame,Ops& ops){
  const auto factory=ops.ReadWord(record+12u);
  ops.WriteWord(frame+12u,0u);
  if(factory!=0x82ed2a00u)ops.WriteWord(frame+4u,ops.CreateContextAttribute(ops.ReadWord(factory)));
  const auto items=ops.ReadWord(request+8u),owner=ops.ReadWord(context+72u);
  ops.WriteWord(frame,items);ops.WriteWord(frame+16u,ops.ReadWord(request+12u));
  ops.WriteWord(frame+8u,ops.ReadWord(context+180u));
  ops.BindContextOwnerSlot(frame+12u,owner);
  ops.InvokeContextAttributeBuilder(ops.ReadWord(record),frame);
  const auto result=ops.ReadWord(frame+4u);ops.ResetContextOwnerSlot(frame+12u);return result;
}
// USA 821B3960: first table (+48/+32), then second (+56/+36).
// scratch is four private words for the record; request is 40 bytes.
// Materialization uses the recovered body with a separate 20-byte frame.
template<class Ops> std::uint32_t SearchOriginalContextAttribute(std::uint32_t context,std::uint32_t request,std::uint32_t scratch,std::uint32_t frame,Ops& ops){
  auto table=ResolveOriginalContextTable(context+48u,ops);
  bool found=FindOriginalContextAttributeRecord(ops.ReadWord(table+32u),request,scratch,ops);
  if(!found){table=ResolveOriginalContextTable(context+56u,ops);found=FindOriginalContextAttributeRecord(ops.ReadWord(table+36u),request,scratch,ops);}
  if(!found)return 0u;
  ops.WriteWord(request+20u,ops.ReadWord(context+72u));
  return MaterializeOriginalContextAttribute(context,scratch,request,frame,ops);
}
// USA 821B3A00: construct original 40-byte request; two transient owner
// slots at +32/+36 cleaned in reverse order. +24/+28 are untouched.
// 821B3960 does not use incoming owner argument in its recovered body.
// request and result are disjoint private scratch, no host pointer casts.
template<class Ops> std::uint32_t LookupOriginalContextAttribute(std::uint32_t context,std::uint32_t id,std::uint32_t list,std::uint32_t request,std::uint32_t result,std::uint32_t frame,Ops& ops){
  ops.WriteWord(request,id);ops.WriteWord(request+12u,ops.ReadWord(list));
  ops.WriteWord(request+4u,0x820005d4u);ops.WriteWord(request+16u,ops.ReadWord(context+72u));
  ops.WriteWord(request+20u,0u);ops.WriteWord(request+32u,0u);ops.WriteWord(request+36u,0u);ops.WriteWord(request+8u,list+4u);
  const auto attr=SearchOriginalContextAttribute(context,request,result,frame,ops);
  ops.ResetContextOwnerSlot(request+36u);ops.ResetContextOwnerSlot(request+32u);return attr;
}
} // namespace hulk::eor::source_fields
