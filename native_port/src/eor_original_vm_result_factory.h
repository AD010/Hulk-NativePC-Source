#pragma once
#include "eor_original_vm_typed_values.h"

namespace hulk::eor::source_fields {
// USA 826B2BE8. Original lfs reads zero from source constant 820005A0
// before publishing the derived vtable. Preserve that source read.
template<class Ops> std::uint32_t InitializeOriginalVmFloatDefault(std::uint32_t p,Ops& ops){
  ops.WriteWord(p+8u,0u);ops.WriteWord(p,0x820725a8u);ops.WriteWord(p+4u,1u);
  const auto zero=ops.ReadWord(0x820005a0u);
  ops.WriteWord(p,0x82000430u);ops.WriteWord(0x82ed2990u,ops.ReadWord(0x82ed2990u)+1u);
  ops.WriteWord(p+12u,zero);return p;
}
// USA 826B3AF0: no payload beyond the 12-byte base.
template<class Ops> void InitializeOriginalVmVoidDefault(std::uint32_t p,Ops& ops){
  ops.WriteWord(p+8u,0u);ops.WriteWord(p,0x820725a8u);ops.WriteWord(p+4u,1u);
  ops.WriteWord(p,0x82072630u);ops.WriteWord(0x82ed2a2cu,ops.ReadWord(0x82ed2a2cu)+1u);
}
// USA 826B37E0/826B2E90/826B33A0/826B3C78. Exact descriptor
// targets only; size and pool bucket are distinct ABI arguments.
// Unknown registered factories retain the external dispatch contract.
template<class Ops> std::uint32_t CreateOriginalScriptResultNative(std::uint32_t factory,Ops& ops){
  switch(factory){
    case 0x826b37e0u:return CreateOriginalVmByteValue(ops);
    case 0x826b2e90u:{const auto p=ops.AllocateVmValue(16u,16u);return p?InitializeOriginalVmFloatDefault(p,ops):0u;}
    case 0x826b33a0u:{const auto p=ops.AllocateVmValue(16u,16u);return p?InitializeOriginalVmScalarValue(p,false,ops):0u;}
    case 0x826b3c78u:{const auto p=ops.AllocateVmValue(12u,12u);if(p)InitializeOriginalVmVoidDefault(p,ops);return p;}
    default:return ops.CreateOriginalScriptResult(factory);
  }
}
// USA deleting destructors 821B2B98/821B2810/821B29D0/826B3D38.
// The caller must supply a live object and the selected virtual target.
// flags bit0 alone selects pool release. True means the target was handled.
template<class Ops> bool DeleteKnownOriginalScriptResult(std::uint32_t method,std::uint32_t p,std::uint32_t flags,Ops& ops){
  std::uint32_t size=16u;
  switch(method){
    case 0x821605b0u:case 0x821b2b98u:DestroyOriginalVmScalarValue(p,true,ops);break;
    case 0x8218c470u:case 0x821b29d0u:DestroyOriginalVmScalarValue(p,false,ops);break;
    case 0x821573b0u:case 0x821b2810u:
      ops.WriteWord(p,0x82000430u);ops.WriteWord(0x82ed2990u,ops.ReadWord(0x82ed2990u)-1u);ops.WriteWord(p,0x82001288u);break;
    case 0x826b3d38u:
      size=12u;ops.WriteWord(p,0x82072630u);ops.WriteWord(0x82ed2a2cu,ops.ReadWord(0x82ed2a2cu)-1u);ops.WriteWord(p,0x82001288u);break;
    default:return false;
  }
  if(flags&1u)ops.ReleaseVmValue(p,size,size);
  return true;
}
// Original virtual0 release wrappers load slot +24 dynamically, rather
// than assuming that an inherited wrapper fixes the dynamic type.
template<class Ops> void DestroyOriginalScriptResultNative(std::uint32_t method,std::uint32_t p,Ops& ops){
  switch(method){
    case 0x8212e2a0u:case 0x821b2ad8u:
    case 0x8212f330u:case 0x821b2748u:
    case 0x82116f40u:case 0x821b2910u:
    case 0x826b3b40u:{
      if(!p)return;
      const auto deleting=ops.ReadWord(ops.ReadWord(p)+24u);
      if(DeleteKnownOriginalScriptResult(deleting,p,1u,ops))return;
      // Unknown overrides must execute the original virtual0 wrapper.
      // This fallback may repeat the virtual-table reads; only known
      // deleting targets have an exact native trace.
      break;
    }
    default:break;
  }
  ops.CallOriginalScriptValueDestroy(method,p);
}
// USA 826B2028: modulo-32 reference decrement and exact zero dispatch.
// Cached void retains its manager-owned reference in normal execution.
template<class Ops> void ReleaseOriginalScriptResultNative(std::uint32_t p,Ops& ops){
  const auto count=ops.ReadWord(p+4u)-1u;ops.WriteWord(p+4u,count);
  if(!count)DestroyOriginalScriptResultNative(ops.ReadWord(ops.ReadWord(p)),p,ops);
}
} // namespace hulk::eor::source_fields
