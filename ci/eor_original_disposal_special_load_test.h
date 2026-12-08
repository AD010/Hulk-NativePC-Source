#pragma once
#include "eor_original_disposal_special_load.h"
#include <cstdlib>
#include <map>
#include <vector>

inline void TestOriginalDisposalSpecialLoad(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  struct Ops{
    std::map<U,U> m,live,descriptors,tokens;std::vector<U> opened,prepared,loaded,merged,deleted;
    U next=0x100000u,lock=0,current=0x1235u,mode=0,allocations=0,publishes=0,destroys=0;
    static void Check(bool b){if(!b)std::abort();}
    U ReadWord(U a){return m.at(a);} U ReadByte(U a){return ReadWord(a)>>24u;}
    void WriteWord(U a,U v){m[a]=v;} void WriteByte(U a,U v){m[a]=(m.at(a)&0xffffffu)|((v&255u)<<24u);}
    U AllocateVmValue(U n,U b){Check(n==b&&(n==12u||n==28u||n==36u));const U p=next;next+=256u;Check(live.emplace(p,n).second);for(U i=0;i<n;i+=4u)m[p+i]=0u;return p;}
    void ReleaseVmValue(U p,U n,U b){Check(n==b&&live.at(p)==n);live.erase(p);}
    U CallOriginalDisposalDescriptorAllocate(U a,U b,U n,U align){Check(!a&&!b&&n&&n<=96u&&align==4u&&!lock);const U p=next;next+=256u;const U d=((mode+allocations++)&1u)?p|1u:p+128u;if(!(d&1u))m[d]=p;Check(descriptors.emplace(d,n).second);for(U i=0;i<n;i+=4u)m[p+i]=0u;return d;}
    void CallOriginalDisposalDescriptorRelease(U d){Check(!lock);if(d)Check(descriptors.erase(d)==1u);}
    void LockOriginalDisposalTicket(U a,U t){Check(!lock&&t==0xffffffffu);lock=a;}
    void UnlockOriginalDisposalTicket(U a){Check(lock==a);lock=0u;}
    U CallOriginalThreadCurrentId(){return current;}
    U CallOriginalDisposalCreateSemaphore(U a,U i,U n,U p){Check(!a&&!i&&n==1u&&!p&&tokens.emplace(0x7777u,0u).second);return 0x7777u;}
    void CallOriginalDisposalCloseHandle(U h){Check(h==0x7777u&&tokens.erase(h)==1u);}
    U CallOriginalDisposalSemaphoreWait(U h,U t,U a){Check(!lock&&a==1u&&(t==0u||t==0xffffffffu));if(h==0x7777u){Check(current==0x1235u);current=0x1234u;while(!tokens.at(h))Check(Pump());current=0x1235u;}auto& n=tokens.at(h);if(!n)return 258u;--n;return 0u;}
    U CallOriginalDisposalSemaphoreSignal(U h,U n,U p){Check(!lock&&n==1u&&!p);++tokens.at(h);return 1u;}
    void CallOriginalDisposalOpenArchive(U owner,U index,U key){Check(owner==0x82e68584u&&key==0x300u+index&&!lock);opened.push_back(index);m[0x30000u+256u*index+32u]=0x50000u+256u*index;}
    void CallOriginalDisposalPrepare(U f,U p,U a,U b){Check(!lock&&f==0x1111u&&!b&&a==0x100u+(p-0x50000u)/256u);prepared.push_back(p);}
    U CallOriginalResourceLoadVirtual(U f,U owner,U request,U count){Check(!lock&&f==0x2222u&&owner==0x82e68584u&&count==0x200u+(request-0x50000u)/256u);loaded.push_back(request);return request+0x10000u;}
    void CallOriginalDisposalMergeResource(U a,U b){Check(a==loaded.front()+0x10000u&&b!=a);merged.push_back(b);}
    void CallOriginalDisposalDeleteResource(U f,U p,U n){Check(f==0x3333u&&n==1u&&p==merged.back());deleted.push_back(p);}
    void CallOriginalResourceLifecycleVirtual(U f,U p){Check(!lock&&p==loaded.front()+0x10000u);if(f==0x4444u)++publishes;else if(f==0x6666u){Check(!ReadWord(p+16u));++destroys;}else Check(f==0x5555u);}
    bool Pump(){if(!DequeueOriginalDisposalRing(0x20c8cu,0x9000u,0u,*this))return false;const auto cmd=ReadWord(0x9000u);if(ReadWord(cmd)==1u){const auto slot=ReadWord(cmd+32u);ReleaseVmValue(cmd,36u,36u);(void)SignalOriginalDisposalSemaphore(slot,*this);return true;}Check(ReadWord(cmd)==3u);LoadOriginalDisposalResourceCommandWithArchives(cmd,0x9200u,*this);return true;}
    void CallOriginalDisposalBarrier(U f,U s){Check(f==0x8260da80u&&s==0x20000u);BarrierOriginalDisposalWithQueue(s,0x9100u,*this,OriginalDisposalProducerQueue(*this));}
  };
  constexpr U svc=0x20000u,q=svc+3212u,owner=0x82e68584u,storage=0x7000u;
  for(U mode=0;mode<128u;++mode){
    Ops o;o.mode=mode;const U n=1u+(mode&3u),key=mode&4u?0xffffffffu:0x80000000u;const bool blocking=bool(mode&8u);
    o.m={{svc,0xa000u},{svc+12u,0x1234u},{0xa01cu,0x8260da80u},{q,0x4000u},{q+8u,0x4008u},{q+16u,1u},{q+20u,1u},{q+24u,2u},{q+28u,0u},{q+32u,storage},{owner,0xb000u},{owner+32u,0u},{owner+36u,0u},{owner+40u,0u},{owner+44u,0u},{owner+52u,0x21000u},{0xb018u,0x2222u},{0xc00cu,0x1111u},{0xd018u,0x3333u},{0xd028u,0x4444u},{0xd040u,0x5555u},{0xd03cu,0x6666u},{0x9000u,0u},{0x9100u,0u},{0x9104u,0u}};
    o.tokens={{0x4000u,2u},{0x4008u,0u}};std::vector<U> expected;
    for(U j=0;j<n;++j){const U node=0x21000u+256u*j,archive=0x30000u+256u*j,table=0x40000u+256u*j,object=0x50000u+256u*j,resource=0x60000u+256u*j;
      const bool hit=j==0u||(!(mode&16u)||j%2u);if(hit)expected.insert(expected.begin(),j);
      o.m[node+12u]=j?node-256u:0x21000u+256u*(n-1u);o.m[node+16u]=j+1u<n?node+256u:0u;o.m[node+24u]=archive;
      o.m[archive+28u]=hit||!(mode&32u)?table:0u;o.m[archive+32u]=0u;
      o.m[table]=1u;o.m[table+4u]=hit?key:1u;o.m[table+8u]=0x100u+j;o.m[table+12u]=0x200u+j;o.m[table+16u]=0x300u+j;
      o.m[object]=0xc000u;o.m[resource]=0xd000u;o.m[resource+8u]=0u;o.m[resource+12u]=0u;o.m[resource+16u]=1u;
    }
    OriginalDisposalResourceServices<Ops> resources(o);auto queue=OriginalDisposalProducerQueue(o);Ops::Check(resources.Reserve(owner,key)==1u);
    const U result=InvokeOriginalDisposalLoadWithArchives(svc,owner,key,0u,0u,0u,blocking?1u:0u,o,queue);
    if(!blocking){Ops::Check(!result&&o.Pump());}else{Ops::Check(result==0x60000u+256u*expected.front());resources.CallOriginalDisposalResourcePublish(owner,result,key);}
    Ops::Check(o.opened==expected&&o.loaded==o.prepared&&o.loaded.size()==expected.size()&&o.merged==o.deleted&&o.merged.size()+1u==expected.size());
    for(U j=0;j<expected.size();++j)Ops::Check(o.loaded[j]==0x50000u+256u*expected[j]);
    const U retained=0x60000u+256u*expected.front();Ops::Check(o.publishes==1u&&o.live.size()==1u&&o.descriptors.empty()&&!o.ReadWord(owner+40u));
    resources.Release(retained);Ops::Check(o.destroys==1u&&o.live.empty()&&!o.lock&&!o.ReadWord(q+28u)&&o.tokens.at(0x4000u)==2u&&!o.tokens.at(0x4008u));
  }
}
