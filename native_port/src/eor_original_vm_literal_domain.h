#pragma once
#include "eor_original_vm_expression_dispatch.h"
#include "eor_original_vm_resource_expression.h"
#include "eor_original_vm_float_ops.h"
#include "eor_original_vm_instance_reference.h"

namespace hulk::eor::source_fields {
// Native diagnostic snapshot. Prefix is an original literal address;
// position is the source cursor at which the diagnostic was generated.
// Unsupported marks an unavailable literal factory; instance resolution
// remains separate from construction.
struct OriginalVmLiteralDiagnostic {
  std::uint32_t prefix=0,position=0;
  OriginalVmLiteralKind unsupported=OriginalVmLiteralKind::None;
};
// Guarded host composition of the verified value factories and scanner.
// 16 bytes of scratch metadata, followed by writable text scratch.
// The caller holds the domain mutex. Only fresh ownerless/unobserved
// values and exclusively owned value lists are accepted by Destroy.
// The optional owner is the separate resource-descriptor list from #81.
// Diagnostic rendering is deliberately left as source-address metadata.
template<class ValueOps,class ObserverOps,class Destroy> class GuardedVmLiteralDomain {
  using U=std::uint32_t;using K=OriginalVmLiteralKind;
  ValueOps& values_;ObserverOps& observers_;Destroy destroy_;
  U scratch_,capacity_;OriginalVmLiteralDiagnostic& diagnostic_;
 public:
  GuardedVmLiteralDomain(ValueOps& values,ObserverOps& observers,Destroy destroy,U scratch,U capacity,OriginalVmLiteralDiagnostic& diagnostic)
      :values_(values),observers_(observers),destroy_(destroy),scratch_(scratch),capacity_(capacity),diagnostic_(diagnostic){}
  U ReadWord(U p){return values_.ReadWord(p);} U ReadByte(U p){return values_.ReadByte(p);}
  void WriteWord(U p,U v){values_.WriteWord(p,v);}
  void ClearVmLiteralError(U){diagnostic_={};}
  bool VmLiteralErrorEmpty(U){return !diagnostic_.prefix&&diagnostic_.unsupported==K::None;}
  void ReportVmLiteralError(U,U prefix,U p){diagnostic_.prefix=prefix;diagnostic_.position=p;}
  U ParseVmResourceLiteral(U& p,U owner){
    WriteWord(scratch_+4u,p);
    const auto v=owner?ParseGuardedVmOwnedResourceExpression(scratch_+4u,scratch_+16u,capacity_-16u,owner,scratch_+12u,values_,observers_):
      ParseGuardedVmResourceExpression(scratch_+4u,scratch_+16u,capacity_-16u,values_,observers_);
    if(v)p=ReadWord(scratch_+4u);
    return v;
  }
  U CreateVmKeyword(K kind){
    if(kind==K::False||kind==K::True){const auto v=CreateOriginalVmByteValue(values_);if(v)values_.WriteByte(v+12u,kind==K::True?1u:0u);return v;}
    if(kind==K::Nothing)return CreateOriginalVmReferenceValue(values_);
    if(kind==K::Null||kind==K::This){
      const auto v=CreateGuardedVmInstanceReference(kind==K::This,values_);
      if(!v&&kind==K::This&&!ReadWord(0x82ed2de8u))diagnostic_.unsupported=kind;
      return v;
    }
    return 0u;
  }
  bool TryVmNumericToken(K kind,U& p,U& bits){
    WriteWord(scratch_+4u,p);
    const bool ok=kind==K::Float?ParseOriginalVmFloatToken(scratch_+4u,scratch_+8u,values_):ParseOriginalVmDecimalToken(scratch_+4u,scratch_+8u,values_);
    if(ok){p=ReadWord(scratch_+4u);bits=ReadWord(scratch_+8u);}return ok;
  }
  U CreateVmNumericLiteral(K kind,U bits){
    const auto v=kind==K::Float?CreateOriginalVmFloatValue(values_):CreateOriginalVmIntegerValue(values_);
    if(v)WriteWord(v+12u,bits);
    return v;
  }
  U CreateVmQuotedLiteral(K kind,U text,U n){
    if(kind==K::String){
      const auto v=values_.AllocateVmValue(16u,16u);if(!v)return 0u;
      InitializeOriginalVmStringValue(v,0u,values_);
      if(values_.TryAssignString(v+12u,text,n))return v;
      DeleteOriginalVmStringValue(v,1u,values_);return 0u;
    }
    if(kind!=K::Symbol||n>=capacity_-16u)return 0u;
    const auto tmp=scratch_+16u;
    for(U i=0;i<n;++i)values_.WriteByte(tmp+i,ReadByte(text+i));
    values_.WriteByte(tmp+n,0u);
    const auto v=CreateOriginalVmReferenceValue(values_);
    if(v)SetOriginalVmReferencePath(v,tmp,observers_);
    return v;
  }
  U ParseVmLiteral(U& p,U error,U owner){
    WriteWord(scratch_,p);const auto v=DispatchOriginalVmLiteral(scratch_,error,owner,*this);
    if(v)p=ReadWord(scratch_);
    return v;
  }
  bool AppendVmLiteral(U list,U value){WriteWord(scratch_+12u,value);return InsertOriginalVmPointerList(list,scratch_+12u,ReadWord(list+4u),1u,values_);}
  void DestroyVmLiteral(U value){destroy_(value);}
  void ClearVmLiteralList(U list){
    const auto base=ResolveOriginalVmPointerListToken(ReadWord(list),values_),n=ReadWord(list+4u);
    for(U i=0;i<n;++i){const auto value=ReadWord(base+4u*i);if(value)DestroyVmLiteral(value);}
    ResizeOriginalVmPointerList(list,0u,0u,values_);
  }
};
} // namespace hulk::eor::source_fields
