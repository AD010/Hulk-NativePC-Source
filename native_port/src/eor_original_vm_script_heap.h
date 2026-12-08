#pragma once
#include <cstdint>

namespace hulk::eor::source_fields {
// Compose the recovered script manager with one existing OriginalVmValueHeap.
// All memory and pool traffic uses Values, including frame nodes (12/12)
// and scalar results (16/16 or 12/12). Services may execute nested calls
// through the same adapter. Values and Services must refer to the same
// initialized source address domain; no host pointer cast or extra heap.
// The caller owns serialization, disjoint frame/request scratch, and the
// original successful allocation/lifetime preconditions. Unknown factories
// and destructors must use this same allocator domain. No live hook here.
template<class Values,class Services> class OriginalVmScriptHeapOps {
  using U=std::uint32_t;
  Values& values_;
  Services& services_;
 public:
  OriginalVmScriptHeapOps(Values& values,Services& services):values_(values),services_(services){}
  OriginalVmScriptHeapOps(const OriginalVmScriptHeapOps&)=delete;
  OriginalVmScriptHeapOps& operator=(const OriginalVmScriptHeapOps&)=delete;
  U ReadByte(U a){return values_.ReadByte(a);}
  U ReadHalf(U a){return values_.ReadHalf(a);}
  U ReadWord(U a){return values_.ReadWord(a);}
  void WriteByte(U a,U v){values_.WriteByte(a,v);}
  void WriteWord(U a,U v){values_.WriteWord(a,v);}
  U AllocateVmValue(U n,U bucket){return values_.AllocateVmValue(n,bucket);}
  void ReleaseVmValue(U p,U n,U bucket){values_.ReleaseVmValue(p,n,bucket);}
  U CreateOriginalScriptResult(U factory){return services_.CreateOriginalScriptResult(factory,*this);}
  void CallOriginalScriptValueDestroy(U method,U p){services_.CallOriginalScriptValueDestroy(method,p,*this);}
  void InvokeOriginalScriptHandler(U method,U manager){services_.InvokeOriginalScriptHandler(method,manager,*this);}
  U CallOriginalScriptMetadata(U method,U owner){return services_.CallOriginalScriptMetadata(method,owner);}
  void RegisterOriginalScriptExit(U method){services_.RegisterOriginalScriptExit(method);}
  void ResetContextOwnerSlot(U slot){services_.ResetContextOwnerSlot(slot,*this);}
};
} // namespace hulk::eor::source_fields
