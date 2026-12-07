#pragma once
#include "eor_original_vm_instance_queries.h"

namespace hulk::eor::source_fields {
// USA 821B37B8. Source array token +100: odd = direct pointer with
// low tag removed, even = pointer to the backing address. +104 is
// tested for signed positive, NOT as a bound on the index. Valid index required.
template<class Ops> std::uint32_t ReadOriginalContextIndexedValue(std::uint32_t context,std::uint32_t index,Ops& ops){
  const auto count=ops.ReadWord(context+104u);if(!count||count>0x7fffffffu)return 0u;
  const auto token=ops.ReadWord(context+100u);
  const auto base=(token&1u)?token&~1u:ops.ReadWord(token);
  return ops.ReadWord(base+4u*index);
}
// USA 821B3A80. A record has 24 bytes; output is an 8-byte tagged
// payload. Caller supplies disjoint, writable scratch for temporary
// lookup state. Attribute lookup, cast and deletion retain their ABI.
// Float fields are transported as binary32 bits; signaling NaN behavior
// is not asserted by this implementation. Live addresses required.
template<class Ops> bool DecodeOriginalContextArgument(std::uint32_t context,std::uint32_t record,std::uint32_t output,std::uint32_t scratch,Ops& ops){
  using U=std::uint32_t;
  const auto kind=ops.ReadWord(record+4u);
  const auto pair=[&](U value,U tag){ops.WriteWord(output,value);ops.WriteWord(output+4u,tag);};
  if(kind==1u){
    const auto sub=ops.ReadWord(record+12u);
    if(sub==1u){
      const auto owner=ResolveOriginalVmContextOwner(context,ops.ReadWord(record+20u),ops);
      ops.WriteWord(scratch,0u);
      const auto attr=owner?ops.LookupContextAttribute(context,owner,ops.ReadWord(record+16u),scratch):0u;
      if(attr){
        const auto type=[&](){return ops.CallVmType(ops.ReadWord(ops.ReadWord(attr)+44u),attr)&255u;};
        if(type()==98u){const auto byte=ops.ReadByte(attr+12u);ops.WriteWord(output+4u,0u);ops.WriteByte(output,byte);}
        else if(type()==112u){const auto p=ops.ReadWord(attr+12u);pair(p?ops.ReadWord(p+12u):0u,5u);}
        else if(type()==102u)pair(ops.ReadWord(attr+12u),2u);
        else if(type()==105u){const auto value=ops.ReadWord(attr+12u);ops.WriteWord(output+4u,1u);ops.WriteWord(output,value);}
        else if(type()==114u){const auto value=ops.ReadWord(attr+12u);ops.WriteWord(output+4u,6u);ops.WriteWord(output,value);}
        ops.DeleteContextAttribute(ops.ReadWord(ops.ReadWord(attr)+24u),attr,1u);
      }
      ops.ClearContextLookup(scratch);return attr!=0u;
    }
    if(sub!=2u)return false;
    const auto id=ops.ReadWord(record+16u);
    if(id==0xf85c71c8u){pair(ops.ReadWord(ops.ReadWord(context+72u)+228u),2u);return true;}
    if(id==0xb8302e34u){const auto value=ops.ReadWord(ops.ReadWord(context+72u)+432u);if(value){pair(value,4u);return true;}}
    return false;
  }
  if(kind==3u){
    const auto owner=ResolveOriginalVmContextOwner(context,ops.ReadWord(record+12u),ops);
    if(!owner||!(ops.TestContextOwnerClass(owner,0x82e51e10u)&255u))return false;
    const auto entry=ReadOriginalContextIndexedValue(ops.ReadWord(owner+384u),ops.ReadWord(record+16u),ops);
    // Original dereferences entry unconditionally on successful class test.
    const auto tag=ops.ReadWord(entry+4u);ops.WriteWord(output+4u,tag);ops.WriteWord(output,ops.ReadWord(entry));return true;
  }
  if(kind==2u){pair(ops.ReadWord(record+16u),1u);return true;}
  if(kind!=0u)return false;
  const auto type=ops.ReadWord(record+12u);
  if(type==1u){const auto value=ops.ReadWord(record+16u);ops.WriteWord(output+4u,0u);ops.WriteByte(output,value!=0u);return true;}
  if(type==0u)pair(ops.ReadWord(record+16u),5u);
  else if(type==2u)pair(ops.ReadWord(record+16u),2u);
  else if(type==3u)pair(ops.ReadWord(record+16u),1u);
  else if(type==4u)pair(ops.ReadWord(record+16u),4u);
  else if(type==5u)pair(ops.ReadWord(record+16u),3u);
  else if(type==6u)pair(ops.ReadWord(record+16u),6u);
  else return false;
  return true;
}
// USA 821B2A60/821B2890/821B26C0. Unlike the default constructors,
// these initialize the payload before the derived vtable and count.
// Byte writes preserve the other three bytes; float uses finite binary32.
template<class Ops> std::uint32_t InitializeOriginalContextScalar(std::uint32_t p,std::uint32_t value,std::uint32_t tag,Ops& ops){
  ops.WriteWord(p+8u,0u);ops.WriteWord(p,0x820725a8u);ops.WriteWord(p+4u,1u);
  const auto vtable=tag==0u?0x82000500u:tag==2u?0x82000430u:0x82000498u;
  const auto counter=tag==0u?0x82ed29f8u:tag==2u?0x82ed2990u:0x82ed29c4u;
  if(tag==0u)ops.WriteByte(p+12u,value&255u);else ops.WriteWord(p+12u,value);
  ops.WriteWord(p,vtable);ops.WriteWord(counter,ops.ReadWord(counter)+1u);return p;
}
// USA 821B4728. Convert records (24-byte stride) into an output list
// with count at +0, pointer entries at +4. Input slot points to data
// with signed count at data-4. No capacity check in original. For a
// successfully decoded tag5 record resolve its owner BEFORE allocation.
// Allocation failure appends a null pointer; rejected records are skipped.
// Constructor operations preserve original separate bool/int/float/p ABI.
template<class Ops> void BuildOriginalContextArguments(std::uint32_t context,std::uint32_t input,std::uint32_t output,std::uint32_t scratch,Ops& ops){
  using U=std::uint32_t;
  ops.WriteWord(output,0u);
  const auto data=ops.ReadWord(input);if(!data)return;
  const auto count=ops.ReadWord(data-4u);if(!count||count>0x7fffffffu)return;
  for(U i=0;i<count;++i){
    if(!DecodeOriginalContextArgument(context,ops.ReadWord(input)+24u*i,ops.ReadWord(context+152u),scratch,ops))continue;
    const auto decoded=ops.ReadWord(context+152u),tag=ops.ReadWord(decoded+4u);
    U p=0u;
    if(tag==5u){const auto owner=ResolveOriginalVmContextOwner(context,ops.ReadWord(decoded),ops);p=ops.AllocateVmValue(24u,24u);if(p)p=ops.ConstructContextInstance(p,owner);}
    else if(tag==0u||tag==1u||tag==2u||tag==3u||tag==4u||tag==6u){
      p=ops.AllocateVmValue(16u,16u);
      if(p){const auto d=ops.ReadWord(context+152u);p=InitializeOriginalContextScalar(p,tag==0u?ops.ReadByte(d):ops.ReadWord(d),tag,ops);}
    }else continue;
    const auto n=ops.ReadWord(output);ops.WriteWord(output+4u*(n+1u),p);ops.WriteWord(output,ops.ReadWord(output)+1u);
  }
}
} // namespace hulk::eor::source_fields
