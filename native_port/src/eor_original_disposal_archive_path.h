#pragma once
#include <cstdint>

namespace hulk::eor::source_fields {
inline constexpr std::uint32_t OriginalArchiveEmptyPath=0x82ed35e0u;
// Distinct raw string storage (not the VM tagged small-string representation).
// Source strings are NUL-terminated, live and nonoverlapping during copy.
template<class Ops> std::uint32_t OriginalArchivePathLength(std::uint32_t text,Ops& ops){
  std::uint32_t n=0;while(ops.ReadByte(text+n))++n;return n;
}
template<class Ops> void ReleaseOriginalArchivePath(std::uint32_t p,Ops& ops){
  if(p!=OriginalArchiveEmptyPath)ops.CallOriginalArchivePathFree(p);
}
// 826CEDD8: allocate and initialize a new string without freeing the slot.
template<class Ops> void ConstructOriginalArchivePath(std::uint32_t slot,std::uint32_t text,std::uint32_t n,Ops& ops){
  const auto dst=n?ops.CallOriginalArchivePathAllocate(n+1u):0u;
  if(dst){for(std::uint32_t i=0;i<n;++i)ops.WriteByte(dst+i,ops.ReadByte(text+i));ops.WriteByte(dst+n,0u);}
  ops.WriteWord(slot,dst?dst:OriginalArchiveEmptyPath);
}
// 826CF650: same length updates in place, other lengths replace and free.
template<class Ops> void AssignOriginalArchivePath(std::uint32_t slot,std::uint32_t text,Ops& ops){
  const auto n=text?OriginalArchivePathLength(text,ops):0u,old=ops.ReadWord(slot);
  if(OriginalArchivePathLength(old,ops)==n){for(std::uint32_t i=0;i<n;++i)ops.WriteByte(old+i,ops.ReadByte(text+i));return;}
  ConstructOriginalArchivePath(slot,text,n,ops);ReleaseOriginalArchivePath(old,ops);
}
// 826CF498: concatenate two live strings into fresh storage. The original
// copies the second string's terminating NUL (second must be non-null).
template<class Ops> void ConcatOriginalArchivePath(std::uint32_t slot,std::uint32_t first,std::uint32_t second,Ops& ops){
  const auto a=first?OriginalArchivePathLength(first,ops):0u,b=OriginalArchivePathLength(second,ops);
  const auto dst=a+b?ops.CallOriginalArchivePathAllocate(a+b+1u):0u;
  if(dst){for(std::uint32_t i=0;i<a;++i)ops.WriteByte(dst+i,ops.ReadByte(first+i));for(std::uint32_t i=0;i<=b;++i)ops.WriteByte(dst+a+i,ops.ReadByte(second+i));}
  ops.WriteWord(slot,dst?dst:OriginalArchiveEmptyPath);
}
// 826CEE68: ASCII only; high bytes are not changed.
template<class Ops> void UppercaseOriginalArchivePath(std::uint32_t slot,Ops& ops){
  for(auto p=ops.ReadWord(slot);; ++p){const auto c=ops.ReadByte(p);if(!c)break;if(c>=97u&&c<=122u)ops.WriteByte(p,c-32u);}
}
// 826CFCF8: construct a copy, then put NUL at the requested offset.
// The offset must be inside the original allocation; allocation must succeed.
template<class Ops> void TruncateOriginalArchivePathCopy(std::uint32_t dst,std::uint32_t src,std::uint32_t length,Ops& ops){
  const auto text=ops.ReadWord(src);ConstructOriginalArchivePath(dst,text,OriginalArchivePathLength(text,ops),ops);ops.WriteByte(ops.ReadWord(dst)+length,0u);
}
// 826AFA40 / 826AF738: the original formatter uses "%d". Format into
// the caller's 32-byte source scratch and retain its last-byte NUL store.
template<class Ops> void FormatOriginalArchiveMode(std::uint32_t buffer,std::uint32_t mode,Ops& ops){
  const bool negative=(mode&0x80000000u)!=0u;auto magnitude=negative?0u-mode:mode;
  std::uint32_t digits[10],n=0;do{digits[n++]=magnitude%10u;magnitude/=10u;}while(magnitude);
  auto p=buffer;if(negative)ops.WriteByte(p++,45u);while(n)ops.WriteByte(p++,48u+digits[--n]);ops.WriteByte(p,0u);ops.WriteByte(buffer+31u,0u);
}
inline constexpr bool OriginalArchiveModeFits(std::uint32_t mode) noexcept {
  const bool negative=(mode&0x80000000u)!=0u;
  return negative?(0u-mode)<=9999999u:mode<=99999999u;
}
// 825B6710. scratch is exclusive 224-byte source-width stack-equivalent
// storage. Normal mode suffix must fit eight characters; a longer signed
// decimal is outside the original valid domain (negative truncate offset).
// Successful allocations required for the truncation branch. Prefix is a
// live NUL-terminated string, and must survive assignment of archive+8.
// Returns false for the out-of-domain suffix without mutating archive.
template<class Ops> bool ReconfigureOriginalDisposalArchive(std::uint32_t archive,std::uint32_t base,std::uint32_t scratch,Ops& ops){
  const auto mode=ops.ReadWord(archive+20u),slot=archive+8u;
  if(!mode){AssignOriginalArchivePath(slot,ops.ReadWord(archive+12u),ops);ops.WriteWord(archive+16u,ops.ReadWord(archive+20u));return true;}
  const auto numeric=scratch+104u,joined=scratch+152u,tmp=scratch+84u,prefix=scratch+80u,append=scratch+88u;
  if(!OriginalArchiveModeFits(mode))return false;
  AssignOriginalArchivePath(slot,base,ops);
  FormatOriginalArchiveMode(numeric,ops.ReadWord(archive+20u),ops);
  const auto digits=OriginalArchivePathLength(numeric,ops);
  const auto length=OriginalArchivePathLength(ops.ReadWord(slot),ops);
  if(length+digits>8u){TruncateOriginalArchivePathCopy(tmp,slot,8u-digits,ops);AssignOriginalArchivePath(slot,ops.ReadWord(tmp),ops);ReleaseOriginalArchivePath(ops.ReadWord(tmp),ops);}
  // 826B0530/826AFB10 join numeric suffix and literal ".arc" in 32 bytes.
  for(std::uint32_t i=0;i<digits;++i)ops.WriteByte(joined+i,ops.ReadByte(numeric+i));
  for(std::uint32_t i=0;i<5u;++i)ops.WriteByte(joined+digits+i,ops.ReadByte(0x82063468u+i));
  ops.WriteByte(joined+31u,0u);
  ConcatOriginalArchivePath(append,ops.ReadWord(slot),joined,ops);AssignOriginalArchivePath(slot,ops.ReadWord(append),ops);ReleaseOriginalArchivePath(ops.ReadWord(append),ops);
  UppercaseOriginalArchivePath(slot,ops);
  ConcatOriginalArchivePath(prefix,ops.ReadWord(archive+4u),ops.ReadWord(slot),ops);AssignOriginalArchivePath(slot,ops.ReadWord(prefix),ops);ReleaseOriginalArchivePath(ops.ReadWord(prefix),ops);
  ops.WriteWord(archive+16u,ops.ReadWord(archive+20u));return true;
}
} // namespace hulk::eor::source_fields
