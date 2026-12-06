#pragma once
#include <array>
#include <bit>
#include <cstdint>

namespace hulk::eor::source_fields {
// USA 827376F8 installs the CRT floating-point dispatch table. The
// static image contains ten fatal-handler entries, not usable formatters.
// Call before exposing this source-address table to readers.
inline constexpr std::array<std::uint32_t,10> kOriginalVmFloatDispatch{
  0x827407b8u,0x8273fb48u,0x8273faf0u,0x8273fb40u,0x8273fa70u,
  0x827407b8u,0x82740768u,0x8273fa90u,0x8273f9b8u,0x8273f918u};
template<class Ops> void InitializeOriginalVmFloatDispatch(Ops& ops){
  for(std::uint32_t i=0;i<kOriginalVmFloatDispatch.size();++i)
    ops.WriteWord(0x82e32ab0u+4u*i,kOriginalVmFloatDispatch[i]);
}
// 8274ED38: decimal digit rounding after binary-to-decimal conversion.
// Record +4 is signed decimal position, +12 points to NUL-terminated
// decimal digits. Valid disjoint readable digits/record and writable
// buffer; requested count and addresses must be representable.
// The original uses a leading carry digit, half-up rounding and moves
// away that leading digit unless it becomes '1'. Not a dtoa algorithm.
template<class Ops> std::uint32_t RoundOriginalVmDecimalDigits(std::uint32_t buffer,
    std::uint32_t capacity,std::int32_t digits,std::uint32_t record,Ops& ops){
  auto text=ops.ReadWord(record+12u);
  const auto invalid=[&](std::uint32_t e){ops.WriteWord(ops.VmFormatErrnoAddress(),e);ops.VmFormatInvalidParameter();return e;};
  if(!buffer||!capacity)return invalid(22u);
  ops.WriteByte(buffer,0u);
  if(capacity<=static_cast<std::uint32_t>(digits>0?digits:0)+1u)return invalid(34u);
  ops.WriteByte(buffer,48u);auto out=buffer+1u;
  for(;digits>0;--digits){const auto c=ops.ReadByte(text);ops.WriteByte(out++,c?c:48u);if(c)++text;}
  ops.WriteByte(out,0u);
  if(digits>=0&&ops.ReadByte(text)>=53u){
    auto p=out-1u;
    while(ops.ReadByte(p)==57u){ops.WriteByte(p,48u);--p;}
    ops.WriteByte(p,ops.ReadByte(p)+1u);
  }
  if(ops.ReadByte(buffer)==49u)ops.WriteWord(record+4u,ops.ReadWord(record+4u)+1u);
  else{std::uint32_t n=0;while(ops.ReadByte(buffer+1u+n))++n;ops.MoveVmFormatBytes(buffer,buffer+1u,n+1u);}
  return 0u;
}
// 82740340 fixed-point layout, r7=0 (as used by 82740518).
// Caller has already rounded the digits and provided sufficient storage
// for sign, decimal separator and zero fill. Nonnegative precision,
// bounded decimal position, well-formed digits; no generic CRT safety
// or special-value claim. The locale's first separator byte is read
// through the original indirections. Other r7 modes not implemented.
template<class Ops> std::uint32_t AssembleOriginalVmFixedDigits(std::uint32_t buffer,
    std::uint32_t capacity,std::int32_t precision,std::uint32_t record,Ops& ops){
  if(!buffer||!capacity){ops.WriteWord(ops.VmFormatErrnoAddress(),22u);ops.VmFormatInvalidParameter();return 22u;}
  auto start=buffer;
  if(ops.ReadWord(record)==45u){ops.WriteByte(buffer,45u);++start;}
  const auto position=std::bit_cast<std::int32_t>(ops.ReadWord(record+4u));
  const auto length=[&](std::uint32_t p){std::uint32_t n=0;while(ops.ReadByte(p+n))++n;return n;};
  std::uint32_t point;
  if(position<=0){point=start+1u;ops.MoveVmFormatBytes(point,start,length(start)+1u);ops.WriteByte(start,48u);}
  else point=start+static_cast<std::uint32_t>(position);
  if(precision>0){
    const auto fraction=point+1u;ops.MoveVmFormatBytes(fraction,point,length(point)+1u);
    ops.WriteByte(point,ops.ReadByte(ops.ReadWord(ops.ReadWord(0x82e33254u))));
    if(position<0){const auto zeros=static_cast<std::uint32_t>(precision)<0u-static_cast<std::uint32_t>(position)?static_cast<std::uint32_t>(precision):0u-static_cast<std::uint32_t>(position);
      if(zeros)ops.MoveVmFormatBytes(fraction+zeros,fraction,length(fraction)+1u);
      ops.FillVmFormatBytes(fraction,48u,zeros);
    }
  }
  return 0u;
}
} // namespace hulk::eor::source_fields
