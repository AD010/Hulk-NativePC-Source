#pragma once
#include "eor_original_filesystem_registry.h"
#include <cstdlib>
#include <map>

inline void TestOriginalFileSystemRegistry(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  struct Ops{
    std::map<U,U> m,live;U next=0x100000u,inserted=0,erased=0;
    static void Check(bool b){if(!b)std::abort();}
    U ReadWord(U a){return m.at(a);} U ReadByte(U a){return (ReadWord(a&~3u)>>(24u-8u*(a&3u)))&255u;}
    void WriteWord(U a,U v){m[a]=v;} void WriteByte(U a,U v){auto& w=m[a&~3u];const auto sh=24u-8u*(a&3u);w=(w&~(255u<<sh))|((v&255u)<<sh);}
    U Alloc(U n){const U p=next;next+=256u;Check(live.emplace(p,n).second);for(U i=0;i<n;i+=4u)m[p+i]=0u;return p;}
    U CallOriginalFileSystemAllocateRecord(U n){Check(n==8u);return Alloc(n);}
    U AllocateVmValue(U n,U b){Check(n==28u&&b==28u);return Alloc(n);}
    void ReleaseVmValue(U p,U n,U b){Check(n==28u&&b==28u&&live.at(p)==n);live.erase(p);}
    U CallOriginalFileSystemBufferConstruct(U p,U n){Check(live.at(p)==28u&&n==65536u);return p;}
    // Explicit single-name boundary fixture, not a recovered string-tree insertion.
    void CallOriginalFileSystemInsertName(U t,U name,U fn,U allow){Check(!ReadWord(t)&&!ReadWord(t+4u)&&!allow);const auto n=Alloc(32u);m[t]=m[t+4u]=n;m[n+12u]=n;m[n+24u]=fn;m[n+28u]=name;++inserted;}
    void CallOriginalFileSystemEraseName(U t,U n){Check(ReadWord(t)==n&&ReadWord(t+4u)==n&&live.at(n)==32u);live.erase(n);m[t]=m[t+4u]=0u;++erased;}
    // Test-only recursive retirement to check allocation accounting.
    void DropTree(U t,U depth){OriginalOwnerRegistryStorage<Ops> tree(*this);for(auto n=ReadWord(t);n;){const auto next_node=ReadWord(n+16u),r=ReadWord(n+24u),child=ReadWord(r+4u);if(child){if(depth==3u){if(const auto q=ReadWord(child))CallOriginalFileSystemEraseName(child,q);}else DropTree(child,depth+1u);Check(live.erase(child)==1u);}Check(live.erase(r)==1u);n=next_node;}tree.ClearRegistryTable(t);}
  };
  constexpr U fs=0x20000u,arc=0x30000u,miss=0x31000u;
  for(U mode=0;mode<64u;++mode){
    Ops o;o.m={{fs+4u,0u},{fs+8u,0u},{fs+52u,0u},{arc,0x41524300u},{miss,0x42494e00u}};
    Ops::Check(InitializeOriginalFileSystemWithRegistry(fs,0u,0xffffffffu,o));const auto buffer=o.ReadWord(fs+56u),allocated=o.next;
    Ops::Check(!InitializeOriginalFileSystemWithRegistry(fs,0u,0u,o)&&o.next==allocated);
    auto find=[&](U a,U b,U c,U d,U name){return FindOriginalFileSystemFactory(fs,a,b,c,d,name,o);};
    auto reg=[&](U a,U b,U c,U d,U n,U f){Ops::Check(RegisterOriginalFileSystemFactory(fs,a,b,c,d,n,f,o));};
    Ops::Check(find(0u,1u,0u,1u,arc)==0x826f5d78u&&find(0u,1u,2u,2u,arc)==0x826f5968u&&find(0u,3u,1u,1u,arc)==0x826f5d78u&&find(1u,1u,0u,1u,arc)==0u);
    const U first=1u+(mode&3u),second=4u+(mode>>2u),fn=0x12340000u+mode;
    reg(first,second,3u,16u,0u,fn);Ops::Check(find(first,second,1u,1u,arc)==fn);
    reg(first,second,1u,16u,0u,fn+1u);Ops::Check(find(first,second,1u,2u,arc)==fn+1u);
    reg(first,second,1u,1u,0u,fn+2u);Ops::Check(find(first,second,1u,1u,arc)==fn+2u);
    reg(first,second,1u,1u,arc,fn+3u);Ops::Check(find(first,second,1u,1u,arc)==fn+3u&&find(first,second,1u,1u,miss)==fn+2u);
    reg(first,second,1u,1u,arc,fn+4u);Ops::Check(o.inserted==2u&&o.erased==1u&&find(first,second,1u,1u,arc)==fn+4u);
    const auto before=o.next;reg(first,second,1u,1u,0u,fn+5u);Ops::Check(o.next==before&&find(first,second,1u,1u,miss)==fn+5u&&find(first,second,1u,1u,arc)==fn+4u);
    for(U i=0;i<8u;++i){const U k=(i+(mode&7u))%8u+10u;reg(k,second,0u,1u,0u,k+fn);}
    for(U k=10u;k<18u;++k)Ops::Check(find(k,second,0u,1u,arc)==k+fn);
    o.DropTree(fs+4u,0u);o.ReleaseVmValue(buffer,28u,28u);Ops::Check(o.live.empty()&&!o.ReadWord(fs+4u)&&!o.ReadWord(fs+8u));
  }
}
