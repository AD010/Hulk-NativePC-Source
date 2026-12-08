#pragma once
#include "eor_original_filesystem_buffered_read.h"
#include "eor_original_filesystem_registry.h"

namespace hulk::eor::source_fields {
// USA 826F7350. Signed negative capacity becomes zero. Raw aligned storage
// comes from 826B4320, not the tagged descriptor allocator. A failed raw
// allocation still constructs the object, as in source; never read from it.
template<class Ops> std::uint32_t ConstructOriginalSharedFileBuffer(std::uint32_t b,std::uint32_t count,Ops& ops){
  if(count&0x80000000u)count=0u;
  ops.WriteWord(b,0u);ops.WriteWord(b+8u,count);ops.WriteWord(b+4u,ops.CallOriginalSharedBufferAllocate(count,64u));
  ops.WriteWord(b+24u,0u);ResetOriginalSharedFileBuffer(b,ops);return b;
}
// USA 826F72C0. The owner separately retires the 28-byte object. Must be
// quiescent: the original destructor does not wait for readers.
template<class Ops> void DestroyOriginalSharedFileBuffer(std::uint32_t b,Ops& ops){ops.CallOriginalSharedBufferFree(ops.ReadWord(b+4u));ops.WriteWord(b+4u,0u);}
// USA 826F7330. Reset the window only when this stream is its owner. The
// source deliberately retains the owner word and current use count.
template<class Ops> void ForgetOriginalSharedFileBuffer(std::uint32_t b,std::uint32_t p,Ops& ops){if(ops.ReadWord(b)==p)ResetOriginalSharedFileBuffer(b,ops);}
// Compose 826CE030 with both real source-width trees and 826F7350.
// Memory allocation remains the explicit host ABI boundary.
template<class Ops> bool InitializeOriginalFileSystemWithSharedBuffer(std::uint32_t fs,std::uint32_t flags,std::uint32_t count,Ops& ops){
  OriginalOwnerRegistryStorage<Ops> trees(ops);OriginalFileSystemNameStorage<Ops> names(ops);
  OriginalFileSystemRegistry<Ops,decltype(trees),decltype(names)> registry(ops,trees,names);
  return InitializeOriginalFileSystemWithServices(fs,flags,count,ops,[&](auto a,auto b,auto c,auto d,auto e,auto f,auto g){(void)registry.Register(a,b,c,d,e,f,g);},[&](auto b,auto n){return ConstructOriginalSharedFileBuffer(b,n,ops);});
}
template<class Ops> std::uint32_t DestroyOriginalFileStreamWithSharedBuffer(std::uint32_t p,std::uint32_t flags,bool buffered,Ops& ops){
  return DestroyOriginalFileStreamWithForget(p,flags,buffered,ops,[&](auto b,auto s){ForgetOriginalSharedFileBuffer(b,s,ops);});
}
} // namespace hulk::eor::source_fields
