#pragma once
#include "eor_original_filesystem_stream_io.h"
#include "eor_original_filesystem_registry.h"
#include <cstdlib>
#include <map>
#include <string>

inline void TestOriginalFileSystemStreamIo(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  struct Ops{
    std::map<U,U> m,live;U next=0x100000u,mode=0,base=0,opens=0,deletes=0,descriptors=0,selected=0,lock=0,closes=0,forgets=0,handle=0;
    static void Check(bool v){if(!v)std::abort();}
    U ReadWord(U a){return m.at(a);} U ReadByte(U a){return (ReadWord(a&~3u)>>(24u-8u*(a&3u)))&255u;}
    void WriteWord(U a,U v){m[a]=v;} void WriteByte(U a,U v){auto& w=m[a&~3u];const auto sh=24u-8u*(a&3u);w=(w&~(255u<<sh))|((v&255u)<<sh);}
    void Put(U p,const std::string& s){for(U i=0;i<s.size();++i)WriteByte(p+i,static_cast<unsigned char>(s[i]));WriteByte(p+static_cast<U>(s.size()),0u);}
    U Alloc(U n){const U p=next;next+=(n+255u)&~255u;Check(live.emplace(p,n).second);for(U i=0;i<n;i+=4u)m[p+i]=0u;return p;}
    void Free(U p,U n){Check(live.at(p)==n);live.erase(p);}
    U AllocateVmValue(U n,U b){Check((n==12u&&b==12u)||(n==28u&&b==28u)||(n==32u&&b==32u)||(n==796u&&b==1u)||(n==824u&&b==29u));if(n>=796u&&(mode&1u))return 0u;return Alloc(n);}
    void ReleaseVmValue(U p,U n,U b){Check(n==b);Free(p,n);}
    U CallOriginalFileSystemAllocateRecord(U n){Check(n==8u);return Alloc(n);}
    U CallOriginalFileSystemBufferConstruct(U p,U n){Check(n==65536u);return p;}
    U CallOriginalArchivePathAllocate(U n){return Alloc(n);}
    void CallOriginalArchivePathFree(U p){Free(p,live.at(p));}
    void CallOriginalFileSystemInitializeAllocator(){std::abort();} void CallOriginalFileSystemLockInit(U){std::abort();} void CallOriginalFileSystemRegisterExit(U){std::abort();}
    void LockOriginalDisposalTicket(U a,U t){Check(!lock&&a==0x20018u&&t==0xffffffffu);lock=a;}
    void UnlockOriginalDisposalTicket(U a){Check(lock==a);lock=0u;}
    void CallOriginalFileStreamForgetBuffer(U b,U p){Check(lock==0x20018u&&live.count(b)&&live.count(p));++forgets;}
    U CallOriginalFileStreamOpenHandle(U path,U access,U share,U security,U disp,U attr,U template_handle){Check(!lock&&path==0x30000u&&access==0x80000000u&&share==3u&&!security&&disp==3u&&attr==128u&&!template_handle&&ReadWord(0x82ed3620u)==1u);++opens;if(mode&2u)return 0xffffffffu;handle=0x7777u;return handle;}
    U CallOriginalFileStreamErrorCode(){std::abort();}
    void CallOriginalFileStreamSetError(U){std::abort();}
    void CallOriginalFileStreamReport(U){std::abort();}
    void CallOriginalFileStreamSplitPath(U path,U drive,U dir,U stem,U ext){Check(path==0x30000u&&!lock);Put(drive,"");Put(dir,"data\\");Put(stem,"test");Put(ext,".ARC");}
    U CallOriginalFileStreamMode(U f,U p){Check(f==0x2222u&&live.count(p));return mode&4u?2u:1u;}
    void CallOriginalFileStreamSeek(U,U,U,U){std::abort();}
    void CallOriginalDisposalCloseHandle(U h){Check(h==handle&&handle&&!lock);handle=0u;++closes;}
    // Recovered base unregister is used; class-specific virtual destruction
    // remains a boundary. Source direct factory deletion does not call close.
    void CallOriginalFileStreamDelete(U f,U p,U n){Check(f==0x1111u&&n==1u);UnregisterOriginalFileStream(p,*this);Free(p,live.at(p));++deletes;}
    U CallOriginalDisposalDescriptorAllocate(U a,U b,U n,U align){Check(!a&&!b&&n==65536u&&align==64u);if(mode&8u)return 0u;++descriptors;return Alloc(n)|1u;}
    void CallOriginalDisposalDescriptorRelease(U d){if(d){Free(d&~1u,65536u);--descriptors;}}
    U CallOriginalFileSystemStreamFactory(U f,U p,U path,U fmt,U flags,U third,U kind,U type){selected=f;OriginalFileStreamIoServices<Ops> services{*this,0x9600u};if(f==0x826f5968u)return CreateOriginalFileStreamWithServices(p,path,fmt,flags,third,kind,0x9500u,*this,services);Check(f==0x826f5d78u);return CreateOriginalBufferedFileStreamWithServices(p,path,fmt,flags,third,kind,type,0x9500u,*this,services);}
    void Drop(U t,U depth){OriginalOwnerRegistryStorage<Ops> ints(*this);OriginalFileSystemNameStorage<Ops> names(*this);for(auto n=ReadWord(t);n;){const auto next_node=ReadWord(n+16u),record=ReadWord(n+24u),child=ReadWord(record+4u);if(child){if(depth==3u)names.ClearRegistryTable(child);else Drop(child,depth+1u);Free(child,8u);}Free(record,8u);n=next_node;}ints.ClearRegistryTable(t);}
  };
  constexpr U fs=0x20000u,out=0x29000u,fmt=0x30040u;
  for(U mode=0;mode<128u;++mode){
    Ops o;o.mode=mode;o.m={{fs+4u,0u},{fs+8u,0u},{fs+52u,0u},{fs+20u,0u},{0x82ed3620u,0u},{0x82ed3624u,0u},{0x82ed3628u,0u},{0x82ed3170u,fs},{0x82ed362cu,0x7654u},{OriginalArchiveEmptyPath,0u},{out,0xdeadbeefu}};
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
    Ops::Check(result==valid&&o.selected==(buffered?0x826f5d78u:0x826f5968u)&&o.opens==U(!(mode&1u)));
    if(result){const auto p=o.ReadWord(out);Ops::Check(o.ReadWord(0x82ed3620u)==1u&&o.ReadWord(o.ReadWord(fs+20u))==p&&o.ReadWord(p+792u)==0x7777u&&o.ReadByte(p+519u)==65u);if(buffered){Ops::Check(o.ReadWord(p+812u)==(borrow?shared:0u));ReleaseOriginalBufferedFileStream(p,o);}CloseOriginalFileStreamHandle(p,o);}else Ops::Check(!o.ReadWord(out));
    Ops::Check(o.deletes==U(!(mode&1u))&&!o.descriptors&&!o.lock&&!o.ReadWord(fs+20u)&&!o.ReadWord(0x82ed3620u)&&o.ReadWord(0x82ed3624u)==U(!(mode&1u))&&o.forgets==U(!(mode&1u)&&!(mode&64u))&&o.closes==U(result));
    // A post-open failure can leave an OS handle at the modeled deletion
    // boundary; the fixture deliberately does not claim that source closes it.
    Ops::Check(bool(o.handle)==(!result&&!(mode&3u)));o.Drop(fs+4u,0u);o.ReleaseVmValue(shared,28u,28u);Ops::Check(o.live.empty());
  }
}
