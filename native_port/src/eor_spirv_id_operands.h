#pragma once
#include <algorithm>
#include <cstdint>
#include <span>

namespace hulk::eor::aot {
// Conservative pointer-use guard for validated SPIR-V instruction words.
// A literal is not an ID, even when its integer value equals a variable ID.
// Only skip operand positions whose grammar is fixed. Unknown opcodes and
// optional operands of context-dependent instructions remain conservative.
inline bool SpirvInstructionMayReferenceId(std::span<const uint32_t> w,uint32_t id) {
  if(w.empty() || (w[0]>>16u)!=w.size())return true;
  const auto contains=[&](size_t first,size_t end) {
    return std::find(w.begin()+first,w.begin()+end,id)!=w.begin()+end;
  };
  switch(w[0]&65535u) {
    case 79u: // OpVectorShuffle: trailing component literals
      return w.size()<6u || contains(1,5);
    case 81u: // OpCompositeExtract: trailing index literals
      return w.size()<5u || contains(1,4);
    case 82u: // OpCompositeInsert: trailing index literals
      return w.size()<6u || contains(1,5);
    case 12u: // OpExtInst: instruction number, not an ID
      return w.size()<5u || contains(1,4) || contains(5,w.size());
    case 54u: // OpFunction: Function Control is a literal mask
      return w.size()!=5u || contains(1,3) || contains(4,5);
    case 247u: // OpSelectionMerge: Selection Control is a literal mask
      return w.size()!=3u || w[1]==id;
    case 250u: // OpBranchConditional: optional literal branch weights
      return (w.size()!=4u && w.size()!=6u) || contains(1,4);
    default:
      return contains(1,w.size());
  }
}
} // namespace hulk::eor::aot
