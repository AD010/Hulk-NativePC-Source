#pragma once
#include <cstdint>

namespace hulk::eor::source_fields {
// USA 82740830, bounded string stream only (flags 0x42 or 0x62).
// No file I/O branch: the string flag selects ERANGE and the error bit.
template<class Ops> std::uint32_t OriginalVmStringOverflow(std::uint32_t stream,Ops& ops){
  ops.WriteWord(ops.VmFormatErrnoAddress(),34u);
  ops.WriteWord(stream+12u,ops.ReadWord(stream+12u)|32u);
  return 0xffffffffu;
}
// 82740A00: count-only stream skips the decrement; buffered output
// decrements first, then writes the byte and advances the cursor.
// Valid bounded string stream, nonaliasing counter and output buffer.
template<class Ops> void EmitOriginalVmFormatByte(std::uint32_t byte,std::uint32_t stream,std::uint32_t count,Ops& ops){
  if(!(ops.ReadWord(stream+12u)&64u)||ops.ReadWord(stream+8u)){
    const auto remaining=ops.ReadWord(stream+4u)-1u;ops.WriteWord(stream+4u,remaining);
    if(remaining&0x80000000u){OriginalVmStringOverflow(stream,ops);ops.WriteWord(count,0xffffffffu);return;}
    ops.WriteByte(ops.ReadWord(stream),byte&255u);ops.WriteWord(stream,ops.ReadWord(stream)+1u);
  }
  ops.WriteWord(count,ops.ReadWord(count)+1u);
}
// 82740A98: signed positive repeat count, stop on failed emission.
template<class Ops> void RepeatOriginalVmFormatByte(std::uint32_t byte,std::uint32_t length,std::uint32_t stream,std::uint32_t count,Ops& ops){
  while(length&&!(length&0x80000000u)){
    --length;EmitOriginalVmFormatByte(byte,stream,count,ops);
    if(ops.ReadWord(count)==0xffffffffu)return;
  }
}
// 82740AE8: count-only path adds length directly, even for negative
// lengths. In string mode the sole overflow error is 34, not 42;
// the original file-output '?' retry branch cannot be reached here.
template<class Ops> void EmitOriginalVmFormatSpan(std::uint32_t text,std::uint32_t length,std::uint32_t stream,std::uint32_t count,Ops& ops){
  if((ops.ReadWord(stream+12u)&64u)&&!ops.ReadWord(stream+8u)){ops.WriteWord(count,ops.ReadWord(count)+length);return;}
  while(length&&!(length&0x80000000u)){
    --length;EmitOriginalVmFormatByte(ops.ReadByte(text++),stream,count,ops);
    if(ops.ReadWord(count)==0xffffffffu)return;
  }
}
// 82740B80/BA0/BC0: align argument cursor to 8 and advance before
// reading the right-justified big-endian word, doubleword or halfword.
template<class Ops> std::uint32_t TakeOriginalVmFormatArgWord(std::uint32_t cursor,Ops& ops){
  const auto next=((ops.ReadWord(cursor)+7u)&~7u)+8u;ops.WriteWord(cursor,next);return ops.ReadWord(next-4u);
}
template<class Ops> std::uint64_t TakeOriginalVmFormatArgDouble(std::uint32_t cursor,Ops& ops){
  const auto next=((ops.ReadWord(cursor)+7u)&~7u)+8u;ops.WriteWord(cursor,next);return (std::uint64_t{ops.ReadWord(next-8u)}<<32u)|ops.ReadWord(next-4u);
}
template<class Ops> std::uint32_t TakeOriginalVmFormatArgHalf(std::uint32_t cursor,Ops& ops){
  const auto next=((ops.ReadWord(cursor)+7u)&~7u)+8u;ops.WriteWord(cursor,next);return ops.ReadHalf(next-2u);
}
} // namespace hulk::eor::source_fields
