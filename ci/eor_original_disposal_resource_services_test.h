#pragma once
#include "eor_original_disposal_resource_services.h"
#include <cstdlib>
#include <map>
#include <vector>

inline void TestOriginalDisposalResourceServices(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  struct Ops{
    std::map<U,U> m,live;std::vector<U> destroyed;U next=0x100000u,lock=0,free=0,ready=0,loads=0,prepares=0,published=0,releases=0;
    static void Check(bool b){if(!b)std::abort();}
    U ReadWord(U a){return m.at(a);}
    U ReadByte(U a){return ReadWord(a)>>24u;}
    void WriteWord(U a,U v){m[a]=v;}
    void WriteByte(U a,U v){m[a]=(m.at(a)&0xffffffu)|((v&255u)<<24u);}
    U AllocateVmValue(U n,U b){Check(n==b&&(n==28u||n==36u));Check((n==28u)==bool(lock));U p=next;next+=64u;Check(live.emplace(p,n).second);for(U i=0;i<n;i+=4u)m[p+i]=0u;return p;}
    void ReleaseVmValue(U p,U n,U b){Check(n==b&&live.at(p)==n&&(n==28u)==bool(lock));live.erase(p);}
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
    void CallOriginalDisposalCloseHandle(U){std::abort();}
    void CallOriginalDisposalTaggedFree(U){std::abort();}
    void CallOriginalDisposalDescriptorRelease(U){std::abort();}
    void CallOriginalDisposalTreeErase(U,U){std::abort();}
    void CallOriginalDisposalThreadExit(U){std::abort();}
    void CallOriginalDisposalDelete(U,U){std::abort();}
    void CallOriginalDisposalDestructor(U,U,U){std::abort();}
    U CallOriginalDisposalExecute(U,U,U,U){std::abort();}
    U CallOriginalDisposalResolve(U,U){std::abort();}
    void CallOriginalDisposalResolved(U){std::abort();}
    U CallOriginalDisposalFunction(U,U){std::abort();}
  };
  constexpr U svc=0x20000u,q=svc+3212u,owner=0x40000u,out=0x6000u,storage=0x7000u;
  constexpr U keys[]={1u,0x80000000u,0xffffffffu};
  for(U mode=0;mode<64u;++mode){
    Ops o;const U cap=1u+(mode&3u),cursor=cap-1u;o.free=cap;
    o.m={{q,0x4000u},{q+8u,0x4008u},{q+16u,cursor},{q+20u,cursor},{q+24u,cap},{q+28u,0u},{q+32u,storage},{owner,0xc000u},{owner+32u,0u},{owner+36u,0u},{owner+40u,0u},{owner+44u,0u},{0xc018u,0x2222u},{0xa00cu,0x1111u},{0xb028u,0x3333u},{0xb040u,0x4444u},{0xb03cu,0x5555u},{out,0xdeadu}};
    for(U i=0;i<cap;++i)o.WriteWord(storage+4u*i,0u);
    for(U i=0;i<3u;++i)o.WriteWord(0x8000u+256u*i,0xa000u);
    OriginalDisposalResourceServices<Ops> services(o);
    for(U i=0;i<3u;++i){const U j=(i+mode)%3u;Ops::Check(services.Reserve(owner,keys[j])==1u);Ops::Check(services.Reserve(owner,keys[j])==2u);}
    Ops::Check(o.live.size()==3u);
    auto run=[&](U j,bool retained){const U cmd=o.AllocateVmValue(36u,36u);o.WriteWord(cmd,3u);o.WriteWord(cmd+4u,owner);o.WriteWord(cmd+8u,keys[j]);o.WriteWord(cmd+16u,0x1234u);o.WriteWord(cmd+20u,0x5678u);o.WriteByte(cmd+24u,retained?1u:0u);o.WriteWord(cmd+28u,0x8000u+256u*j);Ops::Check(EnqueueOriginalDisposalRing(q,cmd,1u,o));Ops::Check(ExecuteOriginalDisposalResourceWorkerStep(svc,out,o)==OriginalDisposalWorkerResult::Continue);Ops::Check(o.live.contains(cmd)==retained);if(retained){Ops::Check(o.ReadWord(cmd+32u)==0x9000u+256u*j);o.ReleaseVmValue(cmd,36u,36u);}Ops::Check(o.free==cap&&!o.ready&&!o.lock&&!o.ReadWord(q+28u));};
    // Miss: load and publish, consume only one pending count. Second request
    // hits the loaded tree and acquires the second reference without reload.
    for(U i=0;i<3u;++i)run((i+mode)%3u,false);
    Ops::Check(o.loads==3u&&o.prepares==3u&&o.published==3u&&o.live.size()==6u);
    for(U i=0;i<3u;++i)run((i+mode)%3u,bool(mode&4u));
    Ops::Check(o.loads==3u&&o.live.size()==3u&&!o.ReadWord(owner+40u)&&!o.ReadWord(owner+44u));
    for(U i=0;i<3u;++i){const U j=(mode&8u)?2u-i:i;const U r=0x9000u+256u*j;Ops::Check(o.ReadWord(r+16u)==2u);services.Release(r);Ops::Check(o.ReadWord(r+16u)==1u);services.Release(r);Ops::Check(!o.ReadWord(r+16u));}
    Ops::Check(o.releases==6u&&o.destroyed.size()==3u&&o.live.empty()&&!o.ReadWord(owner+32u)&&!o.ReadWord(owner+36u));
    Ops::Check(ExecuteOriginalDisposalResourceWorkerStep(svc,out,o)==OriginalDisposalWorkerResult::NoCommand);
  }
}
