#pragma once
#include <cstdint>

namespace hulk::eor::source_fields {
inline constexpr std::uint32_t kOriginalEmptyString = 0x82ed2df2u;
// USA 826C112C..826C114C and 826C11E8..826C1208. Bit 1
// takes precedence over bit 0; an untagged token is indirect.
template<class Ops> std::uint32_t ResolveOriginalVmString(std::uint32_t token,Ops& ops) {
  if(token&2u)return token;
  if(token&1u)return token&~1u;
  return ops.ReadWord(token);
}
// USA 826C117C..826C11C8. The empty sentinel is never released.
// Pool headers store the size as an unsigned big-endian halfword.
template<class Ops> void ClearOriginalVmStringStorage(std::uint32_t slot,Ops& ops) {
  const auto token=ops.ReadWord(slot);
  if(token!=kOriginalEmptyString) {
    if(token&2u) {
      const auto base=token-2u;
      const std::uint32_t size=ops.ReadHalf(base);
      ops.ReleaseVmStringPool(base,size,size%53u);
    } else ops.ReleaseVmStringHeap(token);
  }
  ops.WriteWord(slot,kOriginalEmptyString);
}
// USA 826C10D4..826C114C. Size includes NUL. A positive size
// up to 126 uses the pool; larger requests use the separate heap.
// Successful pool allocation and correctly tagged storage are preconditions.
template<class Ops> std::uint32_t AllocateOriginalVmStringStorage(std::uint32_t slot,
    std::uint32_t size,Ops& ops) {
  if(size!=0u && !(size&0x80000000u)) {
    if(size<=126u) {
      const auto rounded=(size+9u)&~7u;
      const auto base=ops.AllocateVmStringPool(rounded,rounded%53u);
      ops.WriteHalf(base,rounded);
      ops.WriteWord(slot,base+2u);
    } else ops.WriteWord(slot,ops.AllocateVmStringHeap(0u,0u,size));
  }
  return ResolveOriginalVmString(ops.ReadWord(slot),ops);
}
// USA 826C1884..826C18C4. Clear first, then copy exactly length
// bytes, append NUL. Source must survive the clear (original contract).
// CopyVmStringBytes represents original 82737FD0, not an overlap-safe promise.
template<class Ops> void AssignOriginalVmStringStorage(std::uint32_t slot,
    std::uint32_t text,std::uint32_t length,Ops& ops) {
  ClearOriginalVmStringStorage(slot,ops);
  if(length!=0u && !(length&0x80000000u) && text) {
    const auto dst=AllocateOriginalVmStringStorage(slot,length+1u,ops);
    ops.CopyVmStringBytes(dst,text,length);
    ops.WriteByte(dst+length,0u);
  }
}
// USA 826B36A0 tail-calls 82739660 (bounded byte copy with zero
// padding). Source byte is truth-tested; no forced NUL on truncation.
template<class Ops> std::uint32_t FormatOriginalVmByteValue(std::uint32_t value,
    std::uint32_t buffer,std::uint32_t limit,Ops& ops) {
  const std::uint32_t text=ops.ReadByte(value+12u)?0x82000654u:0x820474f4u;
  for(std::uint32_t i=0;i<limit;++i) {
    const auto byte=ops.ReadByte(text+i);
    ops.WriteByte(buffer+i,byte);
    if(!byte) {
      for(++i;i<limit;++i)ops.WriteByte(buffer+i,0u);
      break;
    }
  }
  return buffer;
}
} // namespace hulk::eor::source_fields
