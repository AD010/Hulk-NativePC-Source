#pragma once
#include "eor_original_disposal_producers.h"
#include <map>
#include <cstdlib>

inline void TestOriginalDisposalProducers(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  struct Ops {
    std::map<U,U> m,live,tokens;U next=0x100000u,lock=0u,current=0x1235u,prepares=0,executes=0,functions=0,barriers=0,resolves=0,releases=0,closes=0;
    static void Check(bool b){if(!b)std::abort();}
    U ReadWord(U a){return m.at(a);} U ReadByte(U a){return ReadWord(a)>>24u;}
    void WriteWord(U a,U v){m[a]=v;} void WriteByte(U a,U v){m[a]=(m.at(a)&0xffffffu)|((v&255u)<<24u);}
    U AllocateVmValue(U n,U b){Check(!lock&&n==36u&&b==36u);const U p=next;next+=64u;Check(live.emplace(p,n).second);for(U i=0;i<n;i+=4u)m[p+i]=0xabcdefu;return p;}
    void ReleaseVmValue(U p,U n,U b){Check(!lock&&n==36u&&b==36u&&live.erase(p)==1u);}
    void LockOriginalDisposalTicket(U a,U t){Check(!lock&&t==0xffffffffu);lock=a;}
    void UnlockOriginalDisposalTicket(U a){Check(lock==a);lock=0;}
    U CallOriginalThreadCurrentId(){return current;}
    U CallOriginalDisposalCreateSemaphore(U a,U initial,U maximum,U name){Check(!a&&!initial&&maximum==1u&&!name&&tokens.emplace(0x7777u,0u).second);return 0x7777u;}
    void CallOriginalDisposalCloseHandle(U h){Check(h==0x7777u&&tokens.erase(h)==1u);++closes;}
    U CallOriginalDisposalSemaphoreWait(U h,U t,U a){Check(!lock&&a==1u&&(t==0u||t==0xffffffffu));if(h==0x7777u){Check(t==0xffffffffu&&current==0x1235u);current=0x1234u;while(!tokens.at(h))Check(Pump());current=0x1235u;}auto& n=tokens.at(h);if(!n)return 258u;--n;return 0u;}
    U CallOriginalDisposalSemaphoreSignal(U h,U n,U p){Check(!lock&&n==1u&&!p);++tokens.at(h);return 1u;}
    void CallOriginalDisposalPrepare(U f,U p,U a,U b){Check(f==0x1111u&&p==0x8000u&&a==0x4321u&&!b);++prepares;}
    U CallOriginalDisposalExecute(U f,U p,U a,U b){Check(f==0x2222u&&p==0x8000u&&a==0x9999u&&b==0x5555u);++executes;return 0xaabbccddu;}
    U CallOriginalDisposalFunction(U f,U a){Check(f==0x3333u&&a==0x9999u);++functions;return 0xabcdef01u;}
    U CallOriginalDisposalResolve(U p,U target){Check(p==0x8000u&&target==0x82e7c9c0u);++resolves;return p;}
    void CallOriginalDisposalResolved(U p){Check(p==0x8000u);++releases;}
    bool Pump(){if(!DequeueOriginalDisposalRing(0x20c8cu,0x9000u,0u,*this))return false;return ExecuteOriginalDisposalAdditionalCommand(0x20004u,ReadWord(0x9000u),*this);}
    void CallOriginalDisposalBarrier(U f,U service){Check(f==0x8260da80u&&service==0x20000u);++barriers;BarrierOriginalDisposalWithQueue(service,0x9100u,*this,OriginalDisposalProducerQueue(*this));}
  };
  constexpr U svc=0x20000u,q=svc+3212u,storage=0x7000u;
  for(U mode=0;mode<64u;++mode){
    Ops o;const U capacity=2u+(mode&3u),start=(mode&4u)?255u:0u;const bool self=bool(mode&8u);o.current=self?0x1234u:0x1235u;
    o.m={{svc,0xa000u},{0xa01cu,0x8260da80u},{svc+12u,0x1234u},{q,0x4000u},{q+8u,0x4008u},{q+16u,capacity-1u},{q+20u,capacity-1u},{q+24u,capacity},{q+28u,0u},{q+32u,storage},{svc+3160u,start},{0x8000u,0xb000u},{0xb004u,0x2222u},{0xb00cu,0x1111u},{0x9000u,0u},{0x9100u,0u},{0x9104u,0u}};
    o.tokens={{0x4000u,capacity},{0x4008u,0u}};for(U i=0;i<capacity;++i)o.m[storage+4u*i]=0u;
    for(U i=0;i<256u;++i){o.m[svc+88u+12u*i]=0x9988u;o.m[svc+92u+12u*i]=0xabcdefu;o.m[svc+96u+12u*i]=0xffffffffu;}
    const auto queue=OriginalDisposalProducerQueue(o);
    const U a=SubmitOriginalDisposalInvokeWithQueue(svc,0x8000u,0x9999u,0x4321u,0x5555u,o,queue);Ops::Check(a==start&&!PollOriginalDisposalTicketNative(svc,a,o));
    Ops::Check(o.Pump()&&PollOriginalDisposalTicketNative(svc,a,o)&&ReadOriginalDisposalTicketResult(svc,a,o)==0xaabbccddu);ReleaseOriginalDisposalTicketNative(svc,a,o);Ops::Check(!ReadOriginalDisposalTicketResult(svc,a,o));
    const U b=SubmitOriginalResourceReleaseWithQueue(svc,0x8000u,o,queue);Ops::Check(b==((start+1u)&255u)&&o.Pump()&&PollOriginalDisposalTicketNative(svc,b,o));ReleaseOriginalDisposalTicketNative(svc,b,o);
    Ops::Check(InvokeOriginalDisposalWithQueue(svc,0x8000u,0x9999u,0x4321u,0x5555u,o,queue)==0xaabbccddu);
    const U blocking=(mode&16u)?0x100u:0x101u;
    Ops::Check(InvokeOriginalDisposalFunctionWithQueue(svc,0x3333u,0x9999u,blocking,o,queue)==((self||(blocking&255u))?0xabcdef01u:0u));
    if(!self&&!(blocking&255u))Ops::Check(o.Pump());
    BarrierOriginalDisposalWithQueue(svc,0x9100u,o,queue);
    const U expected_barriers=self?0u:1u+U(bool(blocking&255u));Ops::Check(o.barriers==expected_barriers&&o.closes==expected_barriers+U(!self));
    Ops::Check(o.prepares==2u&&o.executes==2u&&o.functions==1u&&o.resolves==1u&&o.releases==1u&&o.live.empty()&&!o.lock&&!o.ReadWord(q+28u));
    RequestOriginalDisposalStopWithQueue(svc,o,queue);Ops::Check(DequeueOriginalDisposalRing(q,0x9000u,0u,o));const U stop=o.ReadWord(0x9000u);Ops::Check(o.ReadWord(stop)==2u&&o.ReadWord(stop+4u)==0xabcdefu);o.ReleaseVmValue(stop,36u,36u);
    Ops::Check(o.live.empty()&&o.tokens.at(0x4000u)==capacity&&!o.tokens.at(0x4008u));
  }
}
