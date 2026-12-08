#pragma once
#include "eor_original_vm_context_input_builders.h"
#include "eor_original_movement_basis.h"
#include <initializer_list>

namespace hulk::eor::source_fields {
// USA 8260B3F8. The first matching binding whose output is outside the
// open epsilon interval wins. The original stops on equality as well,
// and on unordered values; preserve the individual comparisons.
// Device and output pointers must be live. Virtual24 writes three words.
template<class Ops> void QueryOriginalInputAxes(std::uint32_t device,std::uint32_t type,std::uint32_t mode,
    std::uint32_t x,std::uint32_t y,std::uint32_t z,Ops& ops){
  const auto table=ops.ReadWord(device);
  if(ops.ReadWord(table+80u)==device&&(type&0x20000000u)){
    if(auto entry=ops.ReadWord(table+88u)){
      const auto lower=std::bit_cast<float>(ops.ReadWord(0x82068e1cu));
      const auto upper=std::bit_cast<float>(ops.ReadWord(0x820470ccu));
      for(;entry;entry=ops.ReadWord(entry+8u)){
        if(const auto binding=FindOriginalInputBinding(entry,type,ops)){
          ops.CallOriginalInputAxes(ops.ReadWord(ops.ReadWord(binding)+24u),binding,mode,x,y,z);
          for(auto a:{x,y,z}){
            const auto value=std::bit_cast<float>(ops.ReadWord(a));
            if(!(value<upper)||!(value>lower))return;
          }
        }
      }
    }
  }
  const auto zero=ops.ReadWord(0x820005a0u);
  ops.WriteWord(x,zero);ops.WriteWord(y,zero);ops.WriteWord(z,zero);
}
// USA 8229CE78. Private raw scratch is three live disjoint words.
// Device must be valid (the original dereferences it unconditionally).
// 8229CAE0 uses recovered matrix/configuration operations; outputs
// are pointers and may be incremented by the transform.
template<class Ops> void ReadOriginalMovementAxes(std::uint32_t input,std::uint32_t mode,
    std::uint32_t x,std::uint32_t y,std::uint32_t z,std::uint32_t raw,Ops& ops){
  const auto slot=ops.ReadWord(0x82e522f8u),zero=ops.ReadWord(0x820005a0u);
  ops.WriteWord(raw+8u,zero);ops.WriteWord(raw+4u,zero);ops.WriteWord(raw,zero);
  const auto device=ReadOriginalInputDevice(ops.ReadWord(0x82e72678u),slot,ops);
  QueryOriginalInputAxes(device,0x60000001u,mode,raw+8u,raw+4u,raw,ops);
  TransformOriginalMovementAxesNative(input+(mode?144u:16u),raw+8u,raw+4u,raw,x,y,z,ops);
}
} // namespace hulk::eor::source_fields
