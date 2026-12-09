#pragma once
#include "eor_original_dataset_reader.h"
#include <initializer_list>

namespace hulk::eor::source_fields {
inline constexpr std::uint32_t OriginalCompressedStreamVtable=0x82072358u;
inline constexpr std::uint32_t OriginalCompressedBufferVtable=0x82072350u;
// USA 826D8F60. Return register is not a defined reader result. The final
// argument is the original stack-passed argument (0).
template<class Ops> void OpenOriginalDatasetReader(std::uint32_t p,std::uint32_t path,std::uint32_t mode,Ops& ops){
  DetachOriginalDatasetReader(p,ops);ops.WriteWord(p+12u,mode);ops.WriteByte(p+16u,1u);
  const auto fs=ops.CallOriginalDisposalFileSystem();
  ops.CallOriginalDisposalOpenStream(ops.ReadWord(ops.ReadWord(fs)+4u),fs,p+8u,path,mode?0x82072f00u:0x82002dd0u,0u,0u,2u,16u,0u);
}
// USA 826A4EE0. Original stream mode bit0 enables the embedded buffer.
// +8/+12/+16 of the embedded object are cursor/base/capacity; +4 is
// the underlying compressed position, not the decompressed position.
template<class Ops> void AttachOriginalCompressedStream(std::uint32_t p,std::uint32_t stream,std::uint32_t buffer,std::uint32_t capacity,Ops& ops){
  ops.WriteWord(p+24u,stream);
  const auto pos=ops.CallOriginalDatasetTell(ops.ReadWord(ops.ReadWord(stream)+16u),stream);
  ops.WriteWord(p+16u,capacity);ops.WriteWord(p+12u,pos);ops.WriteWord(p+4u,pos);ops.WriteWord(p+8u,pos);
  const auto s=ops.ReadWord(p+24u),mode=ops.CallOriginalCompressedStreamMode(ops.ReadWord(ops.ReadWord(s)+28u),s);
  ops.WriteWord(p+20u,mode);
  if(mode&1u){ops.WriteWord(p+40u,buffer);ops.WriteWord(p+44u,capacity);ops.WriteWord(p+36u,0u);}
}
// USA 826A50A0. Base registration remains the recovered filesystem service.
// Fields +4/+8 are assigned by Attach, not by the empty constructor.
template<class Ops> std::uint32_t ConstructOriginalCompressedStream(std::uint32_t p,std::uint32_t stream,std::uint32_t buffer,std::uint32_t capacity,Ops& ops){
  ops.CallOriginalCompressedRegister(p);ops.WriteWord(p,OriginalCompressedStreamVtable);ops.WriteWord(p+28u,OriginalCompressedBufferVtable);
  for(auto off:{36u,40u,44u,32u,12u,24u})ops.WriteWord(p+off,0u);
  ops.WriteWord(p+20u,16u);ops.WriteWord(p+16u,0u);
  AttachOriginalCompressedStream(p,stream,buffer,capacity,ops);return p;
}
// USA 826A4EB0 and 826A5620. The underlying stream and decode buffer are
// borrowed. Only the wrapper unregisters and optionally frees its own storage.
template<class Ops> void DestroyOriginalCompressedStream(std::uint32_t p,Ops& ops){
  ops.WriteWord(p,OriginalCompressedStreamVtable);ops.WriteWord(p+28u,OriginalCompressedBufferVtable);
  ops.WriteWord(p+44u,0u);ops.WriteWord(p+36u,0u);ops.WriteWord(p+40u,0u);ops.CallOriginalCompressedUnregister(p);
}
template<class Ops> std::uint32_t DeleteOriginalCompressedStream(std::uint32_t p,std::uint32_t flags,Ops& ops){
  DestroyOriginalCompressedStream(p,ops);if(flags&1u)ops.CallOriginalFileSystemFreeRecord(p);return p;
}
// USA 826A4DD0. Count must fit the current buffer. A null destination
// consumes bytes without copying. Exact equality resets the cursor.
template<class Ops> void ConsumeOriginalCompressedBuffer(std::uint32_t p,std::uint32_t dest,std::uint32_t count,Ops& ops){
  if(dest)ops.CopyOriginalCompressedBytes(dest,ops.ReadWord(p+8u),count);
  const auto next=ops.ReadWord(p+8u)+count,end=ops.ReadWord(p+12u)+ops.ReadWord(p+16u);
  ops.WriteWord(p+8u,next);if(next==end)ops.WriteWord(p+8u,0u);
}
// USA 826A4F70. Scratch represents two private stack words. Read counts
// and codec result are ignored by the source. Global compressed workspace
// must be exclusively owned and large enough; valid blocks are required.
// 826AECB0 is a separate codec boundary, NOT implemented by this routine.
template<class Ops> void RefillOriginalCompressedBuffer(std::uint32_t p,std::uint32_t stream,std::uint32_t scratch,Ops& ops){
  const auto pos=ops.CallOriginalDatasetTell(ops.ReadWord(ops.ReadWord(stream)+16u),stream);
  if(!ops.ReadWord(p+4u))ops.WriteWord(p+4u,pos);
  auto read=[&](auto d,auto n){ops.CallOriginalReaderStreamRead(ops.ReadWord(ops.ReadWord(stream)+4u),stream,d,n);};
  read(scratch,4u);const auto size=ops.ReadWord(scratch);
  if(!size){read(scratch,4u);read(ops.ReadWord(p+12u),ops.ReadWord(scratch));}
  else{
    read(0x82e7f670u,size);ops.WriteByte(0x82ec8944u,97u);ops.WriteByte(0x82ec8945u,97u);
    const auto codec=ops.CallOriginalCompressedCodecConstruct(0x82ebf670u);
    ops.CallOriginalCompressedDecode(codec,ops.ReadWord(p+12u),0x82e7f670u,scratch+4u);
    ops.CallOriginalCompressedCodecDestroy(codec);
  }
  ops.WriteWord(p+8u,ops.ReadWord(p+12u));
  ops.WriteWord(p+4u,ops.CallOriginalDatasetTell(ops.ReadWord(ops.ReadWord(stream)+16u),stream));
}
// USA 826A5120. Original reads exactly the requested count (including
// skip), across fixed-capacity blocks; it does not propagate EOF. Require
// nonzero capacity and complete blocks, valid cursor and destination.
template<class Ops> std::uint32_t ReadOriginalCompressedBuffer(std::uint32_t p,std::uint32_t stream,std::uint32_t dest,std::uint32_t count,std::uint32_t scratch,Ops& ops){
  if(!count)return 0u;
  auto remaining=count;const auto capacity=ops.ReadWord(p+16u),cursor=ops.ReadWord(p+8u);
  auto consume=[&](auto n){ConsumeOriginalCompressedBuffer(p,dest,n,ops);if(dest)dest+=n;remaining-=n;};
  auto refill=[&](){RefillOriginalCompressedBuffer(p,stream,scratch,ops);};
  if(count<capacity){
    if(!cursor){refill();consume(count);}
    else if(cursor+count<=ops.ReadWord(p+12u)+capacity)consume(count);
    else{consume(ops.ReadWord(p+12u)+capacity-cursor);refill();consume(remaining);}
  }else{
    if(cursor)consume(ops.ReadWord(p+12u)+capacity-cursor);
    for(auto blocks=remaining/ops.ReadWord(p+16u);blocks;--blocks){refill();consume(ops.ReadWord(p+16u));}
    if(remaining){refill();consume(remaining);}
  }
  return count;
}
// USA 826A5278 and 826A52F0. The logical position is +8; underlying
// physical position is cached in +12. Preserve unusual positioning behavior:
// absolute backward and nonzero relative requests use the argument as a skip.
template<class Ops> std::uint32_t ReadOriginalCompressedStream(std::uint32_t p,std::uint32_t dest,std::uint32_t count,std::uint32_t scratch,Ops& ops){
  const auto n=ReadOriginalCompressedBuffer(p+28u,ops.ReadWord(p+24u),dest,count,scratch,ops);
  ops.WriteWord(p+8u,ops.ReadWord(p+8u)+n);const auto s=ops.ReadWord(p+24u);
  ops.WriteWord(p+12u,ops.CallOriginalDatasetTell(ops.ReadWord(ops.ReadWord(s)+16u),s));return n;
}
template<class Ops> std::uint32_t SeekOriginalCompressedStream(std::uint32_t p,std::uint32_t target,std::uint32_t origin,std::uint32_t scratch,Ops& ops){
  const auto pos=ops.ReadWord(p+8u),mode=ops.ReadWord(p+20u);
  auto skip=target;
  if(!origin){if(pos==target)return target;if(pos<target){if(mode&1u)skip=target-pos;else if(mode&2u)return 0u;}}
  if(!target)return pos;
  if(!(mode&1u))return 0u;
  const auto n=ReadOriginalCompressedBuffer(p+28u,ops.ReadWord(p+24u),0u,skip,scratch,ops);
  ops.WriteWord(p+8u,ops.ReadWord(p+8u)+n);const auto s=ops.ReadWord(p+24u);
  ops.WriteWord(p+12u,ops.CallOriginalDatasetTell(ops.ReadWord(ops.ReadWord(s)+16u),s));return ops.ReadWord(p+8u);
}
} // namespace hulk::eor::source_fields
