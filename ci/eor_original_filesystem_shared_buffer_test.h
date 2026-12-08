#pragma once
#include "eor_original_filesystem_shared_buffer.h"
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <vector>

inline void TestOriginalSharedFileBuffer(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  struct Ops{
    std::map<U,U> m,live;std::array<std::FILE*,2> files{};std::array<U,2> reads{};std::vector<unsigned char> bytes=std::vector<unsigned char>(0x50000u);U next=0x100000u,lock=0,raw=0;
    static void Check(bool b){if(!b)std::abort();}
    U ReadWord(U a){return m.at(a);} void WriteWord(U a,U v){m[a]=v;}
    U ReadByte(U a){return (ReadWord(a&~3u)>>(24u-8u*(a&3u)))&255u;}
    void WriteByte(U a,U v){auto& w=m[a&~3u];auto sh=24u-8u*(a&3u);w=(w&~(255u<<sh))|((v&255u)<<sh);}
    U AllocateVmValue(U n,U tag){Check(n==tag&&(n==12u||n==28u||n==32u));auto p=next;next+=256u;Check(live.emplace(p,n).second);for(U i=0;i<n;i+=4u)m[p+i]=0u;return p;}
    void Free(U p,U n){Check(live.at(p)==n);live.erase(p);}
    void ReleaseVmValue(U p,U n,U tag){Check(n==tag);Free(p,n);}
    U CallOriginalFileSystemAllocateRecord(U n){Check(n==8u);auto p=next;next+=256u;Check(live.emplace(p,n).second);m[p]=m[p+4u]=0u;return p;}
    U CallOriginalArchivePathAllocate(U){std::abort();} void CallOriginalArchivePathFree(U){std::abort();}
    U CallOriginalSharedBufferAllocate(U n,U a){Check(!raw&&n==65536u&&a==64u);raw=0x10000u;return raw;}
    void CallOriginalSharedBufferFree(U p){Check(raw&&p==raw&&!lock);raw=0u;}
    void CallOriginalFileSystemInitializeAllocator(){std::abort();} void CallOriginalFileSystemLockInit(U){std::abort();} void CallOriginalFileSystemRegisterExit(U){std::abort();}
    void CopyOriginalFileStreamBytes(U d,U s,U n){Check(raw&&s>=raw&&s+n<=raw+65536u&&d+n<=bytes.size());std::copy_n(bytes.begin()+s,n,bytes.begin()+d);}
    void LockOriginalDisposalTicket(U a,U t){Check(!lock&&(a==OriginalBufferedReadLock||a==0x20018u)&&t==0xffffffffu);lock=a;}
    void UnlockOriginalDisposalTicket(U a){Check(lock==a);lock=0u;}
    U CallOriginalFileStreamRead(U h,U d,U n,U out,U over){Check(lock==OriginalBufferedReadLock&&h>=1u&&h<=2u&&files[h-1u]&&d==raw&&n<=65536u&&!over);++reads[h-1u];auto got=std::fread(bytes.data()+d,1,n,files[h-1u]);WriteWord(out,static_cast<U>(got));return std::ferror(files[h-1u])?0u:1u;}
    U CallOriginalFileStreamSetPointer(U h,U offset,U hi,U origin){Check(h>=1u&&h<=2u&&files[h-1u]&&!hi&&origin<=2u);auto f=files[h-1u];if(std::fseek(f,static_cast<long>(offset),origin==0u?SEEK_SET:origin==1u?SEEK_CUR:SEEK_END))return 0xffffffffu;auto pos=std::ftell(f);return pos<0?0xffffffffu:static_cast<U>(pos);}
    U CallOriginalFileStreamErrorName(U,U){std::abort();} U CallOriginalFileStreamErrorCode(){std::abort();} void CallOriginalFileStreamSetError(U){std::abort();} void CallOriginalFileStreamReport(U){std::abort();}
    void CallOriginalDisposalCloseHandle(U h){Check(h>=1u&&h<=2u&&files[h-1u]&&!lock&&std::fclose(files[h-1u])==0);files[h-1u]=nullptr;}
    void CallOriginalDisposalDescriptorRelease(U d){Check(!d);}
    void CallOriginalFileStreamDelete(U f,U p,U n){Check(f==0x826f5d18u&&n==1u);(void)DestroyOriginalFileStreamWithSharedBuffer(p,0u,true,*this);}
    // Test-only teardown of registry records. Source full filesystem
    // destructor is outside this checkpoint.
    void Drop(U t,U depth){OriginalOwnerRegistryStorage<Ops> ints(*this);OriginalFileSystemNameStorage<Ops> names(*this);for(auto n=ReadWord(t);n;){const auto next_node=ReadWord(n+16u),record=ReadWord(n+24u),child=ReadWord(record+4u);if(child){if(depth==3u)names.ClearRegistryTable(child);else Drop(child,depth+1u);Free(child,8u);}Free(record,8u);n=next_node;}ints.ClearRegistryTable(t);}
  };
  constexpr U fs=0x20000u,p=0x60000u,q=0x61000u,dst=0x30000u,flag=0x62000u,out=0x62004u;
  for(U mode=0;mode<16u;++mode){
    Ops o;o.m={{OriginalFileSystemGlobal,fs},{fs+4u,0u},{fs+8u,0u},{fs+20u,0u},{fs+52u,0u},{fs+56u,0u},{0x82ed3620u,0u},{0x82ed3624u,0u},{0x82ed3628u,0u},{OriginalArchiveEmptyPath,0u},{0x82073aa0u,0x826f5d18u},{0x82073a94u,0u},{0x82073a98u,1u},{0x82073a9cu,2u}};
    Ops::Check(InitializeOriginalFileSystemWithSharedBuffer(fs,0u,0xffffffffu,o));auto b=o.ReadWord(fs+56u);Ops::Check(b&&o.raw&&o.ReadWord(b+4u)==o.raw&&o.ReadWord(b+8u)==65536u);
    auto setup=[&](U stream,U index,U seed){auto file=std::tmpfile();Ops::Check(file);o.files[index]=file;std::vector<unsigned char> data(70000u);for(U i=0;i<data.size();++i)data[i]=static_cast<unsigned char>((i+seed)&255u);Ops::Check(std::fwrite(data.data(),1,data.size(),file)==data.size()&&std::fflush(file)==0&&std::fseek(file,0,SEEK_SET)==0);o.m[stream+792u]=index+1u;o.m[stream+796u]=0u;o.m[stream+812u]=b;o.m[stream+820u]=4096u;o.m[stream+808u]=0u;RegisterOriginalFileStream(stream,o);o.m[stream]=0x82073aa0u;};
    setup(p,0u,mode);setup(q,1u,mode+71u);
    auto read=[&](U stream,U pos,U seed){SeekOriginalBufferedFileStream(stream,pos,0u,o);Ops::Check(ReadOriginalBufferedFileStream<true>(stream,dst,20u,flag,out,o)==20u&&!o.lock&&!o.ReadWord(b+24u));for(U i=0;i<20u;++i)Ops::Check(o.bytes[dst+i]==static_cast<unsigned char>((pos+i+seed)&255u));};
    read(p,100u,mode);read(p,120u,mode);Ops::Check(o.reads[0]==1u);
    read(q,100u,mode+71u);read(p,100u,mode);Ops::Check(o.reads[0]==2u&&o.reads[1]==1u&&o.ReadWord(b)==p);
    CloseOriginalBufferedFileStream(q,o);Ops::Check(o.ReadWord(b+20u)==4096u&&o.ReadWord(0x82ed3620u)==1u);
    CloseOriginalBufferedFileStream(p,o);Ops::Check(o.ReadWord(b)==p&&!o.ReadWord(b+20u)&&!o.ReadWord(b+12u)&&!o.ReadWord(b+16u)&&!o.ReadWord(fs+20u)&&!o.ReadWord(0x82ed3620u));
    setup(p,0u,mode+137u);read(p,100u,mode+137u);Ops::Check(o.reads[0]==3u);CloseOriginalBufferedFileStream(p,o);
    DestroyOriginalSharedFileBuffer(b,o);Ops::Check(!o.raw&&!o.ReadWord(b+4u));o.ReleaseVmValue(b,28u,28u);o.WriteWord(fs+56u,0u);o.Drop(fs+4u,0u);Ops::Check(o.live.empty()&&!o.files[0]&&!o.files[1]&&!o.lock&&o.ReadWord(0x82ed3624u)==2u);
  }
}
