#pragma once
#include "eor_original_filesystem_stream_factory.h"

namespace hulk::eor::source_fields {
// USA 826F55E0. Output words follow the original r5..r8 ABI.
// Repeated conflicting modifiers stop parsing without changing success;
// unknown modifiers (including lowercase t) fail. Preserve partial stores.
template<class Ops> bool DecodeOriginalFileStreamAccess(std::uint32_t p,std::uint32_t text,std::uint32_t access,std::uint32_t share,std::uint32_t disposition,std::uint32_t attributes,Ops& ops){
  ops.WriteWord(access,0u);ops.WriteWord(share,3u);ops.WriteWord(disposition,0u);ops.WriteWord(attributes,0u);
  bool valid=true,scan=true,sharing=false;
  switch(ops.ReadByte(text)){
    case 'r':ops.WriteWord(access,0x80000000u);ops.WriteWord(disposition,3u);ops.WriteWord(p+780u,1u);break;
    case 'w':ops.WriteWord(access,0x40000000u);ops.WriteWord(disposition,2u);ops.WriteWord(p+780u,2u);break;
    case 'a':ops.WriteWord(access,0x40000000u);ops.WriteWord(disposition,4u);ops.WriteWord(p+780u,6u);break;
    default:valid=false;break;
  }
  for(auto q=text+1u;scan; ++q){const auto c=ops.ReadByte(q);if(!c)break;
    switch(c){
      case '+':if((ops.ReadWord(access)&0xc0000000u)==0xc0000000u)scan=false;else{ops.WriteWord(access,ops.ReadWord(access)|0xc0000000u);ops.WriteWord(p+780u,ops.ReadWord(p+780u)|1u);}break;
      case 'D':if(ops.ReadWord(attributes)&0x04000000u)scan=false;else ops.WriteWord(attributes,ops.ReadWord(attributes)|0x04000000u);break;
      case 'T':if((ops.ReadWord(attributes)&0x04000100u)==0x04000100u)scan=false;else ops.WriteWord(attributes,ops.ReadWord(attributes)|0x04000100u);break;
      case 'S':case 'R':if(sharing)scan=false;else{sharing=true;ops.WriteWord(attributes,ops.ReadWord(attributes)|(c=='S'?0x08000000u:0x10000000u));ops.WriteWord(p+784u,c=='S'?1u:0u);}break;
      case 'b':break;
      case 't':valid=false;break;
      default:valid=false;scan=false;break;
    }
  }
  if(valid&&!ops.ReadWord(attributes)){ops.WriteWord(attributes,128u);ops.WriteWord(p+784u,0u);}return valid;
}
// USA 826F5510: split-path CRT boundary, then strip extension's leading dot.
template<class Ops> void SetOriginalFileStreamPath(std::uint32_t p,std::uint32_t path,Ops& ops){
  ops.CallOriginalFileStreamSplitPath(path,p+4u,p+7u,p+263u,p+519u);
  if(ops.ReadByte(p+519u)==46u){auto q=p+519u;for(;;++q){auto c=ops.ReadByte(q+1u);ops.WriteByte(q,c);if(!c)break;}}
}
// USA 826F5830. scratch is 16 exclusive source bytes. The native OS open,
// disabled-IO error mapping, split-path and virtual seek/mode are boundaries.
// The original unbounded copy begins at +775; require <=20 characters
// plus NUL to stay in the 796-byte object. Adjacent fields may be overwritten
// by the source copy itself; normal supported formats are short.
template<class Ops> bool OpenOriginalFileStreamHandle(std::uint32_t p,std::uint32_t path,std::uint32_t format,std::uint32_t flags,std::uint32_t third,std::uint32_t error,std::uint32_t scratch,Ops& ops){
  for(std::uint32_t i=0;;++i){auto c=ops.ReadByte(format+i);ops.WriteByte(p+775u+i,c);if(!c)break;}
  if(!DecodeOriginalFileStreamAccess(p,format,scratch,scratch+4u,scratch+8u,scratch+12u,ops))return false;
  std::uint32_t handle=0xffffffffu;
  if(!ops.ReadByte(0x82ed3628u))handle=ops.CallOriginalFileStreamOpenHandle(path,ops.ReadWord(scratch),ops.ReadWord(scratch+4u),0u,ops.ReadWord(scratch+8u),ops.ReadWord(scratch+12u),0u);
  else ops.CallOriginalFileStreamSetError(ops.CallOriginalFileStreamErrorCode()&0x7ffu);
  if(handle==0xffffffffu){if(error&255u){const auto c=ops.ReadByte(path);ops.CallOriginalFileStreamReport(c&128u?c|0xffffff00u:c);}return false;}
  ops.WriteWord(p+792u,handle);SetOriginalFileStreamPath(p,path,ops);ops.WriteWord(p+788u,flags);ops.WriteWord(p+784u,third);
  if(ops.CallOriginalFileStreamMode(ops.ReadWord(ops.ReadWord(p)+28u),p)&4u)ops.CallOriginalFileStreamSeek(ops.ReadWord(ops.ReadWord(p)+12u),p,0u,2u);
  return true;
}
// USA 826D90F0. Source global counters are updated outside the list lock;
// callers must serialize construction/destruction for deterministic counts.
template<class Ops,class Queue> std::uint32_t RegisterOriginalFileStreamWithQueue(std::uint32_t p,Ops& ops,Queue queue){
  ops.WriteWord(p,0x82072f08u);const auto fs=GetOriginalFileSystem(ops);ops.LockOriginalDisposalTicket(fs+24u,0xffffffffu);
  queue(fs+20u,p);ops.UnlockOriginalDisposalTicket(fs+24u);
  const auto count=ops.ReadWord(0x82ed3620u)+1u,peak=ops.ReadWord(0x82ed3624u);ops.WriteWord(0x82ed3620u,count);
  const auto greater=(count^0x80000000u)>(peak^0x80000000u);ops.WriteWord(0x82ed3624u,greater?count:peak);return p;
}
template<class Ops> std::uint32_t RegisterOriginalFileStream(std::uint32_t p,Ops& ops){
  return RegisterOriginalFileStreamWithQueue(p,ops,[&](auto list,auto stream){QueueOriginalWorldActivation(list,stream,ops);});
}
// USA 826F4B90 / 826D9048. Shared buffer forgets the stream before
// unlinking its first list node. No payload deletion in the list routine.
template<class Ops,class Forget> void UnregisterOriginalFileStreamWithForget(std::uint32_t p,Ops& ops,Forget forget){
  ops.WriteWord(p,0x82072f08u);const auto fs=GetOriginalFileSystem(ops);ops.LockOriginalDisposalTicket(fs+24u,0xffffffffu);
  auto node=ops.ReadWord(fs+20u);if(const auto buffer=ops.ReadWord(fs+56u))forget(buffer,p);
  for(;node;node=ops.ReadWord(node+8u))if(ops.ReadWord(node)==p){RemoveOriginalEmitterQueueNode(fs+20u,node,ops);break;}
  ops.UnlockOriginalDisposalTicket(fs+24u);ops.WriteWord(0x82ed3620u,ops.ReadWord(0x82ed3620u)-1u);
}
template<class Ops> void UnregisterOriginalFileStream(std::uint32_t p,Ops& ops){
  UnregisterOriginalFileStreamWithForget(p,ops,[&](auto b,auto s){ops.CallOriginalFileStreamForgetBuffer(b,s);});
}
// USA 826F51A8. Virtual delete is responsible for actual object lifetime.
template<class Ops> void CloseOriginalFileStreamHandle(std::uint32_t p,Ops& ops){
  const auto handle=ops.ReadWord(p+792u);if(handle!=0xffffffffu){ops.CallOriginalDisposalCloseHandle(handle);ops.WriteWord(p+792u,0xffffffffu);}
  ops.CallOriginalFileStreamDelete(ops.ReadWord(ops.ReadWord(p)),p,1u);
}
// Compose both recovered factories with source stream registration and open.
// No replacement of unknown virtual methods or OS APIs. Scratch areas must
// be exclusive and distinct; supported short format and live path required.
template<class Ops> struct OriginalFileStreamIoServices {
  Ops& ops;std::uint32_t scratch;
  void CallOriginalFileStreamBaseConstruct(std::uint32_t p){(void)RegisterOriginalFileStream(p,ops);}
  std::uint32_t CallOriginalFileStreamOpen(std::uint32_t p,std::uint32_t path,std::uint32_t fmt,std::uint32_t flags,std::uint32_t third,std::uint32_t,std::uint32_t error){return OpenOriginalFileStreamHandle(p,path,fmt,flags,third,error,scratch,ops);}
};
} // namespace hulk::eor::source_fields
