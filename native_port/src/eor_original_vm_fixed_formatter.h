#pragma once
#include "eor_original_vm_extended_decimal.h"
#include "eor_original_vm_finite_scale.h"
#include "eor_original_vm_decimal_format.h"

namespace hulk::eor::source_fields {
// USA 8274EFA8: 17 significant digits, then publish result, sign,
// decimal position, copy the digit string and publish its address.
// Scratch is 46 writable bytes: binary64 at +0, extended at +8,
// packed decimal record at +20. Output record and 22-byte text are
// disjoint from scratch and each other. Successful original copy only.
template<class Ops> bool BuildOriginalVmDecimalRecord(std::uint64_t bits,
    std::uint32_t record,std::uint32_t text,std::uint32_t scratch,Ops& ops){
  ops.WriteWord(scratch,static_cast<std::uint32_t>(bits>>32u));
  ops.WriteWord(scratch+4u,static_cast<std::uint32_t>(bits));
  const auto ext=scratch+8u,packed=scratch+20u;
  ExtendOriginalVmBinary64(ext,scratch,ops);
  const auto sign_exp=ops.ReadHalf(ext);std::uint32_t result=1u;
  if(!BuildOriginalVmSpecialDigits(ext,packed,result,ops)){
    const OriginalVmExtended80 input{sign_exp&0x7fffu,ops.ReadWord(ext+2u),ops.ReadWord(ext+6u),0u};
    if(!BuildOriginalVmFiniteDigits(input,17,false,(sign_exp&0x8000u)!=0u,packed,ops))return false;
  }
  ops.WriteWord(record+8u,result);
  ops.WriteWord(record,ops.ReadByte(packed+2u));
  ops.WriteWord(record+4u,static_cast<std::uint32_t>(std::bit_cast<std::int16_t>(static_cast<std::uint16_t>(ops.ReadHalf(packed)))));
  const auto n=ops.ReadByte(packed+3u);
  for(std::uint32_t i=0;i<=n;++i)ops.WriteByte(text+i,ops.ReadByte(packed+4u+i));
  ops.WriteWord(record+12u,text);return true;
}
// 82740518, valid large destination, precision 0..3 and r7=0 only.
// Original uses 17 digits before rounding; retain that double rounding.
// 86 bytes scratch (46 above, 16 at +48, 22 at +64); destination
// capacity >= 320 fits every binary64, including the sign and carry.
// This deliberate host precondition excludes original small-buffer and
// invalid-parameter branches. No claim of full printf or locale ABI.
template<class Ops> bool FormatOriginalVmFixedBinary64(std::uint64_t bits,
    std::uint32_t buffer,std::uint32_t capacity,std::int32_t precision,
    std::uint32_t scratch,Ops& ops){
  if(!buffer||capacity<320u||precision<0||precision>3)return false;
  const auto record=scratch+48u,text=scratch+64u;
  if(!BuildOriginalVmDecimalRecord(bits,record,text,scratch,ops))return false;
  const auto negative=ops.ReadWord(record)==45u?1u:0u;
  const auto position=std::bit_cast<std::int32_t>(ops.ReadWord(record+4u));
  if(RoundOriginalVmDecimalDigits(buffer+negative,capacity-negative,position+precision,record,ops)){
    ops.WriteByte(buffer,0u);return false;
  }
  return AssembleOriginalVmFixedDigits(buffer,capacity,precision,record,ops)==0u;
}
} // namespace hulk::eor::source_fields
