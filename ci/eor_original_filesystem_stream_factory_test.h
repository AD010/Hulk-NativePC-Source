#pragma once
#include "eor_original_filesystem_stream_factory.h"
#include "eor_original_filesystem_registry.h"
#include <cstdlib>
#include <map>
#include <string>

inline void TestOriginalFileSystemStreamFactories(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  struct Ops{
    std::map<U,U> m,live;U next=0x100000u,mode=0,base=0,opens=0,deletes=0,descriptors=0,selected=0;
    static void Check(bool v){if(!v)std::abort();}
    U ReadWord(U a){return m.at(a);} U ReadByte(U a){return (ReadWord(a&~3u)>>(24u-8u*(a&3u)))&255u;}
    void WriteWord(U a,U v){m[a]=v;} void WriteByte(U a,U v){auto& w=m[a&~3u];const auto sh=24u-8u*(a&3u);w=(w&~(255u<<sh))|((v&255u)<<sh);}
    void Put(U p,const std::string& s){for(U i=0;i<s.size();++i)WriteByte(p+i,static_cast<unsigned char>(s[i]));WriteByte(p+static_cast<U>(s.size()),0u);}
    U Alloc(U n){const U p=next;next+=(n+255u)&~255u;Check(live.emplace(p,n).second);for(U i=0;i<n;i+=4u)m[p+i]=0u;return p;}
    void Free(U p,U n){Check(live.at(p)==n);live.erase(p);}
    U AllocateVmValue(U n,U b){Check((n==28u&&b==28u)||(n==32u&&b==32u)||(n==796u&&b==1u)||(n==824u&&b==29u));if(n>=796u&&(mode&1u))return 0u;return Alloc(n);}
    void ReleaseVmValue(U p,U n,U b){Check(n==b);Free(p,n);}
    U CallOriginalFileSystemAllocateRecord(U n){Check(n==8u);return Alloc(n);}
    U CallOriginalFileSystemBufferConstruct(U p,U n){Check(n==65536u);return p;}
    U CallOriginalArchivePathAllocate(U n){return Alloc(n);}
    void CallOriginalArchivePathFree(U p){Free(p,live.at(p));}
    void CallOriginalFileSystemInitializeAllocator(){std::abort();} void CallOriginalFileSystemLockInit(U){std::abort();} void CallOriginalFileSystemRegisterExit(U){std::abort();}
    void CallOriginalFileStreamBaseConstruct(U p){Check(live.count(p)==1u);++base;}
    U CallOriginalFileStreamOpen(U p,U path,U fmt,U flags,U third,U kind,U error){Check(live.count(p)&&path==0x30000u&&ReadByte(fmt)==114u&&ReadByte(fmt+1u)==98u&&!ReadByte(fmt+2u)&&flags==1u&&!third&&kind==8u&&!error);++opens;return mode&2u?0u:1u;}
    U CallOriginalFileStreamMode(U f,U p){Check(f==0x2222u&&live.at(p)==824u);return mode&4u?2u:1u;}
    void CallOriginalFileStreamDelete(U f,U p,U n){Check(f==0x1111u&&n==1u);Free(p,live.at(p));++deletes;}
    U CallOriginalDisposalDescriptorAllocate(U a,U b,U n,U align){Check(!a&&!b&&n==65536u&&align==64u);if(mode&8u)return 0u;++descriptors;return Alloc(n)|1u;}
    void CallOriginalDisposalDescriptorRelease(U d){if(d){Free(d&~1u,65536u);--descriptors;}}
    U CallOriginalFileSystemStreamFactory(U f,U p,U path,U fmt,U flags,U third,U kind,U type){selected=f;if(f==0x826f5968u)return CreateOriginalFileStream(p,path,fmt,flags,third,kind,0x9500u,*this);Check(f==0x826f5d78u);return CreateOriginalBufferedFileStream(p,path,fmt,flags,third,kind,type,0x9500u,*this);}
    void Drop(U t,U depth){OriginalOwnerRegistryStorage<Ops> ints(*this);OriginalFileSystemNameStorage<Ops> names(*this);for(auto n=ReadWord(t);n;){const auto next_node=ReadWord(n+16u),record=ReadWord(n+24u),child=ReadWord(record+4u);if(child){if(depth==3u)names.ClearRegistryTable(child);else Drop(child,depth+1u);Free(child,8u);}Free(record,8u);n=next_node;}ints.ClearRegistryTable(t);}
  };
  constexpr U fs=0x20000u,out=0x29000u,fmt=0x30040u;
  for(U mode=0;mode<128u;++mode){
    Ops o;o.mode=mode;o.m={{fs+4u,0u},{fs+8u,0u},{fs+52u,0u},{0x82ed3170u,fs},{0x82ed362cu,0x7654u},{OriginalArchiveEmptyPath,0u},{out,0xdeadbeefu}};
    o.m[fs]=OriginalFileSystemVtable;o.m[OriginalFileSystemVtable+12u]=0x826ce030u;
    for(U v:{0x82073a48u,0x82073aa0u}){o.m[v]=0x1111u;o.m[v+28u]=0x2222u;}
    o.Put(0x82073a2cu,"r+b");o.Put(0x82073a28u,"r+");o.Put(0x82002dd0u,"rb");o.Put(fmt,"rb");o.Put(0x30000u,"data\\test.ARC");
    const bool buffered=!(mode&16u);const U type=(mode>>5u)&3u;
    // Real registry initialization, then override one extension to select
    // the unbuffered factory. The leaf open is a modeled ABI boundary.
    Ops::Check(InitializeOriginalFileSystemWithNames(fs,0u,0xffffffffu,o));const U shared=o.ReadWord(fs+56u);if(mode&64u)o.WriteWord(fs+56u,0u);
    o.Put(0x30100u,"ARC");if(!buffered)Ops::Check(RegisterOriginalFileSystemFactoryWithNames(fs,0u,1u,0u,1u,0x30100u,0x826f5968u,o));
    const bool result=OpenOriginalFileSystemStream(fs,out,0x30000u,fmt,0u,1u,0u,8u,type,0x9800u,o,[&](auto,auto,auto,auto){std::abort();});
    const bool borrow=type==1u&&!(mode&64u),valid=!(mode&3u)&&(!buffered||(!(mode&4u)&&type<3u&&(borrow||!(mode&8u))));
    Ops::Check(result==valid&&o.selected==(buffered?0x826f5d78u:0x826f5968u)&&o.base==U(!(mode&1u))&&o.opens==o.base);
    if(result){const auto p=o.ReadWord(out);if(buffered){Ops::Check(o.ReadWord(p+812u)==(borrow?shared:0u));ReleaseOriginalBufferedFileStream(p,o);}o.CallOriginalFileStreamDelete(0x1111u,p,1u);}else Ops::Check(!o.ReadWord(out));
    Ops::Check(o.deletes==o.base&&!o.descriptors);o.Drop(fs+4u,0u);o.ReleaseVmValue(shared,28u,28u);Ops::Check(o.live.empty());
  }
}
