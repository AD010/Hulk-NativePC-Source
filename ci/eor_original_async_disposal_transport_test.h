#pragma once
#include "eor_original_async_disposal_transport.h"
#include <cstdlib>
#include <map>

inline void TestOriginalAsyncDisposalTransport(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  struct Ops{
    std::map<U,U> m,live;U next=0x100000u,lock=0u,free=0u,ready=0u,retries=0u,waits=0u,signals=0u,unknown=0u;
    static void Check(bool ok){if(!ok)std::abort();}
    U ReadWord(U a){return m.at(a);}
    U ReadByte(U a){return ReadWord(a)>>24u;}
    void WriteWord(U a,U v){m[a]=v;}
    void WriteByte(U a,U v){m[a]=(ReadWord(a)&0xffffffu)|((v&255u)<<24u);}
    U AllocateVmValue(U n,U b){Check(!lock&&((n==36u&&b==36u)||(n==8u&&b==8u)||(n==12u&&b==12u)||(n==160u&&b==1u)));const U p=next;next+=256u;Check(live.emplace(p,n).second);for(U i=0;i<n;i+=4u)WriteWord(p+i,0xababababu);return p;}
    void ReleaseVmValue(U p,U n,U b){Check(!lock&&live.at(p)==n&&(n==b||(n==160u&&b==1u)));live.erase(p);}
    void LockOriginalDisposalTicket(U a,U t){Check(!lock&&t==0xffffffffu&&(a==0x20c70u||a==0x20cb4u));lock=a;}
    void UnlockOriginalDisposalTicket(U a){Check(lock==a);lock=0u;}
    U CallOriginalDisposalSemaphoreWait(U h,U t,U alert){Check(!lock&&(h==0x4000u||h==0x4008u)&&(t==0xffffffffu||t==0u)&&alert==1u);++waits;if(retries){--retries;return 0xc0u;}U& tokens=h==0x4000u?free:ready;if(!tokens)return 258u;--tokens;return 0u;}
    U CallOriginalDisposalSemaphoreSignal(U h,U n,U prev){Check(!lock&&n==1u&&!prev&&(h==0x4000u||h==0x4008u));++signals;++(h==0x4000u?free:ready);return 1u;}
    void CallOriginalDisposalDelete(U,U){std::abort();}
    void CallOriginalDisposalDestructor(U,U,U){std::abort();}
  };
  constexpr U svc=0x20000u,q=svc+3212u,storage=0x8000u,out=0x9000u,vt=0xa000u;
  const auto check=Ops::Check;
  for(U mode=0;mode<64u;++mode){
    Ops o;const U capacity=1u+(mode&3u),start=mode&4u?255u:7u,cursor=capacity-1u,rounds=1u+((mode>>3u)&7u);o.free=capacity;
    o.m={{q,0x4000u},{q+8u,0x4008u},{q+16u,cursor},{q+20u,cursor},{q+24u,capacity},{q+28u,0u},{q+32u,storage},{svc+3160u,start},{vt,0x8261ee60u},{vt+4u,0x8261bfe0u},{out,0x12345678u}};
    for(U i=0;i<capacity;++i)o.WriteWord(storage+4u*i,0xccccccccu);
    for(U i=0;i<256u;++i){o.WriteWord(svc+92u+12u*i,0xabcdefu);o.WriteWord(svc+96u+12u*i,0xffffffffu);}
    auto unknown=[&](U worker,U cmd){check(worker==svc+4u&&o.ReadWord(cmd)==8u);++o.unknown;o.ReleaseVmValue(cmd,36u,36u);};
    check(!ExecuteOriginalDisposalWorkerStep(svc,out,o,unknown)&&o.ReadWord(out)==0x12345678u);
    for(U i=0;i<rounds;++i){
      const U list=o.AllocateVmValue(8u,8u),node=o.AllocateVmValue(12u,12u),obj=o.AllocateVmValue(160u,1u);
      o.WriteWord(list,node);o.WriteWord(node,obj);o.WriteWord(node+4u,node);o.WriteWord(node+8u,0u);o.WriteWord(obj,vt);
      o.retries=mode&1u;
      const U ticket=SubmitOriginalDisposalTicketWithRing(svc,list,o);
      check(ticket==((start+i)&255u)&&!PollOriginalDisposalTicketNative(svc,ticket,o));
      check(o.free==capacity-1u&&o.ready==1u&&o.ReadWord(q+28u)==1u);
      o.retries=mode&2u;
      check(ExecuteOriginalDisposalWorkerStep(svc,out,o,unknown));
      check(PollOriginalDisposalTicketNative(svc,ticket,o)&&o.ReadByte(svc+92u+12u*ticket)==1u&&o.ReadWord(obj)==0x82063d70u);
      ReleaseOriginalDisposalTicketNative(svc,ticket,o);
      check(!o.ReadByte(svc+92u+12u*ticket)&&o.live.empty()&&o.free==capacity&&!o.ready&&!o.ReadWord(q+28u));
      check(o.ReadWord(q+16u)==(cursor+i+1u)%capacity&&o.ReadWord(q+20u)==o.ReadWord(q+16u));
    }
    // Fill the ring, prove timeout leaves state unchanged, and pass unknown
    // opcodes to an explicit owner rather than silently losing commands.
    for(U i=0;i<capacity;++i){const U cmd=o.AllocateVmValue(36u,36u);o.WriteWord(cmd,8u);check(EnqueueOriginalDisposalRing(q,cmd,0u,o));}
    const auto before=o.m;check(!EnqueueOriginalDisposalRing(q,0xdeadbeefu,0u,o)&&o.m==before);
    for(U i=0;i<capacity;++i)check(ExecuteOriginalDisposalWorkerStep(svc,out,o,unknown));
    check(o.unknown==capacity&&o.live.empty()&&!o.lock&&o.free==capacity&&!o.ready&&!o.ReadWord(q+28u));
    check(!ExecuteOriginalDisposalWorkerStep(svc,out,o,unknown));
  }
}
