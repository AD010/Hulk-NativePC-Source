#pragma once
#include <cstdint>
#include <initializer_list>
#include "eor_original_vm_context.h"

namespace hulk::eor::source_fields {
// USA 826B1F48 and 826B3B00..826B3B28: base and derived VM value.
// Addresses represent original storage; no native vtable construction.
template<class Ops> std::uint32_t InitializeOriginalDefaultVmValue(std::uint32_t value,Ops& ops) {
  ops.WriteWord(value+8u,0u);
  ops.WriteWord(value,0x820725a8u);
  ops.WriteWord(value+4u,1u);
  ops.WriteWord(value,0x82072630u);
  ops.WriteWord(0x82ed2a2cu,ops.ReadWord(0x82ed2a2cu)+1u);
  return value;
}
// USA 826B3DBC..826B3E14. Original guard is not synchronized.
template<class Ops> std::uint32_t AcquireOriginalDefaultVmValue(Ops& ops) {
  constexpr std::uint32_t published=0x82ed2a30u,object=0x82ed2a38u;
  if(const auto existing=ops.ReadWord(published))return existing;
  const auto flags=ops.ReadWord(0x82ed2a48u);
  ops.WriteByte(0x82ed2a44u,1u);
  if(!(flags&1u)) {
    ops.WriteWord(0x82ed2a48u,flags|1u);
    InitializeOriginalDefaultVmValue(object,ops);
    ops.RegisterInterpreterShutdown(0x82cc0720u);
  }
  ops.WriteWord(published,object);
  return object;
}
// USA 826B3970..826B3994 and 826B39CC..826B39F4. External
// association operations retain their original ABI arguments.
template<class Ops> void ClearOriginalVmAssociation(std::uint32_t slot,Ops& ops) {
  if(const auto old=ops.ReadWord(slot)) {
    ops.RemoveVmAssociation(old,0u,slot);
    ops.WriteWord(slot,0u);
  }
}
template<class Ops> void AssignOriginalVmAssociation(std::uint32_t slot,std::uint32_t value,Ops& ops) {
  ClearOriginalVmAssociation(slot,ops);
  if(value) {
    ops.AddVmAssociation(value,0u,slot);
    ops.WriteWord(slot,value);
  }
}
// USA 825EA6DC..825EA77C. Preserve field write order, including
// the reload of +24 after default-value acquisition and association clear.
// Float constants read at 820005D0 and 820005A0 are exact FP32 -1 and +0.
template<class Ops> std::uint32_t InitializeOriginalVmContext(std::uint32_t vm,Ops& ops) {
  for(const unsigned off: {11444u,11456u,11484u,11492u,11488u,0u})ops.WriteWord(vm+off,0u);
  ops.WriteByte(vm+4u,0u);
  for(const unsigned off: {24u,28u,40u})ops.WriteWord(vm+off,0u);
  ops.WriteByte(vm+5u,0u);
  for(const unsigned off: {11448u,32u,36u,11452u,48u,44u})ops.WriteWord(vm+off,0u);
  ops.WriteWord(vm+11460u,AcquireOriginalDefaultVmValue(ops));
  AssignOriginalVmAssociation(vm+11456u,0u,ops);
  const auto offset=ops.ReadWord(vm+24u);
  ops.WriteWord(vm+11464u,0u);
  ops.WriteByte(vm+offset+6u,0u);
  ops.WriteWord(vm+11468u,0xbf800000u);
  ops.WriteWord(vm+11480u,0u);
  ops.WriteWord(vm+11472u,0u);
  ops.WriteWord(vm+11476u,0xffffffffu);
  return vm;
}
// Use the existing source singleton publication with actual initializer
// instead of the earlier external InitializeInterpreter test boundary.
template<class Ops> std::uint32_t AcquireOriginalInitializedVm(Ops& ops) {
  return AcquireOriginalEventInterpreterWithInitializer(ops,[&](std::uint32_t vm){
    InitializeOriginalVmContext(vm,ops);
  });
}
} // namespace hulk::eor::source_fields
