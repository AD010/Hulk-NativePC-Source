#pragma once
#include "eor_original_disposal_archive_stream.h"

namespace hulk::eor::source_fields {
inline constexpr std::uint32_t OriginalFileSystemGlobal=0x82ed3170u;
inline constexpr std::uint32_t OriginalFileSystemStorage=0x82ed3174u;
inline constexpr std::uint32_t OriginalFileSystemVtable=0x82072eb0u;
// 826F4D18. The native lock implementation is an explicit host service.
template<class Ops> void ConstructOriginalFileSystem(std::uint32_t fs,Ops& ops){
  ops.WriteWord(fs,0x82073a30u);ops.WriteWord(fs+4u,0u);ops.WriteWord(fs+8u,0u);ops.WriteWord(fs+20u,0u);
  ops.CallOriginalFileSystemLockInit(fs+24u);ops.WriteByte(fs+52u,0u);ops.WriteByte(fs+53u,0u);ops.WriteWord(fs+56u,0u);
}
// 826CE1F8. Source singleton construction is not a concurrent once primitive.
// Serialize startup externally. The original allocator singleton and at-exit
// registration remain explicit, not no-op implementations.
template<class Ops> std::uint32_t GetOriginalFileSystem(Ops& ops){
  if(const auto existing=ops.ReadWord(OriginalFileSystemGlobal))return existing;
  ops.CallOriginalFileSystemInitializeAllocator();const auto flags=ops.ReadWord(0x82ed31b4u);ops.WriteByte(0x82ed31b0u,1u);
  if(!(flags&1u)){ops.WriteWord(0x82ed31b4u,flags|1u);ConstructOriginalFileSystem(OriginalFileSystemStorage,ops);ops.WriteWord(OriginalFileSystemStorage,OriginalFileSystemVtable);ops.CallOriginalFileSystemRegisterExit(0x82cc0798u);}
  ops.WriteWord(OriginalFileSystemGlobal,OriginalFileSystemStorage);return OriginalFileSystemStorage;
}
// 826F4190. Allocation failure still publishes initialized=1 in source.
template<class Ops,class Buffer> bool InitializeOriginalFileSystemBaseWithBuffer(std::uint32_t fs,std::uint32_t flags,std::uint32_t count,Ops& ops,Buffer construct){
  if(ops.ReadByte(fs+52u))return false;
  ops.WriteWord(fs+16u,flags);ops.WriteByte(fs+52u,1u);
  if(count&&!(count&0x80000000u)){const auto p=ops.AllocateVmValue(28u,28u);ops.WriteWord(fs+56u,p?construct(p,count):0u);}
  return true;
}
template<class Ops> bool InitializeOriginalFileSystemBase(std::uint32_t fs,std::uint32_t flags,std::uint32_t count,Ops& ops){
  return InitializeOriginalFileSystemBaseWithBuffer(fs,flags,count,ops,[&](auto p,auto n){return ops.CallOriginalFileSystemBufferConstruct(p,n);});
}
// 826CE030. Register the exact default factory tuples in source order.
// Registration826F4ED0 still owns the nested registry creation.
template<class Ops,class Register,class Buffer> bool InitializeOriginalFileSystemWithServices(std::uint32_t fs,std::uint32_t flags,std::uint32_t count,Ops& ops,Register register_factory,Buffer construct){
  if(!InitializeOriginalFileSystemBaseWithBuffer(fs,flags?flags:1u,count==0xffffffffu?65536u:count,ops,construct))return false;
  ops.WriteWord(fs+12u,0x826f5d78u);
  register_factory(fs,0u,1u,1u,1u,0u,0x826f5d78u);
  register_factory(fs,0u,1u,2u,1u,0u,0x826f5d78u);
  register_factory(fs,0u,1u,0u,1u,0u,0x826f5d78u);
  register_factory(fs,0u,3u,1u,1u,0u,0x826f5d78u);
  register_factory(fs,0u,3u,2u,1u,0u,0x826f5d78u);
  register_factory(fs,0u,1u,2u,2u,0u,0x826f5968u);
  register_factory(fs,0u,1u,0u,2u,0u,0x826f5968u);
  return true;
}
template<class Ops,class Register> bool InitializeOriginalFileSystemWithRegistration(std::uint32_t fs,std::uint32_t flags,std::uint32_t count,Ops& ops,Register register_factory){
  return InitializeOriginalFileSystemWithServices(fs,flags,count,ops,register_factory,[&](auto p,auto n){return ops.CallOriginalFileSystemBufferConstruct(p,n);});
}
template<class Ops> bool InitializeOriginalFileSystem(std::uint32_t fs,std::uint32_t flags,std::uint32_t count,Ops& ops){
  return InitializeOriginalFileSystemWithRegistration(fs,flags,count,ops,[&](auto a,auto b,auto c,auto d,auto e,auto f,auto g){ops.CallOriginalFileSystemRegisterFactory(a,b,c,d,e,f,g);});
}
// 826F4148. A live stream is required, and virtual72 may destroy it.
template<class Ops> void CloseOriginalFileSystemStream(std::uint32_t slot,Ops& ops){
  const auto stream=ops.ReadWord(slot);ops.CallOriginalFileSystemCloseVirtual(ops.ReadWord(ops.ReadWord(stream)+72u),stream);ops.WriteWord(slot,0u);
}
// 826F45A0. Prefix priority is important (e.g. r+b before r).
// The source accepts additional suffix characters after a recognized prefix.
template<class Ops> bool DecodeOriginalFileSystemMode(std::uint32_t text,std::uint32_t out,Ops& ops){
  constexpr std::uint32_t names[]={0x82073a2cu,0x82073a28u,0x82002dd0u,0x82002e4cu,0x82073a24u,0x82073a20u,0x82072f00u,0x8204836cu,0x82073a1cu,0x82073a18u,0x82073a14u,0x82048150u};
  constexpr std::uint32_t modes[]={3u,3u,1u,1u,3u,3u,2u,2u,7u,7u,6u,6u};
  for(unsigned i=0;i<12u;++i){std::uint32_t j=0;for(;ops.ReadByte(names[i]+j)&&ops.ReadByte(names[i]+j)==ops.ReadByte(text+j);++j){}if(!ops.ReadByte(names[i]+j)){ops.WriteWord(out,modes[i]);return true;}}
  return false;
}
// 826CEEE0. The string tree compares unsigned bytes, not locale or ASCII
// case-folded strings. Empty-vs-nonempty yields the original +/-1.
template<class Ops> std::int32_t CompareOriginalFileSystemName(std::uint32_t slot,std::uint32_t text,Ops& ops){
  auto p=ops.ReadWord(slot);if(!ops.ReadByte(p))return text&&ops.ReadByte(text)?-1:0;
  if(!text||!ops.ReadByte(text))return 1;
  for(;;){const auto a=ops.ReadByte(p++),b=ops.ReadByte(text++);const auto d=static_cast<std::int32_t>(a)-static_cast<std::int32_t>(b);if(!a||d)return d;}
}
// 826D96C8. Source-width node layout and optional output unchanged on miss.
template<class Ops> std::uint32_t FindOriginalFileSystemNameNode(std::uint32_t tree,std::uint32_t name,std::uint32_t out,Ops& ops){
  auto n=ops.ReadWord(tree+4u);while(n){const auto c=CompareOriginalFileSystemName(n+28u,name,ops);if(!c){if(out)ops.WriteWord(out,ops.ReadWord(n+24u));return n;}n=ops.ReadWord(n+(c<0?4u:0u));}return 0u;
}
// 826F44B0. Each deeper miss falls back to the deepest matched record,
// not the global default and not a new cache. The first miss returns zero.
template<class Ops> std::uint32_t FindOriginalFileSystemFactory(std::uint32_t fs,std::uint32_t first,std::uint32_t second,std::uint32_t third,std::uint32_t mode,std::uint32_t name,Ops& ops){
  auto node=FindOriginalDisposalResourceNode(fs+4u,first,ops);if(!node)return 0u;
  auto record=ops.ReadWord(node+24u);
  if((node=FindOriginalDisposalResourceNode(ops.ReadWord(record+4u),second,ops))) {
    record=ops.ReadWord(node+24u);auto tree=ops.ReadWord(record+4u);
    if(tree&&(node=FindOriginalDisposalResourceNode(tree,third==2u?0u:third,ops))){
      record=ops.ReadWord(node+24u);tree=ops.ReadWord(record+4u);
      if(tree&&(node=FindOriginalDisposalResourceNode(tree,mode&7u,ops))){
        record=ops.ReadWord(node+24u);tree=ops.ReadWord(record+4u);
        if(tree&&(node=FindOriginalFileSystemNameNode(tree,name,0u,ops)))return ops.ReadWord(node+24u);
      }
    }
  }
  return ops.ReadWord(record);
}
// 826B0828 / 826F4728. Only backslash is a directory delimiter in the
// original extension test. Path is bounded to 259 bytes first by caller.
template<class Ops> void ExtractOriginalFileSystemExtension(std::uint32_t text,std::uint32_t out,Ops& ops){
  std::uint32_t dot=0xffffffffu,slash=0xffffffffu,i=0;
  for(;ops.ReadByte(text+i);++i){const auto c=ops.ReadByte(text+i);if(c==46u)dot=i;if(c==92u)slash=i;}
  if(dot==0xffffffffu||(slash!=0xffffffffu&&dot<slash)){ops.WriteByte(out,0u);return;}
  for(std::uint32_t j=0;j<259u;++j){const auto c=ops.ReadByte(text+dot+1u+j);ops.WriteByte(out+j,c);if(!c)return;}ops.WriteByte(out+259u,0u);
}
// 826F4908. 736-byte scratch is source stack equivalent, exclusive to this
// call. The leaf stream factory is still a typed callback, not host fopen.
// Source initialization virtual may mutate registry; unsupported format
// returns false without touching the caller's out slot.
template<class Ops,class Init> bool OpenOriginalFileSystemStream(std::uint32_t fs,std::uint32_t out,std::uint32_t path,std::uint32_t format,std::uint32_t first,std::uint32_t flags,std::uint32_t third,std::uint32_t type,std::uint32_t extra,std::uint32_t scratch,Ops& ops,Init initialize){
  if(!ops.ReadByte(fs+52u))initialize(ops.ReadWord(ops.ReadWord(fs)+12u),fs,0u,0xffffffffu);
  if(!DecodeOriginalFileSystemMode(format,scratch+80u,ops))return false;
  if(!flags)flags=ops.ReadWord(fs+16u);
  const auto mode=ops.ReadWord(scratch+80u)&~4u;
  const auto bounded=scratch+104u,extension=scratch+376u;
  auto text=path?path:ops.ReadWord(0x82e30c60u);std::uint32_t i=0;
  for(;i<259u;++i){const auto c=ops.ReadByte(text+i);ops.WriteByte(bounded+i,c);if(!c)break;}if(i==259u)ops.WriteByte(bounded+i,0u);
  ExtractOriginalFileSystemExtension(bounded,extension,ops);
  const auto factory=FindOriginalFileSystemFactory(fs,first,flags,third,mode,extension,ops);
  ops.WriteWord(out,0u);
  const auto stream=ops.CallOriginalFileSystemStreamFactory(factory?factory:ops.ReadWord(fs+12u),0u,path,format,flags,third,type,extra);
  ops.WriteWord(out,stream);return stream!=0u;
}
// Compose the recovered singleton, known file-system virtuals and archive
// path with the prior archive owner. Unknown virtual identities remain
// explicit dispatches, never silently substituted by the known class.
template<class Ops> struct OriginalDisposalFileSystemServices {
  Ops& ops;std::uint32_t scratch;
  std::uint32_t CallOriginalDisposalFileSystem(){return GetOriginalFileSystem(ops);}
  void CallOriginalDisposalCloseStream(std::uint32_t f,std::uint32_t fs,std::uint32_t slot){
    if(f==0x826f4148u)CloseOriginalFileSystemStream(slot,ops);else ops.CallOriginalDisposalCloseStream(f,fs,slot);
  }
  void CallOriginalDisposalOpenStream(std::uint32_t f,std::uint32_t fs,std::uint32_t out,std::uint32_t path,std::uint32_t format,std::uint32_t first,std::uint32_t flags,std::uint32_t third,std::uint32_t type,std::uint32_t extra){
    if(f==0x826f4908u)(void)OpenOriginalFileSystemStream(fs,out,path,format,first,flags,third,type,extra,scratch,ops,[&](auto init,auto self,auto a,auto b){if(init==0x826ce030u)(void)InitializeOriginalFileSystem(self,a,b,ops);else ops.CallOriginalFileSystemOtherInitialize(init,self,a,b);});
    else ops.CallOriginalDisposalOpenStream(f,fs,out,path,format,first,flags,third,type,extra);
  }
};
// Exclusive, nonoverlapping path/close/file-system scratch regions required.
// Known source path mode and valid source archive topology preconditions.
template<class Ops> bool OpenOriginalDisposalArchiveWithFileSystem(std::uint32_t owner,std::uint32_t index,std::uint32_t mode,std::uint32_t close_scratch,std::uint32_t path_scratch,std::uint32_t fs_scratch,Ops& ops){
  if(!OriginalArchiveModeFits(mode))return false;
  OriginalDisposalFileSystemServices<Ops> filesystem{ops,fs_scratch};
  return OpenOriginalDisposalArchiveWithServices(owner,index,mode,close_scratch,ops,[&](auto a,auto b){(void)ReconfigureOriginalDisposalArchive(a,b,path_scratch,ops);},filesystem);
}
} // namespace hulk::eor::source_fields
