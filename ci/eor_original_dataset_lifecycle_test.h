#pragma once
#include "eor_original_dataset_lifecycle.h"
#include <cstdlib>
#include <map>
#include <vector>

inline void TestOriginalDatasetLifecycle(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  struct Ops{
    std::map<U,U> m,live;std::vector<U> deleted;U next=0x100000u,group=0,word=0,loads=0,retains=0,lock=0;
    static void Check(bool b){if(!b)std::abort();}
    U ReadWord(U a){return m.at(a);}void WriteWord(U a,U v){m[a]=v;}
    U ReadByte(U a){return (ReadWord(a&~3u)>>(24u-8u*(a&3u)))&255u;}
    U ReadHalf(U a){return (ReadByte(a)<<8u)|ReadByte(a+1u);}
    void WriteByte(U a,U v){auto& w=m[a&~3u];auto sh=24u-8u*(a&3u);w=(w&~(255u<<sh))|((v&255u)<<sh);}
    U AllocateVmValue(U n,U b){Check(n==b);auto p=next;next+=256u;Check(live.emplace(p,n).second);for(U i=0;i<n;i+=4u)m[p+i]=0;return p;}
    void ReleaseVmValue(U p,U n,U b){Check(n==b&&live.at(p)==n);live.erase(p);}
    void ReleaseVmStringPool(U p,U n,U b){Check(b==n%53u&&live.at(p)==n);live.erase(p);}
    void ReleaseVmStringHeap(U){std::abort();}
    void LockOriginalDisposalTicket(U a,U t){Check(!lock&&t==0xffffffffu);lock=a;}
    void UnlockOriginalDisposalTicket(U a){Check(lock==a);lock=0u;}
    void CallOriginalResourceLifecycleVirtual(U f,U p){Check(!lock&&live.at(p)==20u);if(f==0x1111u){++retains;return;}Check(f==0x2222u&&!ReadWord(p+16u));deleted.push_back(p);ReleaseVmValue(p,20u,20u);}
    void CallOriginalDatasetReadName(U r,U out,U n){Check(r==0x20000u&&n==128u&&group<4u);WriteWord(out,0x41424300u+(group++<<8u));word=0u;}
    U CallOriginalDatasetFindOwner(U f,U manager,U name){Check(f==0x3333u&&manager==0x30000u&&ReadWord(name)==0x41424300u+((group-1u)<<8u));return 0x40000u;}
    void CallOriginalDatasetRead(U f,U r,U out,U n){Check(f==0x4444u&&r==0x20000u&&n==4u);WriteWord(out,word++==0u?3u:word-2u);}
    U CallOriginalDatasetLoadReference(U owner,U key,U a,U b){Check(owner==0x40000u&&key<3u&&!a&&!b);++loads;if(key==2u)return 0u;auto p=ReadWord(0x41000u+4u*key);WriteWord(p+16u,ReadWord(p+16u)+1u);return p;}
  };
  for(U mode=0;mode<64u;++mode){
    Ops o;o.m={{0x82e2c6dcu,0x71234567u},{0x82e72ddcu,0x30000u},{0x30000u,0x31000u},{0x3104cu,0x3333u},{0x20000u,0x21000u},{0x21008u,0x4444u},{0x50040u,0x1111u},{0x5003cu,0x2222u}};
    for(U i=0;i<2u;++i){auto p=o.AllocateVmValue(20u,20u);ConstructOriginalResourceBase(p,o);o.WriteWord(p,0x50000u);o.WriteWord(0x41000u+4u*i,p);}
    auto release=[&](U p){OriginalDisposalResourceServices<Ops>(o).Release(p);};
    const U a=CreateOriginalDataset(0x20000u,100u,o,[&](U p,U s,U n){Ops::Check(p&&s==0x20000u&&n==100u);LoadOriginalDatasetReferences(p,s,mode%3u,0x60000u,o);});
    const U b=CreateOriginalDataset(0x20000u,200u,o,[&](U p,U s,U n){Ops::Check(p&&s==0x20000u&&n==200u);LoadOriginalDatasetReferences(p,s,1u+(mode&1u),0x60000u,o);});
    const U groups=mode%3u+1u+(mode&1u);
    Ops::Check(o.loads==3u*groups&&o.ReadWord(0x82e2c6dcu)==0x71234567u&&o.ReadWord(a)==OriginalDatasetVtable&&o.ReadWord(b)==OriginalDatasetVtable);
    MergeOriginalDisposalResource(a,b,o);Ops::Check(!o.ReadWord(b+20u));DeleteOriginalDataset(b,1u,o,release);
    // Parent owns each appended child reference exactly once, even if the
    // same object occurs in several groups. Keep the caller's original refs.
    U count=0;for(U q=o.ReadWord(a+20u);q;q=o.ReadWord(q+8u))++count;
    Ops::Check(count==2u*groups&&o.ReadWord(o.ReadWord(0x41000u)+16u)==groups+1u);
    const auto str=o.AllocateVmValue(16u,16u);o.WriteWord(str,0x00100000u);o.WriteWord(a+4u,str+2u);
    DeleteOriginalDataset(a,mode&1u,o,release);
    Ops::Check(!o.ReadWord(a+20u)&&o.ReadWord(a+4u)==kOriginalEmptyString&&o.ReadWord(a)==0x82001288u&&!o.live.count(str));
    if(!(mode&1u))o.ReleaseVmValue(a,24u,24u);
    for(U i=0;i<2u;++i){auto p=o.ReadWord(0x41000u+4u*i);Ops::Check(o.ReadWord(p+16u)==1u);release(p);}
    Ops::Check(o.deleted.size()==2u&&o.retains==2u*groups+2u&&o.live.empty()&&!o.lock);
  }
}
