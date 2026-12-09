#pragma once
#include "eor_original_dataset_entries.h"
#include <cstdlib>
#include <map>
#include <vector>
#include <string>

inline void TestOriginalDatasetEntryDecoder(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  struct Ops{
    std::map<U,U> m,live,cursor;std::map<U,std::vector<unsigned char>> input;
    std::vector<U> keys,progress,children;U next=0x100000u,workspace=0,compressed=0,destructs=0,readers=0,skipped=0,lock=0;
    static void Check(bool b){if(!b)std::abort();}
    U ReadWord(U a){return m.at(a);}void WriteWord(U a,U v){m[a]=v;}
    U ReadByte(U a){return (ReadWord(a&~3u)>>(24u-8u*(a&3u)))&255u;}U ReadHalf(U a){return (ReadByte(a)<<8u)|ReadByte(a+1u);}
    void WriteByte(U a,U v){auto& w=m[a&~3u];const auto sh=24u-8u*(a&3u);w=(w&~(255u<<sh))|((v&255u)<<sh);}
    U AllocateVmValue(U n,U b){Check(n==b);auto p=next;next+=256u;Check(live.emplace(p,n).second);for(U i=0;i<n;i+=4u)m[p+i]=0u;return p;}
    void ReleaseVmValue(U p,U n,U b){Check(n==b&&live.at(p)==n);live.erase(p);}
    void ReleaseVmStringPool(U,U,U){std::abort();}void ReleaseVmStringHeap(U){std::abort();}
    void LockOriginalDisposalTicket(U a,U t){Check(!lock&&t==0xffffffffu);lock=a;}
    void UnlockOriginalDisposalTicket(U a){Check(lock==a);lock=0u;}
    void CallOriginalResourceLifecycleVirtual(U f,U p){Check(!lock&&live.at(p)==20u);if(f==2u){Check(!ReadWord(p+16u));ReleaseVmValue(p,20u,20u);++destructs;}else Check(f==1u);}
    U CallOriginalDatasetTell(U f,U s){Check(f==0x1111u);return cursor.at(s);}
    void CallOriginalDatasetReaderConstruct(U p){WriteWord(p,0x21000u);++readers;}
    void CallOriginalDatasetReaderAttach(U p,U s,U a,U pos,U b){Check(!a&&!b&&cursor.at(s)==pos);WriteWord(p+8u,s);}
    U CallOriginalDatasetReaderPosition(U f,U r){Check(f==0x2222u);return cursor.at(ReadWord(r+8u));}
    U CallOriginalDatasetReaderTell(U r){return CallOriginalDatasetReaderPosition(0x2222u,r);}
    void CallOriginalDatasetRead(U f,U r,U d,U n){Check(f==0x3333u);auto s=ReadWord(r+8u);auto& pos=cursor.at(s);const auto& bytes=input.at(s);Check(pos<=bytes.size()&&n<=bytes.size()-pos);if(d)for(U i=0;i<n;++i)WriteByte(d+i,bytes[pos+i]);else skipped+=n;pos+=n;}
    void CallOriginalDatasetReadName(U r,U d,U n){for(U i=0;i<n;++i){CallOriginalDatasetRead(0x3333u,r,d+i,1u);if(!ReadByte(d+i))return;}std::abort();}
    void CallOriginalDatasetReadResourceName(U r,U slot){CallOriginalDatasetReadName(r,0x50000u,16u);Check(!ReadByte(0x50000u));WriteWord(slot,kOriginalEmptyString);}
    U CallOriginalDatasetFindOwner(U f,U p,U name){Check(f==0x4444u&&p==0x30000u&&ReadWord(name)==0x4d6f6465u&&ReadWord(name+4u)==0x6c730000u);return 0x40000u;}
    U Child(U key){keys.push_back(key);auto p=AllocateVmValue(20u,20u);ConstructOriginalResourceBase(p,*this);WriteWord(p,0x41000u);children.push_back(p);return p;}
    U CallOriginalDatasetLoadReference(U o,U k,U a,U b){Check(o==0x40000u&&!a&&!b);return Child(k);}
    U CallOriginalDatasetLoadEmbedded(U o,U k,U s,U n){Check(o==0x40000u&&n==3u);auto& pos=cursor.at(s);auto& bytes=input.at(s);Check(n<=bytes.size()-pos);for(U i=0;i<n;++i)Check(bytes[pos+i]==static_cast<unsigned char>(k+i));pos+=n;progress.push_back(ReadWord(0x82e685d8u));return Child(k);}
    void CallOriginalDatasetAllocateWorkspace(U f,U p,U n){Check(f==0x5555u&&p==0x60000u&&n==256u);++workspace;WriteWord(p+376u,0x61000u);}
    // Fixture supplies a decoded remainder. This is not a codec test.
    void CallOriginalDatasetCompressedConstruct(U p,U s,U w,U n){Check(s==0x20000u&&w==0x61000u&&n==256u);WriteWord(p,0x22000u);input[p]=input.at(0x23000u);cursor[p]=0u;++compressed;}
    void CallOriginalDatasetCompressedDestroy(U p){Check(cursor.at(p)==input.at(p).size());cursor.erase(p);input.erase(p);}
    void CallOriginalDatasetReaderDestroy(U p){Check(readers>0u);--readers;WriteWord(p+8u,0u);}
  };
  for(U mode=0;mode<32u;++mode){
    Ops o;o.m={{0x20000u,0x22000u},{0x22010u,0x1111u},{0x21004u,0x2222u},{0x21008u,0x3333u},{0x82e2c6dcu,0x71335577u},{0x82e685d8u,0x3f800000u},{0x820005a0u,0u},{0x820005d0u,0xbf800000u},{0x8206fe28u,0x536f756eu},{0x8206fe2cu,0x64730000u},{0x82e72ddcu,0x30000u},{0x30000u,0x31000u},{0x3104cu,0x4444u},{0x82e680c0u,0x60000u},{0x60000u,0x62000u},{0x62050u,0x5555u},{0x60000u+376u,(mode&4u)?0x61000u:0u},{0x41040u,1u},{0x4103cu,2u}};
    auto& main=o.input[0x20000u];o.cursor[0x20000u]=0u;auto& rest=o.input[0x23000u];
    auto word=[](auto& b,U v){for(int i=24;i>=0;i-=8)b.push_back(static_cast<unsigned char>(v>>i));};
    auto name=[](auto& b,const std::string& s){b.insert(b.end(),s.begin(),s.end());b.push_back(0u);};
    auto group=[&](auto& b,U key){name(b,"Models");word(b,1u);word(b,key);word(b,3u);word(b,2u);b.push_back(0xaau);b.push_back(0xbbu);for(U i=0;i<3u;++i)b.push_back(static_cast<unsigned char>(key+i));};
    const auto format=mode%4u;const U k=0x100u+mode;
    word(main,0u);main.push_back(static_cast<unsigned char>(format));word(main,256u);word(main,format==3u?0u:2u);name(main,"");
    U expected_skip=0u;
    if(format==0u){name(main,"Sounds");group(main,k);expected_skip=2u;}
    else if(format==1u){group(main,k);group(rest,k+1u);expected_skip=4u;const auto limit=static_cast<U>(main.size());for(U i=0;i<4u;++i)main[i]=static_cast<unsigned char>(limit>>(24u-8u*i));}
    else if(format==2u){for(U i=0;i<2u;++i){name(main,"Models");word(main,1u);word(main,k+i);}}
    const U bytes=static_cast<U>(main.size()+rest.size());
    auto release=[&](U p){OriginalDisposalResourceServices<Ops>(o).Release(p);};
    const auto dataset=CreateOriginalDataset(0x20000u,bytes,o,[&](U p,U s,U n){LoadOriginalDatasetPayloadWithDecoder(p,s,n,0x70000u,0x71000u,o,release);});
    Ops::Check(o.cursor.at(0x20000u)==main.size()&&!o.readers&&o.skipped==expected_skip&&o.compressed==U(format==1u)&&o.workspace==U(format==1u&&!(mode&4u)));
    Ops::Check(o.ReadWord(0x82e2c6dcu)==0x71335577u&&o.ReadWord(0x82e685d8u)==0xbf800000u&&o.keys.size()==(format==0u?1u:format==3u?0u:2u));
    for(U i=0;i<o.keys.size();++i)Ops::Check(o.keys[i]==k+i);
    U node=o.ReadWord(dataset+20u);for(auto p:o.children){Ops::Check(node&&o.ReadWord(node)==p&&o.ReadWord(p+16u)==1u);node=o.ReadWord(node+8u);}Ops::Check(!node);
    DeleteOriginalDataset(dataset,1u,o,release);Ops::Check(o.live.empty()&&o.destructs==o.children.size()&&!o.lock);
  }
}
