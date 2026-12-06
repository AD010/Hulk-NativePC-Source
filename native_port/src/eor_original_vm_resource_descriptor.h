#pragma once
#include "eor_original_vm_resource_reference.h"
#include "eor_original_vm_string_storage.h"
#include <bit>

namespace hulk::eor::source_fields {
// USA 826CD330/826CD348: standalone eight-byte descriptor, NOT a VM value.
// Original factory requires successful allocation after a recognized name.
template<class Ops> void InitializeOriginalVmResourceDescriptor(std::uint32_t p,Ops& ops){
  ops.WriteWord(p,kOriginalEmptyString);
}
template<class Ops> std::uint32_t CreateOriginalVmResourceDescriptor(std::uint32_t text,std::uint32_t category,Ops& ops){
  const auto index=FindOriginalVmResourceCategory(category,ops);
  if(index==kOriginalVmResourceCategoryCount)return 0u;
  const auto p=ops.AllocateVmValue(8u,8u);
  if(p)InitializeOriginalVmResourceDescriptor(p,ops);
  AssignOriginalVmString(p,text,ops);ops.WriteWord(p+4u,index);return p;
}
// Observed cleanup 826EC630..826EC644, when no external owner takes it.
template<class Ops> void ReleaseOriginalVmResourceDescriptor(std::uint32_t p,Ops& ops){
  ClearOriginalVmStringStorage(p,ops);ops.ReleaseVmValue(p,8u,8u);
}
// Deliberate native failure policy. Valid stable readable source strings;
// returned token is an exclusively owned descriptor, not a value object.
template<class Ops> std::uint32_t CreateGuardedVmResourceDescriptor(std::uint32_t text,std::uint32_t category,Ops& ops){
  if(!category)return 0u;
  const auto index=FindOriginalVmResourceCategory(category,ops);
  if(index==kOriginalVmResourceCategoryCount)return 0u;
  const auto p=ops.AllocateVmValue(8u,8u);if(!p)return 0u;
  InitializeOriginalVmResourceDescriptor(p,ops);
  std::uint32_t length=0;if(text)while(ops.ReadByte(text+length))++length;
  if(!ops.TryAssignString(p,text,length)){ReleaseOriginalVmResourceDescriptor(p,ops);return 0u;}
  ops.WriteWord(p+4u,index);return p;
}
// 826C23C8/826C2440: write one code unit per virtual call, including NUL.
// 826C2660/826C2700: consume all units even if destination is truncated.
// Return count includes NUL. Synchronous complete callback transfers;
// valid input/scratch, signed representable unit count. Byte reader zeros
// scratch before each read, halfword reader does not. Positive capacity
// required when destination is nonnull (original may otherwise write
// before buffer). Null destination with capacity zero is discard mode for narrow only.
template<bool Wide,class Ops> std::uint32_t WriteOriginalVmArchiveText(std::uint32_t archive,std::uint32_t text,std::uint32_t scratch,Ops& ops){
  constexpr std::uint32_t width=Wide?2u:1u;std::uint32_t n=0,c;
  do{
    if constexpr(Wide){c=ops.ReadHalf(text+n*width);ops.WriteHalf(scratch,c);}
    else{c=ops.ReadByte(text+n);ops.WriteByte(scratch,c);}
    ops.CallVmArchiveWrite(ops.ReadWord(ops.ReadWord(archive)+12u),archive,scratch,width);++n;
  }while(c);
  return n;
}
template<bool Wide,class Ops> std::uint32_t ReadOriginalVmArchiveText(std::uint32_t archive,std::uint32_t text,std::uint32_t capacity,std::uint32_t scratch,Ops& ops){
  constexpr std::uint32_t width=Wide?2u:1u;std::uint32_t n=0,c;
  do{
    if constexpr(!Wide)ops.WriteByte(scratch,0u);
    ops.CallVmArchiveRead(ops.ReadWord(ops.ReadWord(archive)+8u),archive,scratch,width);
    if constexpr(Wide)c=ops.ReadHalf(scratch);else c=ops.ReadByte(scratch);
    if(n<capacity){if constexpr(Wide)ops.WriteHalf(text+n*width,c);else ops.WriteByte(text+n,c);}
    ++n;
  }while(c);
  if(n>capacity&&text){
    // Original narrow reader chooses min(capacity,80), not capacity.
    // Preserve that exact legacy behavior; callers must provide storage
    // for this index. The wide reader instead uses the actual capacity.
    const auto end=Wide?capacity:(capacity>80u?80u:capacity);
    if constexpr(Wide)ops.WriteHalf(text+(end-1u)*width,0u);else ops.WriteByte(text+end-1u,0u);
  }
  return n;
}
} // namespace hulk::eor::source_fields
