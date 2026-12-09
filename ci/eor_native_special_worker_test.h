#pragma once
#include "eor_native_special_worker.h"
#include <atomic>
#include <cstdlib>
#include <map>
#include <vector>

inline void TestNativeSpecialWorker(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  struct Ops{
    std::map<U,U> m,live;U next=0x100000u,lock=0u,loads=0u,publishes=0u,destroys=0u;bool fail_pending=true;
    static void Check(bool v){if(!v)std::abort();}
    U ReadWord(U a){return m.at(a);} void WriteWord(U a,U v){m[a]=v;}
    U ReadByte(U a){return ReadWord(a)>>24u;} void WriteByte(U a,U v){m[a]=(m.at(a)&0xffffffu)|((v&255u)<<24u);}
    U AllocateVmValue(U n,U b){Check(n==b);if(n==28u&&fail_pending){fail_pending=false;return 0u;}const auto p=next;next+=256u;Check(live.emplace(p,n).second);for(U i=0;i<n;i+=4u)m[p+i]=0u;return p;}
    void ReleaseVmValue(U p,U n,U b){Check(n==b&&live.at(p)==n);live.erase(p);}
    U CallOriginalDisposalDescriptorAllocate(U a,U b,U n,U align){Check(!a&&!b&&n==12u&&align==4u);return AllocateVmValue(n,n)|1u;}
    void CallOriginalDisposalDescriptorRelease(U d){ReleaseVmValue(d&~1u,12u,12u);}
    void LockOriginalDisposalTicket(U a,U t){Check(!lock&&(a==0x82e68588u||a==0x20cb4u)&&t==0xffffffffu);lock=a;}
    void UnlockOriginalDisposalTicket(U a){Check(a==lock);lock=0u;}
    U CallOriginalThreadCurrentId(){static std::atomic<U> next_id{1u};thread_local const U id=next_id.fetch_add(1u);return id;}
    void CallOriginalResourceLifecycleVirtual(U f,U p){Check(!lock&&p==0x30000u);if(f==1u)++publishes;else if(f==2u)++destroys;else Check(f==3u);}
  };
  constexpr U owner=0x82e68584u,service=0x20000u,queue=service+3212u,resource=0x30000u,node=0x40000u,archive=0x41000u,table=0x42000u,key=123u,bad=124u;
  for(U mode=0;mode<8u;++mode){
    Ops o;o.m={{owner+32u,0u},{owner+36u,0u},{owner+40u,0u},{owner+44u,0u},{owner+52u,node},{node+12u,node},{node+16u,0u},{node+24u,archive},{archive+28u,table},{archive+32u,0x50000u},{table,2u},{table+4u,key},{table+8u,bad},{table+12u,key},{table+16u,20u},{table+20u,0u},{table+24u,bad},{table+28u,20u},{table+32u,0u},{resource,0x31000u},{resource+8u,owner},{resource+12u,key},{resource+16u,1u},{0x31028u,1u},{0x3103cu,2u},{0x31040u,3u},{queue+36u,0u}};
    const auto producer_id=o.CallOriginalThreadCurrentId();
    auto load=[&](U a,U r){Ops::Check(a==owner&&o.ReadWord(r+4u)==1u&&o.CallOriginalThreadCurrentId()==o.ReadWord(service+12u)&&o.CallOriginalThreadCurrentId()!=producer_id);auto data=OriginalDisposalArrayData(o.ReadWord(r),o);Ops::Check(o.ReadWord(data)==0x50000u);++o.loads;return o.ReadWord(data+4u)==bad?0u:resource;};
    auto open=[&](U a,U i,U m){Ops::Check(a==owner&&!i&&!m&&o.CallOriginalThreadCurrentId()!=o.ReadWord(service+12u));return true;};
    NativeSpecialWorker worker(o,load,service,0x60000u,0x61000u,1u+(mode&3u));
    Ops::Check(worker.Submit(owner,key,0u,0u,true,open).admission==NativeSpecialAdmission::QueueRejected&&worker.Start()&&!worker.Start());
    Ops::Check(worker.Submit(owner,key,0u,0u,true,open).admission==NativeSpecialAdmission::AllocationFailed);
    auto oom=worker.Submit(owner,key,0u,0u,true,[&](U a,U i,U m){auto ok=open(a,i,m);o.fail_pending=true;return ok;});Ops::Check(oom.admission==NativeSpecialAdmission::Queued&&!oom.resource);
    auto failed=worker.Submit(owner,bad,0u,0u,true,open);Ops::Check(failed.admission==NativeSpecialAdmission::Queued&&!failed.resource);
    std::atomic<U> accepted{0u},rejected{0u};std::vector<std::thread> producers;
    for(U t=0;t<4u;++t)producers.emplace_back([&,t]{for(U i=0;i<32u;++i){const bool blocking=(i+t)%2u==0u;auto result=worker.Submit(owner,key,0u,0u,blocking,open);if(result.admission==NativeSpecialAdmission::Queued){Ops::Check(result.resource==(blocking?resource:0u));++accepted;}else{Ops::Check(result.admission==NativeSpecialAdmission::QueueRejected&&!result.resource);++rejected;}}});
    if(mode&4u){while(!accepted.load())std::this_thread::yield();Ops::Check(worker.Stop());}
    for(auto& t:producers)t.join();
    Ops::Check(worker.Stop()&&!worker.Start()&&accepted+rejected==128u&&accepted>0u&&o.loads==2u&&o.publishes==1u&&o.ReadWord(resource+16u)==accepted&&!o.ReadWord(owner+40u)&&!o.ReadWord(queue+24u)&&!o.ReadWord(queue+28u)&&!o.lock);
    if(!(mode&4u))Ops::Check(accepted==128u&&!rejected);
    OriginalDisposalResourceServices<Ops> resources(o);for(U i=0;i<accepted;++i)resources.Release(resource);
    Ops::Check(o.destroys==1u&&o.live.empty()&&!o.ReadWord(owner+32u)&&!o.ReadWord(owner+40u)&&!o.lock);
  }
}
