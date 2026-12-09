#pragma once
#include "eor_original_filesystem_shutdown.h"
#include <cstdlib>
#include <map>
#include <string>

inline void TestOriginalFileSystemShutdown(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  struct Ops{
    std::map<U,U> m,live;U next=0x100000u,raw=0;
    static void Check(bool b){if(!b)std::abort();}
    U ReadWord(U a){return m.at(a);} void WriteWord(U a,U v){m[a]=v;}
    U ReadByte(U a){return (ReadWord(a&~3u)>>(24u-8u*(a&3u)))&255u;}
    void WriteByte(U a,U v){auto& w=m[a&~3u];auto sh=24u-8u*(a&3u);w=(w&~(255u<<sh))|((v&255u)<<sh);}
    void Put(U p,const std::string& s){for(U i=0;i<=s.size();++i)WriteByte(p+i,i==s.size()?0u:static_cast<unsigned char>(s[i]));}
    U Alloc(U n){auto p=next;next+=(n+255u)&~255u;Check(live.emplace(p,n).second);for(U i=0;i<n;i+=4u)m[p+i]=0u;return p;}
    void Free(U p,U n){Check(live.at(p)==n);live.erase(p);}
    U AllocateVmValue(U n,U tag){Check(n==tag&&(n==12u||n==28u||n==32u));return Alloc(n);}
    void ReleaseVmValue(U p,U n,U tag){Check(n==tag);Free(p,n);}
    U CallOriginalFileSystemAllocateRecord(U n){Check(n==8u);return Alloc(n);}
    void CallOriginalFileSystemFreeRecord(U p){Free(p,8u);}
    U CallOriginalArchivePathAllocate(U n){return Alloc(n);}
    void CallOriginalArchivePathFree(U p){Free(p,live.at(p));}
    U CallOriginalSharedBufferAllocate(U n,U a){Check(!raw&&a==64u&&n==65536u);raw=Alloc(n);return raw;}
    void CallOriginalSharedBufferFree(U p){Check(raw&&p==raw);Free(p,65536u);raw=0u;}
  };
  constexpr U fs=0x20000u,arc=0x30000u,bin=0x30100u,other=0x30200u;
  for(U mode=0;mode<64u;++mode){
    Ops o;o.m={{fs,0x82072eb0u},{fs+4u,0u},{fs+8u,0u},{fs+20u,0u},{fs+52u,0u},{fs+56u,0u},{OriginalArchiveEmptyPath,0u}};
    o.Put(arc,"ARC");o.Put(bin,"BIN");o.Put(other,"ext");
    Ops::Check(InitializeOriginalFileSystemWithSharedBuffer(fs,0u,(mode&1u)?0u:0xffffffffu,o));
    for(U i=0;i<8u;++i){const auto k=(i+mode)%8u;for(U j=0;j<3u;++j){auto name=j==0u?arc:j==1u?bin:other;Ops::Check(RegisterOriginalFileSystemFactoryWithNames(fs,k,1u,0u,1u,name,0x90000000u+k*16u+j,o));Ops::Check(FindOriginalFileSystemFactory(fs,k,1u,0u,1u,name,o)==0x90000000u+k*16u+j);}}
    // Reject active stream and active buffer use without mutation or free.
    o.WriteWord(fs+20u,0xabcdefu);auto before=o.m;auto allocations=o.live;
    Ops::Check(!DestroyQuiescentOriginalFileSystem(fs,o)&&o.m==before&&o.live==allocations);
    o.WriteWord(fs+20u,0u);if(auto b=o.ReadWord(fs+56u)){o.WriteWord(b+24u,1u);before=o.m;Ops::Check(!DestroyQuiescentOriginalFileSystem(fs,o)&&o.m==before&&o.live==allocations);o.WriteWord(b+24u,0u);}
    Ops::Check(DestroyQuiescentOriginalFileSystem(fs,o)&&o.live.empty()&&!o.raw&&!o.ReadWord(fs+4u)&&!o.ReadWord(fs+8u)&&!o.ReadWord(fs+56u)&&o.ReadWord(fs)==0x82073a30u);
  }
}
