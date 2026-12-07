#pragma once
#include "eor_original_vm_instance_path.h"

namespace hulk::eor::source_fields {
// USA 826BCAC8. Compare a live path slot with the chain produced by
// 826BC500, not the distinct assignment grammar at 826BC190. Even
// an allocation failure in temporary parsing is skipped as in PPC.
// temporary and scratch are distinct caller-owned words, disjoint from
// the source slot, nodes, and stable readable NUL-terminated text.
// Temporary allocations are released even when the comparison fails.
template<class Ops> bool EqualOriginalVmInstancePathText(std::uint32_t slot,std::uint32_t text,std::uint32_t temporary,std::uint32_t scratch,Ops& ops){
  ops.WriteWord(temporary,0u);
  ParseOriginalVmInstancePath(temporary,text,scratch,ops);
  bool equal=CountOriginalVmInstanceNodes(slot,ops)==CountOriginalVmInstanceNodes(temporary,ops);
  if(equal){
    auto a=ops.ReadWord(slot),b=ops.ReadWord(temporary);
    while(a){if(ops.ReadWord(a)!=ops.ReadWord(b)){equal=false;break;}a=ops.ReadWord(a+8u);b=ops.ReadWord(b+8u);}
  }
  ClearOriginalVmInstanceNodes(temporary,ops);return equal;
}
} // namespace hulk::eor::source_fields
