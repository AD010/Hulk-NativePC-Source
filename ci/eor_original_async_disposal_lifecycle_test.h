#pragma once
#include "eor_original_async_disposal_lifecycle.h"
#include <map>
#include <vector>
#include <cstdlib>

inline void TestOriginalAsyncDisposalLifecycle(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  struct Ops{
    std::map<U,U> m,live;std::vector<U> closed,tagged,descriptors;U next=0x100000u,lock=0,free=0,ready=0,signal=0,thread_exit=0,published=0,prepared=0,executed=0,resolved=0,called=0;
    static void Check(bool b){if(!b)std::abort();}
    U ReadWord(U a){return m.at(a);}
    U ReadByte(U a){return ReadWord(a)>>24u;}
    void WriteWord(U a,U v){m[a]=v;}
    void WriteByte(U a,U v){m[a]=(ReadWord(a)&0xffffffu)|((v&255u)<<24u);}
    U AllocateVmValue(U n,U b){Check(!lock&&(n==b||(n==160u&&b==1u)));const U p=next;next+=256u;Check(live.emplace(p,n).second);for(U i=0;i<n;i+=4u)m[p+i]=0u;return p;}
    void ReleaseVmValue(U p,U n,U b){Check(!lock&&live.at(p)==n&&(n==b||(n==160u&&b==1u)));live.erase(p);}
    void LockOriginalDisposalTicket(U a,U t){Check(!lock&&t==0xffffffffu);lock=a;}
    void UnlockOriginalDisposalTicket(U a){Check(lock==a);lock=0;}
    U CallOriginalDisposalSemaphoreWait(U h,U t,U a){Check(!lock&&closed.empty()&&(h==0x4000u||h==0x4008u)&&(t==0u||t==0xffffffffu)&&a==1u);U& n=h==0x4000u?free:ready;if(!n)return 258u;--n;return 0u;}
    U CallOriginalDisposalSemaphoreSignal(U h,U n,U p){Check(!lock&&closed.empty()&&n==1u&&!p);if(h==0x7777u)++signal;else{Check(h==0x4000u||h==0x4008u);++(h==0x4000u?free:ready);}return 1u;}
    void CallOriginalDisposalDelete(U,U){std::abort();}
    void CallOriginalDisposalDestructor(U,U,U){std::abort();}
    void CallOriginalDisposalCloseHandle(U h){Check(!lock&&h==(closed.empty()?0x4000u:0x4008u));closed.push_back(h);}
    void CallOriginalDisposalTaggedFree(U p){tagged.push_back(p);}
    void CallOriginalDisposalDescriptorRelease(U p){descriptors.push_back(p);}
    void CallOriginalDisposalTreeErase(U t,U n){Check(ReadWord(ReadWord(t)+12u)==n);WriteWord(t,ReadWord(n+28u));}
    void CallOriginalDisposalThreadExit(U w){Check(w==0x20004u&&closed.size()==2u&&!ReadWord(0x82e72ddcu));++thread_exit;}
    OriginalDisposalResourceLookup CallOriginalDisposalResourceLookup(U o,U k){Check(o==0x7000u&&k==0x1234u);return {0u,1u};}
    void CallOriginalDisposalPrepare(U f,U p,U a,U b){Check(f==0x1111u&&p==0x8100u&&a==0x4321u&&!b);++prepared;}
    U CallOriginalDisposalResourceLoad(U o,U p,U n){Check(o==0x7000u&&p==0x8100u&&n==0x5555u);return 0x8888u;}
    U CallOriginalDisposalSpecialLoad(U,U){std::abort();}
    void CallOriginalDisposalResourcePublish(U o,U p,U k){Check(o==0x7000u&&p==0x8888u&&k==0x1234u);++published;}
    U CallOriginalDisposalExecute(U f,U p,U a,U b){Check(f==0x2222u&&p==0x8100u&&a==0x9999u&&b==0x5555u);++executed;return 0xaabbccddu;}
    U CallOriginalDisposalResolve(U p,U g){Check(p==0x9999u&&g==0x82e7c9c0u);return 0x8888u;}
    void CallOriginalDisposalResolved(U p){Check(p==0x8888u);++resolved;}
    U CallOriginalDisposalFunction(U f,U a){Check(f==0x3333u&&a==0x9999u);++called;return 0xabcdef01u;}
  };
  constexpr U svc=0x20000u,w=svc+4u,q=svc+3212u,out=0x9000u,storage=0x8000u,tree=w+3172u;
  for(U mode=0;mode<64u;++mode){
    Ops o;const U cap=1u+(mode&3u),cursor=cap-1u,ticket=mode&4u?255u:0u;
    o.free=cap;o.m={{q,0x4000u},{q+8u,0x4008u},{q+16u,cursor},{q+20u,cursor},{q+24u,cap},{q+28u,0u},{q+32u,storage},{q+36u,mode&8u?0x0100abcdu:0x0000abcdu},{out,0x12345678u},{0x8200u,0x7777u},{0x8100u,0xa000u},{0xa00cu,0x1111u},{0xa004u,0x2222u},{0xb000u,0x8261ee60u},{0xb004u,0x8261bfe0u},{w+92u+12u*ticket,0u},{w+84u+12u*ticket,0u},{tree,0xc000u},{0xc00cu,0xd000u},{0xd018u,0xe000u},{0xd01cu,0u},{w+3160u,0xf000u},{w+3164u,1u},{w+3168u,2u},{w+80u,0xff123456u},{0x82e72ddcu,svc}};
    for(U i=0;i<cap;++i)o.WriteWord(storage+4u*i,0u);
    Ops::Check(ExecuteOriginalDisposalCompleteWorkerStep(svc,out,o)==OriginalDisposalWorkerResult::NoCommand&&o.ReadWord(out)==0x12345678u);
    for(U opcode: {1u,3u,4u,5u,6u,7u,8u,0u,2u}){
      const U cmd=o.AllocateVmValue(36u,36u);const bool keep=(mode&16u)&&opcode>=3u&&opcode<=8u&&opcode!=3u;
      o.WriteWord(cmd,opcode);o.WriteWord(cmd+4u,0x7000u);o.WriteWord(cmd+8u,0x1234u);o.WriteWord(cmd+12u,ticket);o.WriteWord(cmd+16u,0x4321u);o.WriteWord(cmd+20u,0x5555u);o.WriteByte(cmd+24u,keep?1u:0u);o.WriteWord(cmd+28u,opcode==8u?0x3333u:0x8100u);o.WriteWord(cmd+32u,opcode==1u?0x8200u:0x9999u);
      if(opcode==7u){const U list=o.AllocateVmValue(8u,8u),node=o.AllocateVmValue(12u,12u),obj=o.AllocateVmValue(160u,1u);o.WriteWord(list,node);o.WriteWord(node,obj);o.WriteWord(node+4u,node);o.WriteWord(node+8u,0u);o.WriteWord(obj,0xb000u);o.WriteWord(cmd+28u,list);}
      Ops::Check(EnqueueOriginalDisposalRing(q,cmd,1u,o));
      const auto status=ExecuteOriginalDisposalCompleteWorkerStep(svc,out,o);
      Ops::Check(status==(opcode==2u?OriginalDisposalWorkerResult::Stop:opcode==0u?OriginalDisposalWorkerResult::Unhandled:OriginalDisposalWorkerResult::Continue));
      Ops::Check(o.live.contains(cmd)==(keep||opcode==0u));
      if(opcode==4u||opcode==5u)Ops::Check(o.ReadWord(cmd+20u)==0xaabbccddu);
      if(opcode==5u||opcode==6u||opcode==7u)Ops::Check(o.ReadWord(w+92u+12u*ticket)==2u);
      if(opcode==5u)Ops::Check(o.ReadWord(w+84u+12u*ticket)==0xaabbccddu);
      if(opcode==8u)Ops::Check(o.ReadWord(cmd+20u)==0xabcdef01u);
      if(keep||opcode==0u)o.ReleaseVmValue(cmd,36u,36u);
      Ops::Check(o.live.empty()&&o.free==cap&&!o.ready&&!o.lock&&!o.ReadWord(q+28u));
    }
    Ops::Check(o.signal==1u&&o.prepared==3u&&o.executed==2u&&o.resolved==1u&&o.called==1u&&o.published==1u&&o.thread_exit==1u);
    Ops::Check(o.closed==std::vector<U>({0x4000u,0x4008u})&&o.descriptors==std::vector<U>({0xe000u}));
    Ops::Check(o.tagged==((mode&8u)?std::vector<U>({storage,0xf000u}):std::vector<U>({0xf000u})));
    Ops::Check(!o.ReadWord(q)&&!o.ReadWord(q+8u)&&!o.ReadWord(q+24u)&&o.ReadWord(q+36u)==0x0000abcdu&&!o.ReadWord(tree)&&!o.ReadWord(w+3160u)&&!o.ReadWord(w+3164u)&&!o.ReadWord(w+3168u)&&o.ReadWord(w+80u)==0x00123456u&&!o.ReadWord(0x82e72ddcu));
  }
}
