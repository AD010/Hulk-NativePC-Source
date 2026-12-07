#pragma once
#include <cstdint>

namespace hulk::eor::source_fields {
// USA 826BC068: virtual type of right operand first, then left. Both
// low-byte type tags must match; only then compare the resolved owner.
// Neither path nor scope participates. Callback may update object fields;
// object lifetimes must remain valid through the two calls.
template<class Ops> bool EqualOriginalVmInstanceOwner(std::uint32_t left,std::uint32_t right,Ops& ops){
  const auto r=ops.CallVmType(ops.ReadWord(ops.ReadWord(right)+44u),right)&255u;
  const auto l=ops.CallVmType(ops.ReadWord(ops.ReadWord(left)+44u),left)&255u;
  return r==l&&ops.ReadWord(left+12u)==ops.ReadWord(right+12u);
}
// USA 826BC488: slot points to the last path node, not the object.
template<class Ops> std::uint32_t LastOriginalVmInstanceIdentifier(std::uint32_t slot,Ops& ops){
  const auto p=ops.ReadWord(slot);return p?ops.ReadWord(p):0u;
}
// USA 826BBFF8: formatting an already resolved reference, NOT resolution.
// Original hook at 82ED2DE0 is read only for a nonnull owner. Preserve
// exact PPC argument order; fallback functions remain explicit boundaries.
// Return denotes original r3, not an inferred text-length contract.
template<class Ops> std::uint32_t DispatchOriginalVmInstanceText(std::uint32_t p,std::uint32_t output,std::uint32_t argument,Ops& ops){
  const auto owner=ops.ReadWord(p+12u);
  if(!owner)return ops.CallInstanceTextFallback(0x82739660u,output,0x82063514u,argument);
  const auto hook=ops.ReadWord(0x82ed2de0u);
  if(hook)return ops.CallInstanceTextHook(hook,p,output,argument,owner);
  return ops.CallInstanceTextFallback(0x8273d2a8u,output,argument,0x82072888u);
}
// USA 825B8B20: concrete formatter installed into 82ED2DE0 by the
// initialization path (store at 825BB048). Resolved values
// format an empty string with "%s"; unresolved direct calls copy "null"
// with a fixed count of five, not the caller's argument. No lookup occurs.
template<class Ops> std::uint32_t DispatchOriginalVmInstalledInstanceText(std::uint32_t p,std::uint32_t output,std::uint32_t argument,Ops& ops){
  if(ops.ReadWord(p+12u))return ops.CallInstanceTextFormatString(0x8273d2a8u,output,argument,0x82042fd0u,0x8200246du);
  return ops.CallInstanceTextFallback(0x82739660u,output,0x82063514u,5u);
}
// EAInstance metadata cluster (USA 826BC378/380/390/3A0/3B0/3D0/3E0).
// Values are original source identities, never native host pointers.
inline constexpr std::uint32_t OriginalVmInstanceObjectSize(){return 24u;}
inline constexpr std::uint32_t OriginalVmInstanceMetadataAddress(){return 0x82ed2db4u;}
inline constexpr std::uint32_t OriginalVmInstanceNameAddress(){return 0x82072570u;}
inline constexpr std::uint32_t OriginalVmInstanceTypeTag(){return 112u;}
template<class Ops> std::uint32_t OriginalVmInstanceMetadataWord12(Ops& ops){return ops.ReadWord(0x82ed2dc0u);}
template<class Ops> std::uint32_t OriginalVmInstanceMetadataWord16(Ops& ops){return ops.ReadWord(0x82ed2dc4u);}
template<class Ops> std::uint32_t OriginalVmInstanceMetadataHalf20(Ops& ops){return ops.ReadHalf(0x82ed2dc8u);}
} // namespace hulk::eor::source_fields
