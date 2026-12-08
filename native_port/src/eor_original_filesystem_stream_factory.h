#pragma once
#include "eor_original_disposal_filesystem.h"
#include <initializer_list>

namespace hulk::eor::source_fields {
// USA 826F5110. Base registration 826D90F0 is still an explicit service.
template<class Ops,class Services> std::uint32_t ConstructOriginalFileStreamWithServices(std::uint32_t p,Ops& ops,Services& services){
  services.CallOriginalFileStreamBaseConstruct(p);
  ops.WriteWord(p+780u,16u);ops.WriteWord(p,0x82073a48u);ops.WriteByte(p+4u,48u);
  ops.WriteWord(p+784u,3u);ops.WriteWord(p+788u,5u);ops.WriteWord(p+792u,0xffffffffu);
  for(auto offset:{7u,263u,519u,775u})ops.WriteByte(p+offset,48u);
  return p;
}
template<class Ops> std::uint32_t ConstructOriginalFileStream(std::uint32_t p,Ops& ops){return ConstructOriginalFileStreamWithServices(p,ops,ops);}
// USA 826F5B08.
template<class Ops,class Services> std::uint32_t ConstructOriginalBufferedFileStreamWithServices(std::uint32_t p,std::uint32_t type,Ops& ops,Services& services){
  ConstructOriginalFileStreamWithServices(p,ops,services);ops.WriteWord(p+816u,type);ops.WriteWord(p+800u,0xffffffffu);ops.WriteWord(p,0x82073aa0u);
  ops.WriteWord(p+808u,0u);ops.WriteWord(p+796u,0u);ops.WriteWord(p+804u,0u);ops.WriteWord(p+812u,0u);ops.WriteWord(p+820u,ops.ReadWord(0x82ed362cu));return p;
}
template<class Ops> std::uint32_t ConstructOriginalBufferedFileStream(std::uint32_t p,std::uint32_t type,Ops& ops){return ConstructOriginalBufferedFileStreamWithServices(p,type,ops,ops);}
// USA 826F5C28. Type 1 borrows the shared buffer if available; otherwise types 0, 1 and 2
// allocate a descriptor. Type >=3 returns false without changing fields.
// A zero descriptor is outside the original valid allocation domain.
template<class Ops> bool InitializeOriginalBufferedFileStream(std::uint32_t p,Ops& ops){
  const auto type=ops.ReadWord(p+816u);if(type==1u){const auto fs=GetOriginalFileSystem(ops),buffer=ops.ReadWord(fs+56u);ops.WriteWord(p+812u,buffer);if(buffer)return true;}
  if(type>=3u)return false;
  const auto d=ops.CallOriginalDisposalDescriptorAllocate(0u,0u,65536u,64u);ops.WriteWord(p+796u,d);
  if(!d)return false; // defensive null guard, source would dereference zero
  return (d&1u?d&~1u:ops.ReadWord(d))!=0u;
}
// USA 826F5CD8. Shared buffer is borrowed and never released here.
template<class Ops> void ReleaseOriginalBufferedFileStream(std::uint32_t p,Ops& ops){
  ops.CallOriginalDisposalDescriptorRelease(ops.ReadWord(p+796u));ops.WriteWord(p+796u,0u);ops.WriteWord(p+812u,0u);
}
// USA 826F5968. Scratch is the private 128-byte mode buffer; no state
// retained after the call. 826F5830 (real open) and virtual deletion remain
// typed boundaries. Existing objects must be live and have a valid vtable.
template<class Ops,class Services> std::uint32_t CreateOriginalFileStreamWithServices(std::uint32_t p,std::uint32_t path,std::uint32_t format,std::uint32_t flags,std::uint32_t third,std::uint32_t kind,std::uint32_t scratch,Ops& ops,Services& services){
  const bool owned=!p;if(owned){p=ops.AllocateVmValue(796u,1u);if(p)ConstructOriginalFileStreamWithServices(p,ops,services);}
  if(!p)return 0u;
  const auto text=format?format:ops.ReadWord(0x82e30c60u);std::uint32_t i=0;for(;i<127u;++i){auto c=ops.ReadByte(text+i);ops.WriteByte(scratch+i,c);if(!c)break;}if(i==127u)ops.WriteByte(scratch+i,0u);
  if(services.CallOriginalFileStreamOpen(p,path,scratch,flags,third,kind,0u)&255u)return p;
  if(owned)ops.CallOriginalFileStreamDelete(ops.ReadWord(ops.ReadWord(p)),p,1u);
  return 0u;
}
template<class Ops> std::uint32_t CreateOriginalFileStream(std::uint32_t p,std::uint32_t path,std::uint32_t format,std::uint32_t flags,std::uint32_t third,std::uint32_t kind,std::uint32_t scratch,Ops& ops){return CreateOriginalFileStreamWithServices(p,path,format,flags,third,kind,scratch,ops,ops);}
// USA 826F5D78. Nested 826F5968 does not own the supplied object.
// The outer factory releases the private buffer before deleting on failure.
template<bool CloseRejected=false,class Ops,class Services> std::uint32_t CreateOriginalBufferedFileStreamWithServices(std::uint32_t p,std::uint32_t path,std::uint32_t format,std::uint32_t flags,std::uint32_t third,std::uint32_t kind,std::uint32_t type,std::uint32_t scratch,Ops& ops,Services& services){
  const bool owned=!p;if(owned){p=ops.AllocateVmValue(824u,29u);if(p)ConstructOriginalBufferedFileStreamWithServices(p,type,ops,services);}
  if(!p)return 0u;
  const bool opened=CreateOriginalFileStreamWithServices(p,path,format,flags,third,kind,scratch,ops,services)!=0u;
  if(opened&&!(ops.CallOriginalFileStreamMode(ops.ReadWord(ops.ReadWord(p)+28u),p)&2u)&&InitializeOriginalBufferedFileStream(p,ops))return p;
  ReleaseOriginalBufferedFileStream(p,ops);
  if(owned){
    // Explicitly opt-in native deviation; the default remains source-exact.
    if constexpr(CloseRejected){if(opened)services.CloseRejectedFileStream(p);}
    ops.CallOriginalFileStreamDelete(ops.ReadWord(ops.ReadWord(p)),p,1u);
  }
  return 0u;
}
template<class Ops> std::uint32_t CreateOriginalBufferedFileStream(std::uint32_t p,std::uint32_t path,std::uint32_t format,std::uint32_t flags,std::uint32_t third,std::uint32_t kind,std::uint32_t type,std::uint32_t scratch,Ops& ops){return CreateOriginalBufferedFileStreamWithServices(p,path,format,flags,third,kind,type,scratch,ops,ops);}
} // namespace hulk::eor::source_fields
