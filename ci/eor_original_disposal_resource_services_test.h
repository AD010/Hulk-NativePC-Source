#pragma once
#include "eor_original_disposal_thread_services.h"
#include <cstdlib>
#include <map>
#include <vector>

template<bool Owned=false> inline void TestOriginalDisposalResourceServices(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  struct Ops{
    std::map<U,U> m,live;std::vector<U> destroyed,closed,tagged,descriptors;U next=0x100000u,lock=0,free=0,ready=0,loads=0,prepares=0,published=0,releases=0,current=0x4001u,self_exit=0,queried=0,created=0;bool shutdown=false;
    static void Check(bool b){if(!b)std::abort();}
    U ReadWord(U a){return m.at(a);}
    U ReadByte(U a){return ReadWord(a)>>24u;}
    void WriteWord(U a,U v){m[a]=v;}
    void WriteByte(U a,U v){m[a]=(m.at(a)&0xffffffu)|((v&255u)<<24u);}
    U AllocateVmValue(U n,U b){Check(n==b&&(n==28u||n==36u));Check((n==28u)==bool(lock));U p=next;next+=64u;Check(live.emplace(p,n).second);for(U i=0;i<n;i+=4u)m[p+i]=0u;return p;}
    void ReleaseVmValue(U p,U n,U b){Check(n==b&&live.at(p)==n&&((n==28u)==bool(lock)||(shutdown&&n==28u&&!lock)));live.erase(p);}
    void LockOriginalDisposalTicket(U a,U t){Check(!lock&&t==0xffffffffu);lock=a;}
    void UnlockOriginalDisposalTicket(U a){Check(lock==a);lock=0u;}
    U CallOriginalDisposalSemaphoreWait(U h,U t,U a){Check(!lock&&a==1u&&(t==0u||t==0xffffffffu)&&(h==0x4000u||h==0x4008u));auto& n=h==0x4000u?free:ready;if(!n)return 258u;--n;return 0u;}
    U CallOriginalDisposalSemaphoreSignal(U h,U n,U p){Check(!lock&&n==1u&&!p&&(h==0x4000u||h==0x4008u));++(h==0x4000u?free:ready);return 1u;}
    void CallOriginalDisposalPrepare(U f,U p,U a,U b){Check(!lock&&f==0x1111u&&p>=0x8000u&&p<=0x8200u&&a==0x1234u&&!b);++prepares;}
    U CallOriginalResourceLoadVirtual(U f,U owner,U request,U count){Check(!lock&&f==0x2222u&&owner==0x40000u&&count==0x5678u);++loads;const auto resource=request+0x1000u;Check(!m.contains(resource));m[resource]=0xb000u;m[resource+8u]=m[resource+12u]=0u;m[resource+16u]=1u;return resource;}
    void CallOriginalResourceLifecycleVirtual(U f,U r){Check(!lock);if(f==0x3333u){++published;Check(ReadWord(r+8u)==0x40000u);}else if(f==0x4444u)++releases;else{Check(f==0x5555u&&!ReadWord(r+16u));destroyed.push_back(r);}}
    // Explicitly unused boundaries. The full dispatcher remains instantiable;
    // encountering any of these in this case-3 fixture fails the test.
    OriginalDisposalResourceLookup CallOriginalDisposalResourceLookup(U,U){std::abort();}
    U CallOriginalDisposalResourceLoad(U,U,U){std::abort();}
    void CallOriginalDisposalResourcePublish(U,U,U){std::abort();}
    U CallOriginalDisposalSpecialLoad(U,U){std::abort();}
    void CallOriginalDisposalCloseHandle(U h){Check(Owned&&!lock);closed.push_back(h);}
    void CallOriginalDisposalTaggedFree(U p){Check(Owned&&!lock);tagged.push_back(p);}
    void CallOriginalDisposalDescriptorRelease(U p){Check(Owned&&!lock);descriptors.push_back(p);}
    void CallOriginalDisposalTreeErase(U,U){std::abort();}
    void CallOriginalDisposalThreadExit(U){std::abort();}
    void CallOriginalDisposalDelete(U,U){std::abort();}
    void CallOriginalDisposalDestructor(U,U,U){std::abort();}
    U CallOriginalDisposalExecute(U,U,U,U){std::abort();}
    U CallOriginalDisposalResolve(U,U){std::abort();}
    void CallOriginalDisposalResolved(U){std::abort();}
    U CallOriginalDisposalFunction(U,U){std::abort();}
    U CallOriginalResourceTypeVirtual(U f,U r){Check(Owned&&f==0x6666u&&r>=0x9000u&&r<=0x9200u);return 0xd000u;}
    OriginalThreadCreateResult CallOriginalThreadCreate(U a,U b,U c,U d,U e){Check(Owned&&!a&&b==0x2000u&&c==0x826cd498u&&d==0x20004u&&e==4u);++created;return {0x7777u,0x4000u};}
    void CallOriginalThreadPriority(U h,U p){Check(h==0x7777u&&p==0xffffffffu);}
    void CallOriginalThreadResume(U h,U a){Check(h==0x7777u&&!a&&ReadWord(0x2000cu)==0x4000u);}
    U CallOriginalThreadCurrentId(){return current;}
    U CallOriginalThreadExitCode(U h){Check(h==0x7777u);++queried;return 259u;}
    void CallOriginalThreadSelfExit(U c){Check(!c);++self_exit;}

  };
  constexpr U svc=0x20000u,q=svc+3212u,owner=0x40000u,out=0x6000u,storage=0x7000u;
  constexpr U keys[]={1u,0x80000000u,0xffffffffu};
  for(U mode=0;mode<64u;++mode){
    Ops o;const U cap=1u+(mode&3u),cursor=cap-1u;o.free=cap;
    o.m={{q,0x4000u},{q+8u,0x4008u},{q+16u,cursor},{q+20u,cursor},{q+24u,cap},{q+28u,0u},{q+32u,storage},{owner,0xc000u},{owner+32u,0u},{owner+36u,0u},{owner+40u,0u},{owner+44u,0u},{0xc018u,0x2222u},{0xa00cu,0x1111u},{0xb028u,0x3333u},{0xb040u,0x4444u},{0xb03cu,0x5555u},{out,0xdeadu}};
    for(U i=0;i<cap;++i)o.WriteWord(storage+4u*i,0u);
    for(U i=0;i<3u;++i)o.WriteWord(0x8000u+256u*i,0xa000u);
    OriginalDisposalResourceServices<Ops> services(o);
    auto step=[&](){if constexpr(Owned)return ExecuteOriginalDisposalOwnedWorkerStep(svc,out,o);else return ExecuteOriginalDisposalResourceWorkerStep(svc,out,o);};
    constexpr U worker=svc+4u;
    if constexpr(Owned){
      o.WriteWord(0xb008u,0x6666u);o.WriteWord(0xd018u,0x82e7c9c0u);
      o.WriteWord(OriginalThreadList,0x50000u);o.WriteWord(0x50044u,0x50000u);o.WriteWord(0x50048u,0u);o.WriteWord(0x50008u,0x4001u);
      o.WriteWord(worker+12u,0x5550u);o.WriteWord(worker+16u,0x6660u);o.WriteWord(worker+20u,0x01123456u);o.WriteWord(0x82072e1cu,0xffffffffu);
      Ops::Check(StartOriginalThread(worker,1u,0x2000u,o)&&o.created==1u&&FindOriginalThread(0x4000u,o)==worker&&FindOriginalThread(0x4001u,o)==0x50000u);
    }

    for(U i=0;i<3u;++i){const U j=(i+mode)%3u;Ops::Check(services.Reserve(owner,keys[j])==1u);Ops::Check(services.Reserve(owner,keys[j])==2u);}
    Ops::Check(o.live.size()==3u);
    auto run=[&](U j,bool retained){const U cmd=o.AllocateVmValue(36u,36u);o.WriteWord(cmd,3u);o.WriteWord(cmd+4u,owner);o.WriteWord(cmd+8u,keys[j]);o.WriteWord(cmd+16u,0x1234u);o.WriteWord(cmd+20u,0x5678u);o.WriteByte(cmd+24u,retained?1u:0u);o.WriteWord(cmd+28u,0x8000u+256u*j);Ops::Check(EnqueueOriginalDisposalRing(q,cmd,1u,o));Ops::Check(step()==OriginalDisposalWorkerResult::Continue);Ops::Check(o.live.contains(cmd)==retained);if(retained){Ops::Check(o.ReadWord(cmd+32u)==0x9000u+256u*j);o.ReleaseVmValue(cmd,36u,36u);}Ops::Check(o.free==cap&&!o.ready&&!o.lock&&!o.ReadWord(q+28u));};
    // Miss: load and publish, consume only one pending count. Second request
    // hits the loaded tree and acquires the second reference without reload.
    for(U i=0;i<3u;++i)run((i+mode)%3u,false);
    Ops::Check(o.loads==3u&&o.prepares==3u&&o.published==3u&&o.live.size()==6u);
    for(U i=0;i<3u;++i)run((i+mode)%3u,bool(mode&4u));
    Ops::Check(o.loads==3u&&o.live.size()==3u&&!o.ReadWord(owner+40u)&&!o.ReadWord(owner+44u));
    for(U i=0;i<3u;++i){const U j=(mode&8u)?2u-i:i;const U r=0x9000u+256u*j;Ops::Check(o.ReadWord(r+16u)==2u);if constexpr(Owned){const U cmd=o.AllocateVmValue(36u,36u),ticket=(mode&16u)?255u:0u,status=worker+92u+12u*ticket;o.WriteWord(cmd,6u);o.WriteWord(cmd+12u,ticket);o.WriteWord(cmd+32u,r);o.WriteWord(status,0u);Ops::Check(EnqueueOriginalDisposalRing(q,cmd,1u,o)&&step()==OriginalDisposalWorkerResult::Continue&&o.ReadWord(status)==2u&&!o.live.contains(cmd));}else services.Release(r);Ops::Check(o.ReadWord(r+16u)==1u);services.Release(r);Ops::Check(!o.ReadWord(r+16u));}
    Ops::Check(o.releases==6u&&o.destroyed.size()==3u&&o.live.empty()&&!o.ReadWord(owner+32u)&&!o.ReadWord(owner+36u));
    Ops::Check(step()==OriginalDisposalWorkerResult::NoCommand);
    if constexpr(Owned){
      // Actual source tree removal, queue handles, registry unlink and both
      // thread-exit paths. The self-exit hook returns only in this fixture.
      const U t=worker+3172u;o.WriteWord(t,0u);o.WriteWord(t+4u,0u);
      OriginalOwnerRegistryStorage<Ops> tree(o);o.LockOriginalDisposalTicket(worker+3180u,0xffffffffu);
      Ops::Check(tree.InsertRegistryEntry(t,1u,0x8880u,0u)&&tree.InsertRegistryEntry(t,2u,0x9990u,0u));o.UnlockOriginalDisposalTicket(worker+3180u);
      o.WriteWord(q+36u,0x01123456u);o.WriteWord(worker+3160u,0x7770u);o.WriteWord(worker+3164u,1u);o.WriteWord(worker+3168u,2u);o.WriteWord(worker+80u,0x01123456u);o.WriteWord(0x82e72ddcu,svc);
      o.WriteWord(worker+12u,0xaaaa0u);o.WriteWord(worker+16u,1u);o.WriteWord(worker+20u,0x01123456u);
      const bool self=bool(mode&32u);o.current=self?0x4000u:0x4001u;
      const U cmd=o.AllocateVmValue(36u,36u);o.WriteWord(cmd,2u);o.shutdown=true;
      Ops::Check(EnqueueOriginalDisposalRing(q,cmd,1u,o)&&step()==OriginalDisposalWorkerResult::Stop);
      Ops::Check(o.live.empty()&&!o.ReadWord(t)&&!o.ReadWord(t+4u)&&o.descriptors==std::vector<U>({0x9990u,0x8880u}));
      Ops::Check(o.closed==std::vector<U>({0x4000u,0x4008u,0x7777u})&&!o.ReadWord(q)&&!o.ReadWord(q+8u)&&!o.ReadWord(q+24u));
      Ops::Check(o.tagged==(self?std::vector<U>({0x5550u,storage,0x7770u}):std::vector<U>({0x5550u,storage,0x7770u,0xaaaa0u})));
      Ops::Check(o.self_exit==U(self)&&o.queried==U(!self)&&!o.ReadWord(worker+4u)&&!o.ReadWord(worker+8u));
      Ops::Check(FindOriginalThread(0x4000u,o)==0u&&FindOriginalThread(0x4001u,o)==0x50000u&&o.ReadWord(0x50044u)==0x50000u&&!o.ReadWord(0x50048u));
      Ops::Check(!o.ReadWord(0x82e72ddcu)&&o.ReadWord(worker+80u)==0x00123456u&&o.ReadWord(worker+12u)==(self?0xaaaa0u:0u));
    }
  }
}

inline void TestOriginalDisposalThreadServices(){TestOriginalDisposalResourceServices<true>();}
