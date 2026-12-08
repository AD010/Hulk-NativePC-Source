#pragma once
#include "eor_original_filesystem_stream_operations.h"

namespace hulk::eor::source_fields {
inline constexpr std::uint32_t OriginalBufferedReadLock=0x82ed3ee4u;
inline constexpr bool OriginalPositiveWord(std::uint32_t v){return v&&!(v&0x80000000u);}
// USA 826F7318, 826F5AA0, 826F72F8, 826F73C8, 826F73F0.
// Shared cache ownership must be externally serialized, as in source.
template<class Ops> void ResetOriginalSharedFileBuffer(std::uint32_t b,Ops& ops){ops.WriteWord(b+16u,0u);ops.WriteWord(b+12u,0u);ops.WriteWord(b+20u,0u);}
template<class Ops> void BindOriginalSharedFileBuffer(std::uint32_t b,std::uint32_t p,Ops& ops){ops.WriteWord(b+24u,ops.ReadWord(b+24u)+1u);if(ops.ReadWord(b)!=p){ResetOriginalSharedFileBuffer(b,ops);ops.WriteWord(b,p);}}
template<class Ops> std::uint32_t BeginOriginalSharedFileBuffer(std::uint32_t b,std::uint32_t pos,Ops& ops){auto data=ops.ReadWord(b+4u);ops.WriteWord(b+16u,pos);ops.WriteWord(b+12u,pos);ops.WriteWord(b+20u,0u);return data;}
template<class Ops> void PublishOriginalSharedFileBuffer(std::uint32_t b,std::uint32_t count,Ops& ops){auto cap=ops.ReadWord(b+8u);ops.WriteWord(b+20u,(cap^0x80000000u)<(count^0x80000000u)?cap:count);}
template<class Ops> std::uint32_t OriginalSharedFileBytesAvailable(std::uint32_t b,Ops& ops){auto start=ops.ReadWord(b+16u),pos=ops.ReadWord(b+12u),end=start+ops.ReadWord(b+20u);return pos>=start&&pos<end?end-pos:0u;}
template<class Ops> std::uint32_t CopyOriginalSharedFileBuffer(std::uint32_t b,std::uint32_t dst,std::uint32_t count,Ops& ops){if(!OriginalPositiveWord(count))return 0u;auto avail=OriginalSharedFileBytesAvailable(b,ops);auto n=(avail^0x80000000u)<(count^0x80000000u)?avail:count;if(!OriginalPositiveWord(n))return 0u;ops.CopyOriginalFileStreamBytes(dst,ops.ReadWord(b+4u)+ops.ReadWord(b+12u)-ops.ReadWord(b+16u),n);ops.WriteWord(b+12u,ops.ReadWord(b+12u)+n);return n;}
// USA 826F60A0. Valid private page metadata requires offset <= bytes read.
// Source uses unsigned subtraction and does not bounds-check this invariant.
template<class Ops> std::uint32_t CopyOriginalPrivateFileBuffer(std::uint32_t p,std::uint32_t dst,std::uint32_t count,Ops& ops){auto offset=ops.ReadWord(p+808u)&65535u;auto avail=ops.ReadWord(p+804u)-offset;auto n=avail<count?avail:count;if(n){auto d=ops.ReadWord(p+796u);ops.CopyOriginalFileStreamBytes(dst,OriginalDisposalArrayData(d,ops)+offset,n);ops.WriteWord(p+808u,ops.ReadWord(p+808u)+n);}return n;}
// USA 826F5EC8. lock_flag is the caller's local byte, read_scratch a
// separate private word. Shared alignment is 4 KiB, private 64 KiB.
// Shared return indicates available bytes; private return indicates refill.
template<class Ops> bool RefillOriginalBufferedFileStream(std::uint32_t p,std::uint32_t lock_flag,std::uint32_t read_scratch,Ops& ops){
  auto b=ops.ReadWord(p+812u);auto pos=ops.ReadWord(p+808u);
  auto acquire=[&](){if(!ops.ReadByte(lock_flag)){ops.LockOriginalDisposalTicket(OriginalBufferedReadLock,0xffffffffu);ops.WriteByte(lock_flag,1u);}};
  auto seek=[&](auto start){if(TellOriginalFileStream(p,ops)!=start)(void)SeekOriginalFileStream(p,start,0u,ops);};
  if(b){ops.WriteWord(b+12u,pos);if(!OriginalSharedFileBytesAvailable(b,ops)){auto start=ops.ReadWord(p+808u)&0xfffff000u;acquire();seek(start);auto n=ops.ReadWord(p+820u);if(!OriginalPositiveWord(n))n=ops.ReadWord(ops.ReadWord(p+812u)+8u);auto dst=BeginOriginalSharedFileBuffer(ops.ReadWord(p+812u),start,ops);auto got=ReadOriginalFileStream(p,dst,n,read_scratch,ops);PublishOriginalSharedFileBuffer(ops.ReadWord(p+812u),got&0x80000000u?0u:got,ops);ops.WriteWord(ops.ReadWord(p+812u)+12u,ops.ReadWord(p+808u));}return OriginalPositiveWord(OriginalSharedFileBytesAvailable(ops.ReadWord(p+812u),ops));}
  auto start=pos&0xffff0000u;if(ops.ReadWord(p+800u)==start)return false;
  acquire();seek(start);auto got=ReadOriginalFileStream(p,OriginalDisposalArrayData(ops.ReadWord(p+796u),ops),65536u,read_scratch,ops);if(!OriginalPositiveWord(got))return false;ops.WriteWord(p+804u,got);ops.WriteWord(p+800u,start);return true;
}
// USA 826F6198. Source caller must ensure valid page bounds and forward
// progress in shared refill. Scratch flag/read output must not alias data.
template<bool GuardInvalidPage=false,class Ops> std::uint32_t ReadOriginalBufferedFileStream(std::uint32_t p,std::uint32_t dst,std::uint32_t count,std::uint32_t lock_flag,std::uint32_t read_scratch,Ops& ops){
  if(!count)return 0u;
  bool shared=ops.ReadWord(p+812u)!=0u;if(shared)BindOriginalSharedFileBuffer(ops.ReadWord(p+812u),p,ops);
  auto initial=ops.ReadWord(p+808u);ops.WriteByte(lock_flag,0u);
  do{auto ready=RefillOriginalBufferedFileStream(p,lock_flag,read_scratch,ops);
    // Opt-in native protection against stale private pages and EOF underflow.
    if constexpr(GuardInvalidPage){if(!shared){auto pos=ops.ReadWord(p+808u);if(ops.ReadWord(p+800u)!=(pos&0xffff0000u)||(pos&65535u)>=ops.ReadWord(p+804u))break;}}
    auto n=shared?CopyOriginalSharedFileBuffer(ops.ReadWord(p+812u),dst,count,ops):CopyOriginalPrivateFileBuffer(p,dst,count,ops);if(shared)ops.WriteWord(p+808u,ops.ReadWord(p+808u)+n);count-=n;dst+=n;if constexpr(GuardInvalidPage){if(!n)break;}if(!count||!(shared?ready:ops.ReadWord(p+804u)==65536u))break;}while(true);
  auto result=ops.ReadWord(p+808u)-initial;if(ops.ReadByte(lock_flag))ops.UnlockOriginalDisposalTicket(OriginalBufferedReadLock);if(shared){auto b=ops.ReadWord(p+812u);ops.WriteWord(b+24u,ops.ReadWord(b+24u)-1u);}return result;
}
// USA 826F5BB8 / 826F5B80: buffered seek is a logical cursor operation.
template<class Ops> std::uint32_t SeekOriginalBufferedFileStream(std::uint32_t p,std::uint32_t offset,std::uint32_t origin,Ops& ops){if(origin==0u)ops.WriteWord(p+808u,offset);else if(origin==1u)ops.WriteWord(p+808u,ops.ReadWord(p+808u)+offset);else if(origin==2u)ops.WriteWord(p+808u,SeekOriginalFileStream(p,0u,2u,ops));return ops.ReadWord(p+808u);}
template<class Ops> std::uint32_t TellOriginalBufferedFileStream(std::uint32_t p,Ops& ops){return ops.ReadWord(p+808u);}
} // namespace hulk::eor::source_fields
