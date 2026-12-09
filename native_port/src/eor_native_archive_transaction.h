#pragma once
#include "eor_original_disposal_archive_stream.h"
#include <array>
#include <bit>
#include <charconv>
#include <cstddef>

namespace hulk::eor::source_fields {
// Native counterpart of 825B6710: build the final path before touching the
// archive or closing its stream. The source's ASCII case conversion applies
// only to the stem/suffix, not the directory prefix. One raw allocation,
// no temporary heap strings. Invalid/empty/overlong paths return zero.
template<class Ops> std::uint32_t PrepareNativeArchivePath(std::uint32_t archive,std::uint32_t base,std::uint32_t mode,Ops& ops){
  using U=std::uint32_t;
  if(!OriginalArchiveModeFits(mode))return 0u;
  std::array<unsigned char,260> text{},stem{};U size=0u;
  auto read=[&](U p,auto& dest,U& n){
    n=0u;if(!p)return true;
    for(;n<dest.size();++n){if(p>0xffffffffu-n)return false;auto b=ops.ReadSpan(p+n,1u);if(b.size()!=1u)return false;auto c=std::to_integer<unsigned char>(b[0]);if(!c)return true;dest[n]=c;}
    return false;
  };
  if(!mode){if(!read(ops.ReadWord(archive+12u),text,size))return 0u;}
  else{
    U n=0u;if(!read(ops.ReadWord(archive+4u),text,size)||!read(base,stem,n))return 0u;
    char digits[12];auto result=std::to_chars(digits,digits+sizeof digits,std::bit_cast<std::int32_t>(mode));
    if(result.ec!=std::errc{})return 0u;
    const U count=static_cast<U>(result.ptr-digits);if(count>8u)return 0u;
    n=n<8u-count?n:8u-count;
    if(size+n+count+4u>=text.size())return 0u;
    auto append=[&](unsigned char c){text[size++]=c>=97u&&c<=122u?static_cast<unsigned char>(c-32u):c;};
    for(U i=0;i<n;++i)append(stem[i]);
    for(U i=0;i<count;++i)append(static_cast<unsigned char>(digits[i]));
    U ext=0u;if(!read(0x82063468u,stem,ext)||ext!=4u)return 0u;
    for(U i=0;i<ext;++i)append(stem[i]);
  }
  if(!size)return 0u;
  const auto p=ops.CallOriginalArchivePathAllocate(size+1u);if(!p)return 0u;
  for(U i=0;i<size;++i){ops.WriteByte(p+i,text[i]);}ops.WriteByte(p+size,0u);return p;
}
// Native-only archive replacement. Open into an exclusive four-byte scratch
// slot before retiring the old stream/path. Failed opens preserve archive
// fields and ownership; successful opens may briefly own two handles. The
// worker's exclusive-open gate must exclude all external archive operations.
// Filesystem/allocator callbacks must be nonthrowing for valid inputs.
template<class Ops> bool TryOpenNativeArchiveTransactional(std::uint32_t owner,std::uint32_t index,std::uint32_t mode,std::uint32_t close_scratch,std::uint32_t open_scratch,Ops& ops){
  using U=std::uint32_t;
  if(!OriginalArchiveModeFits(mode)||close_scratch==open_scratch||ops.WriteSpan(close_scratch,4u).size()!=4u||ops.WriteSpan(open_scratch,4u).size()!=4u)return false;
  ops.LockOriginalDisposalTicket(owner+4u,0xffffffffu);
  const auto archive=FindOriginalDisposalArchiveByIndex(owner,index,ops);
  ops.UnlockOriginalDisposalTicket(owner+4u);
  if(!archive)return false;
  const auto old=ops.ReadWord(archive+8u),stream=ops.ReadWord(archive+32u);
  const bool changed=mode!=ops.ReadWord(archive+16u);
  if(!changed&&stream){ops.WriteWord(archive+20u,mode);return true;}
  const U path=changed?PrepareNativeArchivePath(archive,ops.ReadWord(owner+48u),mode,ops):old;
  if(!path)return false;
  ops.WriteWord(open_scratch,0u);
  const auto prior=ops.ReadWord(0x82ed362cu);
  ops.WriteWord(0x82ed362cu,ops.ReadWord(owner+72u));
  const auto fs=ops.CallOriginalDisposalFileSystem();
  ops.CallOriginalDisposalOpenStream(ops.ReadWord(ops.ReadWord(fs)+4u),fs,open_scratch,path,0x82002dd0u,ops.ReadByte(owner+62u)?1u:0u,ops.ReadWord(archive+24u),ops.ReadByte(owner+61u)?1u:0u,8u,ops.ReadByte(owner+68u)?2u:1u);
  ops.WriteWord(0x82ed362cu,prior);
  const auto opened=ops.ReadWord(open_scratch);ops.WriteWord(open_scratch,0u);
  if(!opened){if(changed)ReleaseOriginalArchivePath(path,ops);return false;}
  if(changed){
    CloseOriginalDisposalArchiveWithServices(owner,index,close_scratch,ops,ops);
    ops.WriteWord(archive+8u,path);ReleaseOriginalArchivePath(old,ops);
  }
  ops.WriteWord(archive+16u,mode);ops.WriteWord(archive+20u,mode);ops.WriteWord(archive+32u,opened);return true;
}
} // namespace hulk::eor::source_fields
