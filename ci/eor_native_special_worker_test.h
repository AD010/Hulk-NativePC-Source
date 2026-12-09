#pragma once
#include "eor_native_special_worker.h"
#include <atomic>
#include <cstdlib>
#include <map>
#include <vector>

inline void TestNativeSpecialWorker(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  struct Ops{
    std::map<U,U> m,live;U next=0x100000u,lock=0u,loads=0u,publishes=0u,destroys=0u,prepares=0u,executes=0u,functions=0u,resolves=0u,releases=0u,disposed=0u;bool fail_pending=true,fail_command=false;U tagged_frees=0u;
    static void Check(bool v){if(!v)std::abort();}
    U ReadWord(U a){return m.at(a);} void WriteWord(U a,U v){m[a]=v;}
    U ReadByte(U a){return ReadWord(a)>>24u;} void WriteByte(U a,U v){m[a]=(m.at(a)&0xffffffu)|((v&255u)<<24u);}
    U AllocateVmValue(U n,U b){Check(n==b);if(n==36u&&fail_command)return 0u;if(n==28u&&fail_pending){fail_pending=false;return 0u;}const auto p=next;next+=256u;Check(live.emplace(p,n).second);for(U i=0;i<n;i+=4u)m[p+i]=0u;return p;}
    void ReleaseVmValue(U p,U n,U b){Check(n==b&&live.at(p)==n);live.erase(p);}
    U CallOriginalDisposalDescriptorAllocate(U a,U b,U n,U align){Check(!a&&!b&&n==12u&&align==4u);return AllocateVmValue(n,n)|1u;}
    void CallOriginalDisposalDescriptorRelease(U d){ReleaseVmValue(d&~1u,12u,12u);}
    void CallOriginalDisposalTaggedFree(U p){ReleaseVmValue(p,16u,16u);++tagged_frees;}
    void LockOriginalDisposalTicket(U a,U t){Check(!lock&&(a==0x82e68588u||a==0x20cb4u||a==0x20c70u)&&t==0xffffffffu);lock=a;}
    void UnlockOriginalDisposalTicket(U a){Check(a==lock);lock=0u;}
    U CallOriginalThreadCurrentId(){static std::atomic<U> next_id{1u};thread_local const U id=next_id.fetch_add(1u);return id;}
    void CallOriginalDisposalPrepare(U f,U p,U a,U b){Check(!lock&&f==0xaaaaU&&p==0x32000u&&a==0x55u&&!b&&CallOriginalThreadCurrentId()==ReadWord(0x2000cu));++prepares;}
    U CallOriginalDisposalExecute(U f,U p,U a,U b){Check(!lock&&f==0xbbbbu&&p==0x32000u&&a==0x66u&&b==0x77u&&CallOriginalThreadCurrentId()==ReadWord(0x2000cu));++executes;return a+b;}
    U CallOriginalDisposalFunction(U f,U a){Check(!lock&&f==0xccccu&&CallOriginalThreadCurrentId()==ReadWord(0x2000cu));++functions;return a^0x1234u;}
    U CallOriginalDisposalResolve(U p,U type){Check(p==0x34000u&&type==0x82e7c9c0u);++resolves;return p;}
    void CallOriginalDisposalResolved(U p){Check(p==0x34000u);++releases;}
    void CallOriginalDisposalDelete(U f,U p){Check(f==0xddddu&&p==0x35000u);++disposed;}
    void CallOriginalDisposalDestructor(U,U,U){std::abort();}
    void CallOriginalResourceLifecycleVirtual(U f,U p){Check(!lock&&p==0x30000u);if(f==1u)++publishes;else if(f==2u)++destroys;else Check(f==3u);}
  };
  constexpr U owner=0x82e68584u,service=0x20000u,queue=service+3212u,resource=0x30000u,node=0x40000u,archive=0x41000u,table=0x42000u,key=123u,bad=124u;
  for(U mode=0;mode<8u;++mode){
    Ops o;o.m={{owner+32u,0u},{owner+36u,0u},{owner+40u,0u},{owner+44u,0u},{owner+52u,node},{node+12u,node},{node+16u,0u},{node+24u,archive},{archive+28u,table},{archive+32u,0x50000u},{table,2u},{table+4u,key},{table+8u,bad},{table+12u,key},{table+16u,20u},{table+20u,0u},{table+24u,bad},{table+28u,20u},{table+32u,0u},{resource,0x31000u},{resource+8u,owner},{resource+12u,key},{resource+16u,1u},{0x31028u,1u},{0x3103cu,2u},{0x31040u,3u},{queue+36u,0u},{service+84u,0x00123456u},{service+3164u,0u},{service+3168u,1u},{service+3172u,2u},{service+3176u,0u},{service+3180u,0u},{0x82e72ddcu,service},{0x32000u,0x33000u},{0x33004u,0xbbbbu},{0x3300cu,0xaaaau}};
    const U list=o.AllocateVmValue(8u,8u);o.WriteWord(0x35000u,0x36000u);o.WriteWord(0x36004u,0xddddu);QueueOriginalWorldActivation(list,0x35000u,o);
    // Prepare source manager-owned descriptors and tagged storage. The
    // resource owner is separate and must survive Stop until all refs retire.
    o.WriteWord(service+3164u,o.AllocateVmValue(16u,16u));
    OriginalOwnerRegistryStorage<Ops> tree(o);o.fail_pending=false;
    for(U i=0;i<4u;++i)Ops::Check(tree.InsertRegistryEntry(service+3176u,i,o.AllocateVmValue(12u,12u)|1u,0u));
    o.fail_pending=true;
    const auto producer_id=o.CallOriginalThreadCurrentId();
    auto load=[&](U a,U r){Ops::Check(a==owner&&o.ReadWord(r+4u)==1u&&o.CallOriginalThreadCurrentId()==o.ReadWord(service+12u)&&o.CallOriginalThreadCurrentId()!=producer_id);auto data=OriginalDisposalArrayData(o.ReadWord(r),o);Ops::Check(o.ReadWord(data)==0x50000u);++o.loads;return o.ReadWord(data+4u)==bad?0u:resource;};
    auto open=[&](U a,U i,U m){Ops::Check(a==owner&&!i&&!m&&o.CallOriginalThreadCurrentId()!=o.ReadWord(service+12u));return true;};
    NativeSpecialWorker worker(o,load,service,0x60000u,0x61000u,1u+(mode&3u));
    Ops::Check(!worker.Barrier()&&worker.InvokeFunction(0xccccu,1u,true).admission==NativeSpecialAdmission::QueueRejected);
    Ops::Check(!worker.RetireOwnedManager());
    o.fail_command=true;const auto before=o.m;const auto allocated=o.live;
    Ops::Check(!worker.Start()&&o.m==before&&o.live==allocated);o.fail_command=false;
    Ops::Check(worker.Submit(owner,key,0u,0u,true,open).admission==NativeSpecialAdmission::QueueRejected&&worker.Start()&&!worker.Start()&&o.ReadByte(service+84u)==1u);
    Ops::Check(worker.InvokeObject(0u,0u,0u,0u).admission==NativeSpecialAdmission::Invalid&&worker.InvokeFunction(0u,0u,true).admission==NativeSpecialAdmission::Invalid);
    auto invoke=worker.InvokeObject(0x32000u,0x66u,0x55u,0x77u);Ops::Check(invoke.admission==NativeSpecialAdmission::Queued&&invoke.value==0xddu);
    for(U i=0;i<8u;++i)Ops::Check(worker.InvokeFunction(0xccccu,i,false).admission==NativeSpecialAdmission::Queued);
    Ops::Check(worker.Barrier());
    auto call=worker.InvokeFunction(0xccccu,0x1234u,true);Ops::Check(call.admission==NativeSpecialAdmission::Queued&&!call.value);
    Ops::Check(worker.Submit(owner,key,0u,0u,true,open).admission==NativeSpecialAdmission::AllocationFailed);
    auto oom=worker.Submit(owner,key,0u,0u,true,[&](U a,U i,U m){auto ok=open(a,i,m);o.fail_pending=true;return ok;});Ops::Check(oom.admission==NativeSpecialAdmission::Queued&&!oom.resource);
    auto failed=worker.Submit(owner,bad,0u,0u,true,open);Ops::Check(failed.admission==NativeSpecialAdmission::Queued&&!failed.resource);
    const auto dispose=worker.DisposeListAsync(list),resolve=worker.ResolveResourceAsync(0x34000u);
    Ops::Check(dispose.admission==NativeSpecialAdmission::Queued&&resolve.admission==NativeSpecialAdmission::Queued&&worker.Barrier());
    Ops::Check(worker.ReadTicket(dispose.token,true).state==NativeDisposalTicketState::Complete&&worker.ReadTicket(resolve.token,true).state==NativeDisposalTicketState::Complete);
    std::vector<std::uint64_t> tokens;
    for(U i=0;i<256u;++i){auto t=worker.InvokeObjectAsync(0x32000u,0x66u,0x55u,0x77u);Ops::Check(t.admission==NativeSpecialAdmission::Queued);tokens.push_back(t.token);}
    Ops::Check(worker.InvokeObjectAsync(0x32000u,0x66u,0x55u,0x77u).admission==NativeSpecialAdmission::QueueRejected&&worker.Barrier());
    for(auto t:tokens){auto result=worker.ReadTicket(t,true);Ops::Check(result.state==NativeDisposalTicketState::Complete&&result.value==0xddu&&worker.ReadTicket(t).state==NativeDisposalTicketState::Invalid);}
    const auto reuse=worker.InvokeObjectAsync(0x32000u,0x66u,0x55u,0x77u);Ops::Check(reuse.admission==NativeSpecialAdmission::Queued&&worker.ReadTicket(tokens.front()).state==NativeDisposalTicketState::Invalid);
    std::atomic<U> accepted{0u},rejected{0u};std::vector<std::thread> producers;
    for(U t=0;t<4u;++t)producers.emplace_back([&,t]{for(U i=0;i<32u;++i){const bool blocking=(i+t)%2u==0u;auto result=worker.Submit(owner,key,0u,0u,blocking,open);if(result.admission==NativeSpecialAdmission::Queued){Ops::Check(result.resource==(blocking?resource:0u));++accepted;}else{Ops::Check(result.admission==NativeSpecialAdmission::QueueRejected&&!result.resource);++rejected;}}});
    std::atomic<U> accepted_calls{0u};
    std::thread caller([&]{for(U i=0;i<32u;++i){auto result=worker.InvokeFunction(0xccccu,i,(i&1u)!=0u);if(result.admission==NativeSpecialAdmission::Queued){Ops::Check(result.value==((i&1u)?(i^0x1234u):0u));++accepted_calls;}else Ops::Check(result.admission==NativeSpecialAdmission::QueueRejected);}});
    if(mode&4u){while(!accepted.load())std::this_thread::yield();Ops::Check(worker.Stop());}
    for(auto& t:producers){t.join();}caller.join();
    if(!(mode&4u))Ops::Check(worker.Barrier()&&accepted_calls==32u);
    // No further allocation is needed for the terminal command.
    if(!(mode&4u))o.fail_command=true;
    std::thread second_stop([&]{Ops::Check(worker.Stop());});
    Ops::Check(worker.Stop());second_stop.join();
    Ops::Check(!worker.RetireOwnedManager());
    Ops::Check(worker.Stop()&&!worker.Start()&&accepted+rejected==128u&&accepted>0u&&o.loads==2u&&o.publishes==1u&&o.ReadWord(resource+16u)==accepted&&!o.ReadWord(owner+40u)&&!o.ReadWord(queue+24u)&&!o.ReadWord(queue+28u)&&!o.lock);
    Ops::Check(!o.ReadWord(service+12u)&&o.ReadWord(service+84u)==0x00123456u&&o.ReadWord(0x82e72ddcu)==service);
    const auto final_ticket=worker.ReadTicket(reuse.token,true);
    Ops::Check(final_ticket.state==NativeDisposalTicketState::Complete&&final_ticket.value==0xddu&&worker.ReadTicket(reuse.token).state==NativeDisposalTicketState::Invalid);
    Ops::Check(!worker.Barrier()&&o.prepares==258u&&o.executes==258u&&o.functions==9u+accepted_calls&&o.resolves==1u&&o.releases==1u&&o.disposed==1u);
    if(!(mode&4u))Ops::Check(accepted==128u&&!rejected);
    Ops::Check(!worker.RetireOwnedManager());
    OriginalDisposalResourceServices<Ops> resources(o);for(U i=0;i<accepted;++i)resources.Release(resource);
    o.WriteWord(0x82e72ddcu,0xabcdefu);const auto snapshot=o.m;const auto remaining=o.live;
    Ops::Check(!worker.RetireOwnedManager()&&o.m==snapshot&&o.live==remaining);
    o.WriteWord(0x82e72ddcu,service);
    Ops::Check(worker.RetireOwnedManager()&&!worker.RetireOwnedManager()&&o.tagged_frees==1u&&!o.ReadWord(0x82e72ddcu)&&!o.ReadWord(service+3164u)&&!o.ReadWord(service+3168u)&&!o.ReadWord(service+3172u)&&!o.ReadWord(service+3176u)&&!o.ReadWord(service+3180u));
    Ops::Check(o.destroys==1u&&o.live.empty()&&!o.ReadWord(owner+32u)&&!o.ReadWord(owner+40u)&&!o.lock);
  }
}
