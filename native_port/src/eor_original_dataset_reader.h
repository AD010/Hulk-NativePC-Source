#pragma once
#include "eor_original_vm_string_storage.h"
#include <bit>

namespace hulk::eor::source_fields {
inline constexpr std::uint32_t OriginalReaderVtable=0x82072ef0u;
// USA 826C2228/826C2240 and 826D8CF0. +12 and +16 are not
// initialized by the original constructor; attachment sets both.
template<class Ops> std::uint32_t ConstructOriginalDatasetReader(std::uint32_t p,Ops& ops){
  ops.WriteWord(p+4u,0u);ops.WriteWord(p,0x82072980u);ops.WriteWord(p+8u,0u);ops.WriteWord(p,OriginalReaderVtable);return p;
}
// USA 826D8D38. Only owned, nonnull streams are closed. Ownership byte
// and other metadata survive detach; the stream slot is always cleared.
template<class Ops> void DetachOriginalDatasetReader(std::uint32_t p,Ops& ops){
  if(ops.ReadByte(p+16u)&&ops.ReadWord(p+8u)){
    const auto fs=ops.CallOriginalDisposalFileSystem();
    ops.CallOriginalDisposalCloseStream(ops.ReadWord(ops.ReadWord(fs)+8u),fs,p+8u);
  }
  ops.WriteWord(p+8u,0u);
}
// USA 826D8E70. The stream argument must survive detachment of the old
// owned stream; attaching the same owned stream is not valid.
template<class Ops> void AttachOriginalDatasetReader(std::uint32_t p,std::uint32_t stream,std::uint32_t mode,std::uint32_t pos,std::uint32_t owned,Ops& ops){
  DetachOriginalDatasetReader(p,ops);ops.WriteWord(p+12u,mode);ops.WriteWord(p+8u,stream);ops.WriteByte(p+16u,owned);
  if(stream&&ops.CallOriginalDatasetTell(ops.ReadWord(ops.ReadWord(stream)+16u),stream)!=pos){
    const auto s=ops.ReadWord(p+8u);(void)ops.CallOriginalReaderStreamSeek(ops.ReadWord(ops.ReadWord(s)+12u),s,pos,0u);
  }
}
// USA 826D8DA8. Null destination means relative seek, and the returned
// count is actual resulting position minus old position (modulo 32 bits).
template<class Ops> std::uint32_t ReadOriginalDatasetReader(std::uint32_t p,std::uint32_t dest,std::uint32_t n,Ops& ops){
  const auto s=ops.ReadWord(p+8u);if(!s)return 0u;
  if(dest)return ops.CallOriginalReaderStreamRead(ops.ReadWord(ops.ReadWord(s)+4u),s,dest,n);
  const auto pos=ops.CallOriginalDatasetTell(ops.ReadWord(ops.ReadWord(s)+16u),s);
  const auto current=ops.ReadWord(p+8u);return ops.CallOriginalReaderStreamSeek(ops.ReadWord(ops.ReadWord(current)+12u),current,n,1u)-pos;
}
// USA 826D8E48 / 826D8EF8. Virtual +8 is stream write, +16 tell.
template<class Ops> std::uint32_t WriteOriginalDatasetReader(std::uint32_t p,std::uint32_t src,std::uint32_t n,Ops& ops){
  const auto s=ops.ReadWord(p+8u);return s?ops.CallOriginalReaderStreamWrite(ops.ReadWord(ops.ReadWord(s)+8u),s,src,n):0u;
}
template<class Ops> std::uint32_t TellOriginalDatasetReader(std::uint32_t p,Ops& ops){
  const auto s=ops.ReadWord(p+8u);return s?ops.CallOriginalDatasetTell(ops.ReadWord(ops.ReadWord(s)+16u),s):0u;
}
// USA 826D8EE8: relinquish the stream without closing it.
template<class Ops> void ForgetOriginalDatasetReaderStream(std::uint32_t p,Ops& ops){ops.WriteWord(p+8u,0u);}
// USA 826D8F20 / 826D8FE8. Deleting flag bit0 selects original raw free.
template<class Ops> void DestroyOriginalDatasetReader(std::uint32_t p,Ops& ops){
  ops.WriteWord(p,OriginalReaderVtable);DetachOriginalDatasetReader(p,ops);ops.WriteWord(p,0x82072980u);
}
template<class Ops> std::uint32_t DeleteOriginalDatasetReader(std::uint32_t p,std::uint32_t flags,Ops& ops){
  DestroyOriginalDatasetReader(p,ops);if(flags&1u)ops.CallOriginalFileSystemFreeRecord(p);return p;
}
// USA 826C2660: consume through NUL even if output is truncated. Each
// byte read starts with zero, so a no-write EOF terminates. On overflow
// the source forces NUL at min(signed capacity,80)-1, not capacity-1.
// A nonnull destination requires positive capacity; null is valid only
// with nonpositive capacity. Scratch must not alias input/output.
template<class Ops,class Read> std::uint32_t ReadOriginalDatasetName(std::uint32_t reader,std::uint32_t dest,std::uint32_t capacity,std::uint32_t scratch,Ops& ops,Read read){
  const auto cap=std::bit_cast<std::int32_t>(capacity);std::uint32_t n=0u,c;
  do{ops.WriteByte(scratch,0u);read(ops.ReadWord(ops.ReadWord(reader)+8u),reader,scratch,1u);c=ops.ReadByte(scratch);
    if(std::bit_cast<std::int32_t>(n)<cap)ops.WriteByte(dest+n,c);
    ++n;
  }while(c);
  if(std::bit_cast<std::int32_t>(n)>cap&&dest)ops.WriteByte(dest+(cap<80?capacity:80u)-1u,0u);
  return n;
}
// USA 826C2700: 16-bit code units, no zero-before-read or 80-unit cap.
// Valid terminating input and complete halfword reads are required.
template<class Ops,class Read> std::uint32_t ReadOriginalDatasetWideName(std::uint32_t reader,std::uint32_t dest,std::uint32_t capacity,std::uint32_t scratch,Ops& ops,Read read){
  const auto cap=std::bit_cast<std::int32_t>(capacity);std::uint32_t n=0u,c;
  do{read(ops.ReadWord(ops.ReadWord(reader)+8u),reader,scratch,2u);c=ops.ReadHalf(scratch);
    if(std::bit_cast<std::int32_t>(n)<cap)ops.WriteHalf(dest+2u*n,c);
    ++n;
  }while(c);
  if(std::bit_cast<std::int32_t>(n)>cap)ops.WriteHalf(dest+2u*capacity-2u,0u);
  return n;
}
// USA 826C1C28 and 826C18D0. The source uses a 1024-byte temporary,
// then assigns via the recovered string allocator. Preserve truncation.
template<class Ops,class Read> std::uint32_t ReadOriginalDatasetResourceName(std::uint32_t reader,std::uint32_t slot,std::uint32_t buffer,std::uint32_t scratch,Ops& ops,Read read){
  (void)ReadOriginalDatasetName(reader,buffer,1024u,scratch,ops,read);
  std::uint32_t n=0u;while(ops.ReadByte(buffer+n))++n;
  AssignOriginalVmStringStorage(slot,buffer,n,ops);return reader;
}
} // namespace hulk::eor::source_fields
