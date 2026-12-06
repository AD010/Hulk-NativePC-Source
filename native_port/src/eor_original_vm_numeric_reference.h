#pragma once
#include "eor_original_vm_value_conversion.h"
#include <bit>

namespace hulk::eor::source_fields {
// USA 826B2BE8/826B2C40, 826C6B08/826C6B68. Source-address
// operations; the float default at 820005A0 is verified +0.0f.
template<class Ops> std::uint32_t InitializeOriginalVmFloatValue(std::uint32_t p,Ops& ops){
  ops.WriteWord(p+8u,0u);ops.WriteWord(p,0x820725a8u);ops.WriteWord(p+4u,1u);
  ops.WriteWord(p,0x82000430u);ops.WriteWord(0x82ed2990u,ops.ReadWord(0x82ed2990u)+1u);
  ops.WriteWord(p+12u,0u);return p;
}
template<class Ops> void DestroyOriginalVmFloatValue(std::uint32_t p,Ops& ops){
  ops.WriteWord(p,0x82000430u);ops.WriteWord(0x82ed2990u,ops.ReadWord(0x82ed2990u)-1u);ops.WriteWord(p,0x82001288u);
}
template<class Ops> std::uint32_t InitializeOriginalVmReferenceValue(std::uint32_t p,Ops& ops){
  ops.WriteWord(p+8u,0u);ops.WriteWord(p,0x820725a8u);ops.WriteWord(p+4u,1u);
  ops.WriteWord(p+12u,0u);ops.WriteWord(p,0x82001cf8u);ops.WriteWord(p+16u,0u);
  ops.WriteWord(0x82ed2ea0u,ops.ReadWord(0x82ed2ea0u)+1u);ops.WriteWord(p+12u,0u);return p;
}
// Owned object callback is the virtual slot zero, with no flag argument.
// Callback must preserve the containing value until this destructor ends.
template<class Ops> void DestroyOriginalVmReferenceValue(std::uint32_t p,Ops& ops){
  ops.WriteWord(p,0x82001cf8u);ops.WriteWord(0x82ed2ea0u,ops.ReadWord(0x82ed2ea0u)-1u);
  if(const auto owned=ops.ReadWord(p+16u)){
    ops.CallVmOwnedRelease(ops.ReadWord(ops.ReadWord(owned)),owned);ops.WriteWord(p+16u,0u);
  }
  ops.WriteWord(p,0x82001288u);
}
// 826B3448 numeric branches: signed int32 -> binary32 (nearest-even),
// bool normalization and reference identifier copy. Default preserves the
// original attempted write at address 12 on allocation failure. Guarded
// only guards the three numeric branches; it is an intentional host
// policy, not matching. String conversion is kept
// at the original virtual formatter/assignment boundaries.
template<bool Guarded=false,class Ops> std::uint32_t ConvertOriginalVmIntegerValue(std::uint32_t source,
    std::uint32_t type,std::uint32_t scratch,Ops& ops){
  switch(type&255u){
    case 0x62u:{const auto p=ops.AllocateVmValue(16u,16u);if(p)InitializeOriginalVmScalarValue(p,true,ops);else if constexpr(Guarded)return 0u;
      ops.WriteByte(p+12u,ops.ReadWord(source+12u)!=0u);return p;}
    case 0x66u:{const auto p=ops.AllocateVmValue(16u,16u);if(p)InitializeOriginalVmFloatValue(p,ops);else if constexpr(Guarded)return 0u;
      // Explicit round-to-nearest-even independent of host rounding mode.
      const auto bits=ops.ReadWord(source+12u);const auto sign=bits&0x80000000u;
      const auto magnitude=sign?0u-bits:bits;std::uint32_t result=0u;
      if(magnitude){auto exponent=31u-static_cast<std::uint32_t>(std::countl_zero(magnitude));std::uint32_t mantissa;
        if(exponent<=23u)mantissa=magnitude<<(23u-exponent);
        else{const auto shift=exponent-23u;mantissa=magnitude>>shift;const auto remainder=magnitude&((1u<<shift)-1u),half=1u<<(shift-1u);
          if(remainder>half||(remainder==half&&(mantissa&1u)))++mantissa;
          if(mantissa==0x1000000u){mantissa>>=1u;++exponent;}}
        result=sign|((exponent+127u)<<23u)|(mantissa&0x7fffffu);}
      ops.WriteWord(p+12u,result);return p;}
    case 0x72u:{const auto p=ops.AllocateVmValue(20u,20u);if(p)InitializeOriginalVmReferenceValue(p,ops);else if constexpr(Guarded)return 0u;
      ops.WriteWord(p+12u,ops.ReadWord(source+12u));return p;}
    case 0x73u:{ops.WriteWord(scratch,scratch+8u);ops.WriteWord(scratch+4u,256u);ops.WriteByte(scratch+8u,0u);
      ops.CallVmStringFormatter(ops.ReadWord(ops.ReadWord(source)+52u),source,ops.ReadWord(scratch),255u);
      const auto p=ops.AllocateVmValue(16u,16u);return p?InitializeOriginalVmStringValue(p,ops.ReadWord(scratch),ops):0u;}
    default:return 0u;
  }
}
} // namespace hulk::eor::source_fields
