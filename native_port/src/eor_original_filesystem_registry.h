#pragma once
#include "eor_original_disposal_filesystem.h"
#include "eor_original_owner_registry_storage.h"
#include "eor_original_filesystem_name_storage.h"

namespace hulk::eor::source_fields {
// USA 826F4ED0 and nested 826F4E30/826F4D80/826F4C60/826F4A40.
// A record is two words: fallback factory, optional child tree. The root
// always has a child; third=3 and mode=16 select fallback at their parents.
// A nonzero extension selects a separate string-key tree. Raw 8-byte
// allocation and name-tree insert/erase remain explicit services. Original
// requires successful allocations and external serialization of registry.
template<class Ops,class Trees,class Names=Ops> class OriginalFileSystemRegistry {
  using U=std::uint32_t;
  Ops& ops; Trees& trees; Names& names;
  U NewRecord(){return ops.CallOriginalFileSystemAllocateRecord(8u);}
  U NewTree(){auto t=NewRecord();if(t){ops.WriteWord(t,0u);ops.WriteWord(t+4u,0u);}return t;}
  U Find(U t,U k){auto n=FindOriginalDisposalResourceNode(t,k,ops);return n?ops.ReadWord(n+24u):0u;}
  U Child(U r){auto t=ops.ReadWord(r+4u);if(!t){t=NewTree();ops.WriteWord(r+4u,t);}return t;}
  void Insert(U t,U key,U r){(void)trees.InsertRegistryEntry(t,key,r,0u);}
  void AddMode(U t,U key,U name,U fn){
    auto r=NewRecord();
    ops.WriteWord(r,name?0u:fn);
    if(!name)ops.WriteWord(r+4u,0u);
    else{auto child=NewTree();ops.WriteWord(r+4u,child);names.CallOriginalFileSystemInsertName(child,name,fn,0u);}
    Insert(t,key,r);
  }
  void AddThird(U t,U key,U mode,U name,U fn){
    auto r=NewRecord();ops.WriteWord(r,mode==16u?fn:0u);
    if(mode==16u)ops.WriteWord(r+4u,0u);
    else{auto child=NewTree();ops.WriteWord(r+4u,child);AddMode(child,mode,name,fn);}
    Insert(t,key,r);
  }
  void AddSecond(U t,U key,U third,U mode,U name,U fn){
    auto r=NewRecord();ops.WriteWord(r,third==3u?fn:0u);
    if(third==3u)ops.WriteWord(r+4u,0u);
    else{auto child=NewTree();ops.WriteWord(r+4u,child);AddThird(child,third,mode,name,fn);}
    Insert(t,key,r);
  }
 public:
  OriginalFileSystemRegistry(Ops& o,Trees& t):ops(o),trees(t),names(o){}
  OriginalFileSystemRegistry(Ops& o,Trees& t,Names& n):ops(o),trees(t),names(n){}
  bool Register(U fs,U first,U second,U third,U mode,U name,U fn){
    const auto root=fs+4u;auto a=Find(root,first);
    if(!a){a=NewRecord();ops.WriteWord(a,0u);const auto t=NewTree();ops.WriteWord(a+4u,t);AddSecond(t,second,third,mode,name,fn);Insert(root,first,a);return true;}
    auto t=ops.ReadWord(a+4u),b=Find(t,second);
    if(!b){AddSecond(t,second,third,mode,name,fn);return true;}
    if(third==3u){ops.WriteWord(b,fn);return true;}
    t=Child(b);auto c=Find(t,third);
    if(!c){AddThird(t,third,mode,name,fn);return true;}
    if(mode==16u){ops.WriteWord(c,fn);return true;}
    t=Child(c);auto d=Find(t,mode);
    if(!d){AddMode(t,mode,name,fn);return true;}
    if(!name){ops.WriteWord(d,fn);return true;}
    t=Child(d);if(auto n=FindOriginalFileSystemNameNode(t,name,0u,ops))names.CallOriginalFileSystemEraseName(t,n);
    names.CallOriginalFileSystemInsertName(ops.ReadWord(d+4u),name,fn,0u);return true;
  }
};
// Real integer-node implementation, not a second cache. Name storage is
// still the explicit source-width string-tree service (32-byte nodes).
template<class Ops> bool RegisterOriginalFileSystemFactory(std::uint32_t fs,std::uint32_t first,std::uint32_t second,std::uint32_t third,std::uint32_t mode,std::uint32_t name,std::uint32_t fn,Ops& ops){
  OriginalOwnerRegistryStorage<Ops> trees(ops);OriginalFileSystemRegistry<Ops,decltype(trees)> registry(ops,trees);
  return registry.Register(fs,first,second,third,mode,name,fn);
}
template<class Ops> bool InitializeOriginalFileSystemWithRegistry(std::uint32_t fs,std::uint32_t flags,std::uint32_t count,Ops& ops){
  OriginalOwnerRegistryStorage<Ops> trees(ops);OriginalFileSystemRegistry<Ops,decltype(trees)> registry(ops,trees);
  return InitializeOriginalFileSystemWithRegistration(fs,flags,count,ops,[&](auto a,auto b,auto c,auto d,auto e,auto f,auto g){(void)registry.Register(a,b,c,d,e,f,g);});
}
// Full integer and string source-width tree composition. The older entry
// points retain their explicit name-service interface for existing callers.
template<class Ops> bool RegisterOriginalFileSystemFactoryWithNames(std::uint32_t fs,std::uint32_t first,std::uint32_t second,std::uint32_t third,std::uint32_t mode,std::uint32_t name,std::uint32_t fn,Ops& ops){
  OriginalOwnerRegistryStorage<Ops> trees(ops);OriginalFileSystemNameStorage<Ops> names(ops);
  OriginalFileSystemRegistry<Ops,decltype(trees),decltype(names)> registry(ops,trees,names);
  return registry.Register(fs,first,second,third,mode,name,fn);
}
template<class Ops> bool InitializeOriginalFileSystemWithNames(std::uint32_t fs,std::uint32_t flags,std::uint32_t count,Ops& ops){
  OriginalOwnerRegistryStorage<Ops> trees(ops);OriginalFileSystemNameStorage<Ops> names(ops);
  OriginalFileSystemRegistry<Ops,decltype(trees),decltype(names)> registry(ops,trees,names);
  return InitializeOriginalFileSystemWithRegistration(fs,flags,count,ops,[&](auto a,auto b,auto c,auto d,auto e,auto f,auto g){(void)registry.Register(a,b,c,d,e,f,g);});
}
} // namespace hulk::eor::source_fields
