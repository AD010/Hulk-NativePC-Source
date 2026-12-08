#pragma once
#include "eor_original_filesystem_stream_io.h"

namespace hulk::eor::source_fields {
// Source error-report path shared by read, seek and tell. The virtual40
// returns a string; report receives its sign-extended first byte.
template<class Ops> void ReportOriginalStreamFailure(std::uint32_t p,Ops& ops){
  const auto text=ops.CallOriginalFileStreamErrorName(ops.ReadWord(ops.ReadWord(p)+40u),p);
  const auto c=ops.ReadByte(text);ops.CallOriginalFileStreamReport(c&128u?c|0xffffff00u:c);
}
template<class Ops> void SetOriginalStreamDisabledError(Ops& ops){ops.CallOriginalFileStreamSetError(ops.CallOriginalFileStreamErrorCode()&0x7ffu);}
// USA 826F5200. Exactly three attempts, not three retries after attempt one.
// The count output is initialized once and persists between calls.
// scratch is an exclusive 4-byte source word, destination is writable.
template<class Ops> std::uint32_t ReadOriginalFileStream(std::uint32_t p,std::uint32_t dest,std::uint32_t count,std::uint32_t scratch,Ops& ops){
  ops.WriteWord(scratch,0u);
  if(!ops.ReadByte(0x82ed3628u)){
    for(unsigned i=0;i<3u;++i)if(ops.CallOriginalFileStreamRead(ops.ReadWord(p+792u),dest,count,scratch,0u))return ops.ReadWord(scratch);
  }else SetOriginalStreamDisabledError(ops);
  ReportOriginalStreamFailure(p,ops);return 0u;
}
// USA 826F52A0. Source ignores boolean write result, returns count output.
template<class Ops> std::uint32_t WriteOriginalFileStream(std::uint32_t p,std::uint32_t src,std::uint32_t count,std::uint32_t scratch,Ops& ops){
  ops.WriteWord(scratch,0u);(void)ops.CallOriginalFileStreamWrite(ops.ReadWord(p+792u),src,count,scratch,0u);return ops.ReadWord(scratch);
}
// USA 826F52D8. Valid origin is 0..2; source reads a three-word table.
template<class Ops> std::uint32_t SeekOriginalFileStream(std::uint32_t p,std::uint32_t offset,std::uint32_t origin,Ops& ops){
  auto result=0xffffffffu;
  if(!ops.ReadByte(0x82ed3628u))result=ops.CallOriginalFileStreamSetPointer(ops.ReadWord(p+792u),offset,0u,ops.ReadWord(0x82073a94u+4u*origin));
  else SetOriginalStreamDisabledError(ops);
  if(result==0xffffffffu)ReportOriginalStreamFailure(p,ops);
  return result;
}
// USA 826F53A8. Current position is a seek with literal origin 1.
template<class Ops> std::uint32_t TellOriginalFileStream(std::uint32_t p,Ops& ops){
  auto result=0xffffffffu;
  if(!ops.ReadByte(0x82ed3628u))result=ops.CallOriginalFileStreamSetPointer(ops.ReadWord(p+792u),0u,0u,1u);
  else SetOriginalStreamDisabledError(ops);
  if(result==0xffffffffu)ReportOriginalStreamFailure(p,ops);
  return result;
}
// USA 826F5378. Zero OS result becomes true (failure indicator).
template<class Ops> bool FlushOriginalFileStreamFailed(std::uint32_t p,Ops& ops){return !ops.CallOriginalFileStreamFlush(ops.ReadWord(p+792u));}
// USA 826F5440. Original maps error 38 to 1, all other nonzero to 13.
template<class Ops> std::uint32_t OriginalFileStreamStatus(Ops& ops){const auto e=ops.CallOriginalFileStreamLastError();return !e?0u:e==38u?1u:13u;}
// USA 826F54C8. Full 64-bit size output. The OS success flag is ignored.
// scratch is an exclusive, 8-byte aligned source word pair.
template<class Ops> std::uint64_t OriginalFileStreamSize(std::uint32_t p,std::uint32_t scratch,Ops& ops){
  const auto h=ops.ReadWord(p+792u);if(h==0xffffffffu)return 0u;
  ops.WriteWord(scratch,0u);ops.WriteWord(scratch+4u,0u);(void)ops.CallOriginalFileStreamGetSize(h,scratch);
  return (std::uint64_t(ops.ReadWord(scratch))<<32u)|ops.ReadWord(scratch+4u);
}
// USA 826F57D0 / 826F5D18: both deleting destructors call the base
// unregister, then free if flags bit0 is set. Neither closes the handle
// or releases the descriptor; those belong to the virtual72 close methods.
template<class Ops,class Forget> std::uint32_t DestroyOriginalFileStreamWithForget(std::uint32_t p,std::uint32_t flags,bool buffered,Ops& ops,Forget forget){
  if(buffered)ops.WriteWord(p,0x82073aa0u);
  ops.WriteWord(p,0x82073a48u);
  UnregisterOriginalFileStreamWithForget(p,ops,forget);
  if(flags&1u)ops.ReleaseVmValue(p,buffered?824u:796u,buffered?29u:1u);
  return p;
}
template<class Ops> std::uint32_t DestroyOriginalFileStream(std::uint32_t p,std::uint32_t flags,bool buffered,Ops& ops){
  return DestroyOriginalFileStreamWithForget(p,flags,buffered,ops,[&](auto b,auto s){ops.CallOriginalFileStreamForgetBuffer(b,s);});
}
// USA 826F5E80. Buffered close releases the owned descriptor before
// closing the handle and performing the virtual deleting destructor.
template<class Ops> void CloseOriginalBufferedFileStream(std::uint32_t p,Ops& ops){ReleaseOriginalBufferedFileStream(p,ops);CloseOriginalFileStreamHandle(p,ops);}
// Native-only failure recovery: a newly owned, successfully opened stream
// rejected by the buffered factory must be closed before deletion. This is
// intentionally NOT the original destructor path. The original exact factory
// remains available, so matching tests do not hide the behavioral difference.
template<class Ops> void CloseRejectedOriginalFileStream(std::uint32_t p,Ops& ops){
  const auto handle=ops.ReadWord(p+792u);if(handle!=0xffffffffu){ops.CallOriginalDisposalCloseHandle(handle);ops.WriteWord(p+792u,0xffffffffu);}
}
template<class Ops> struct NativeFileStreamIoServices:OriginalFileStreamIoServices<Ops>{
  void CloseRejectedFileStream(std::uint32_t p){CloseRejectedOriginalFileStream(p,this->ops);}
};
} // namespace hulk::eor::source_fields
