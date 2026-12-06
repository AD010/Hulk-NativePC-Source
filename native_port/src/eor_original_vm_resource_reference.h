#pragma once
#include "eor_original_vm_reference_conversion.h"

namespace hulk::eor::source_fields {
// USA 826CCFB0/826CCFD0: category at +20 indexes two parallel tables.
// Original accessors do not bounds-check; valid category 0..14 required.
inline constexpr std::uint32_t kOriginalVmResourceCategoryCount=15u;
template<class Ops> std::uint32_t OriginalVmResourceTypeName(std::uint32_t p,Ops& ops){
  return ops.ReadWord(0x82e315dcu+4u*ops.ReadWord(p+20u));
}
template<class Ops> std::uint32_t OriginalVmResourceGroupName(std::uint32_t p,Ops& ops){
  return ops.ReadWord(0x82e315a0u+4u*ops.ReadWord(p+20u));
}
// 826CD1B0: ASCII case-insensitive first match, 15 is not found.
template<class Ops> std::uint32_t FindOriginalVmResourceCategory(std::uint32_t name,Ops& ops){
  for(std::uint32_t i=0;i<kOriginalVmResourceCategoryCount;++i)
    if(!CompareOriginalVmAscii(name,ops.ReadWord(0x82e315dcu+4u*i),ops))return i;
  return kOriginalVmResourceCategoryCount;
}
// 826CD218/826CD258/826CD2C0: default constructor, placement and
// deleting destructor of the 24-byte derived reference.
template<class Ops> std::uint32_t ConstructOriginalVmResourceReference(std::uint32_t p,Ops& ops){
  return p?InitializeOriginalVmDerivedReference(p,0u,0u,ops):0u;
}
template<class Ops> std::uint32_t CreateOriginalVmResourceReference(Ops& ops){
  return ConstructOriginalVmResourceReference(ops.AllocateVmValue(24u,24u),ops);
}
template<class Ops> std::uint32_t DeleteOriginalVmResourceReference(std::uint32_t p,std::uint32_t flags,Ops& ops){
  DestroyOriginalVmDerivedReference(p,ops);
  if(flags&1u)ops.ReleaseVmValue(p,24u,24u);
  return p;
}
// 826CD1A0: category copied before base identifier/owner and notification.
// Retains the original base-copy lifetime requirements.
template<class Ops> void CopyOriginalVmResourceReference(std::uint32_t p,std::uint32_t source,Ops& ops){
  ops.WriteWord(p+20u,ops.ReadWord(source+20u));
  CopyOriginalVmReferenceValue(p,source,ops);
}
// 826CD0D8 -> 826C6BD8 -> 826C23C8: archive virtual write slot +12.
// Original legacy string literal at 8200246D is empty. The callback
// consumes its buffer synchronously; scratch is four nonaliasing bytes.
// This is the observed call contract, not a claim about concrete archive
// byte order or failure handling inside the virtual implementation.
template<class Ops> void WriteOriginalVmResourceReference(std::uint32_t p,std::uint32_t archive,std::uint32_t scratch,Ops& ops){
  const auto write=[&](std::uint32_t n){ops.CallVmArchiveWrite(ops.ReadWord(ops.ReadWord(archive)+12u),archive,scratch,n);};
  ops.WriteWord(scratch,ops.ReadWord(p+12u));write(4u);
  ops.WriteByte(scratch,0u);write(1u);
  ops.WriteWord(scratch,ops.ReadWord(p+20u));write(4u);
}
// 826CD138 -> 826C6C38 -> 826C2660: archive virtual read slot +8.
// Identifier is read directly, then a NUL-terminated legacy name is
// consumed without retaining it. Category is read via zeroed scratch.
// A finite NUL-terminated field and synchronous, valid callbacks required.
template<class Ops> void ReadOriginalVmResourceReference(std::uint32_t p,std::uint32_t archive,std::uint32_t scratch,Ops& ops){
  const auto read=[&](std::uint32_t dst,std::uint32_t n){ops.CallVmArchiveRead(ops.ReadWord(ops.ReadWord(archive)+8u),archive,dst,n);};
  read(p+12u,4u);
  do{ops.WriteByte(scratch,0u);read(scratch,1u);}while(ops.ReadByte(scratch));
  ops.WriteWord(scratch,0u);read(scratch,4u);ops.WriteWord(p+20u,ops.ReadWord(scratch));
}
} // namespace hulk::eor::source_fields
