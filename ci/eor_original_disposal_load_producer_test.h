#pragma once
#include "eor_original_disposal_load_producer.h"
#include <cstdlib>
#include <map>
#include <source_location>
#include <cstdio>

inline void TestOriginalDisposalLoadProducer(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  struct Ops{
    std::map<U,U> m,live,tokens;U next=0x100000u,lock=0,current=0x1235u,loads=0,prepares=0,publishes=0,destroys=0,barriers=0;
    static void Check(bool b,const std::source_location loc=std::source_location::current()){if(!b){std::fprintf(stderr,"check failed %u\n",loc.line());std::abort();}}
    U ReadWord(U a){return m.at(a);} U ReadByte(U a){return ReadWord(a)>>24u;}
    void WriteWord(U a,U v){m[a]=v;} void WriteByte(U a,U v){m[a]=(m.at(a)&0xffffffu)|((v&255u)<<24u);}
    U AllocateVmValue(U n,U b){Check(n==b&&(n==28u||n==36u)&&((n==28u)==bool(lock)));const U p=next;next+=64u;Check(live.emplace(p,n).second);for(U i=0;i<n;i+=4u)m[p+i]=0u;return p;}
    void ReleaseVmValue(U p,U n,U b){Check(n==b&&live.at(p)==n&&((n==28u)==bool(lock)));live.erase(p);}
    void LockOriginalDisposalTicket(U a,U t){Check(!lock&&t==0xffffffffu);lock=a;}
    void UnlockOriginalDisposalTicket(U a){Check(lock==a);lock=0u;}
    U CallOriginalThreadCurrentId(){return current;}
    U CallOriginalDisposalCreateSemaphore(U a,U i,U n,U p){Check(!a&&!i&&n==1u&&!p&&tokens.emplace(0x7777u,0u).second);return 0x7777u;}
    void CallOriginalDisposalCloseHandle(U h){Check(h==0x7777u&&tokens.erase(h)==1u);}
    U CallOriginalDisposalSemaphoreWait(U h,U t,U a){Check(!lock&&a==1u&&(t==0u||t==0xffffffffu));if(h==0x7777u||(h==0x4000u&&t==0xffffffffu&&!tokens.at(h))){Check(current==0x1235u);current=0x1234u;while(!tokens.at(h))Check(Pump());current=0x1235u;}auto& n=tokens.at(h);if(!n)return 258u;--n;return 0u;}
    U CallOriginalDisposalSemaphoreSignal(U h,U n,U p){Check(!lock&&n==1u&&!p);++tokens.at(h);return 1u;}
    void CallOriginalDisposalPrepare(U f,U r,U a,U b){Check(!lock&&f==0x1111u&&r==0x8000u&&a==0x4321u&&!b);++prepares;}
    U CallOriginalResourceLoadVirtual(U f,U o,U r,U c){Check(!lock&&f==0x2222u&&o==0x40000u&&r==0x8000u&&c==0x5555u);++loads;const U p=loads==1u?0x8800u:0x8900u;m[p]=0xb000u;m[p+8u]=m[p+12u]=0u;m[p+16u]=1u;return p;}
    void CallOriginalResourceLifecycleVirtual(U f,U p){Check(!lock&&p==0x8800u);if(f==0x3333u)++publishes;else if(f==0x5555u){Check(!ReadWord(p+16u));++destroys;}else Check(f==0x4444u);}
    U CallOriginalDisposalSpecialLoad(U,U){std::abort();}
    void CallOriginalDisposalSpecialPrepare(U,U,U){std::abort();}
    void CallOriginalDisposalDescriptorRelease(U){std::abort();}
    bool Pump(){if(!DequeueOriginalDisposalRing(0x20c8cu,0x9000u,0u,*this))return false;const auto cmd=ReadWord(0x9000u);if(ReadWord(cmd)==1u){const auto slot=ReadWord(cmd+32u);ReleaseVmValue(cmd,36u,36u);(void)SignalOriginalDisposalSemaphore(slot,*this);return true;}Check(ReadWord(cmd)==3u);OriginalDisposalResourceServices<Ops> services(*this);LoadOriginalDisposalResourceCommandWithServices(cmd,*this,services);return true;}
    void CallOriginalDisposalBarrier(U f,U s){Check(f==0x8260da80u&&s==0x20000u);++barriers;BarrierOriginalDisposalWithQueue(s,0x9100u,*this,OriginalDisposalProducerQueue(*this));}
  };
  constexpr U svc=0x20000u,q=svc+3212u,owner=0x40000u,storage=0x7000u;
  for(U mode=0;mode<64u;++mode){
    Ops o;const U cap=2u+(mode&3u),key=mode&4u?0xffffffffu:0x80000000u;
    o.m={{svc,0xa000u},{svc+12u,0x1234u},{0xa01cu,0x8260da80u},{q,0x4000u},{q+8u,0x4008u},{q+16u,cap-1u},{q+20u,cap-1u},{q+24u,cap},{q+28u,0u},{q+32u,storage},{owner,0xc000u},{owner+32u,0u},{owner+36u,0u},{owner+40u,0u},{owner+44u,0u},{0xc018u,0x2222u},{0x8000u,0xd000u},{0xd00cu,0x1111u},{0xb028u,0x3333u},{0xb040u,0x4444u},{0xb03cu,0x5555u},{0x9000u,0u},{0x9100u,0u},{0x9104u,0u}};
    o.tokens={{0x4000u,cap},{0x4008u,0u}};for(U i=0;i<cap;++i)o.m[storage+4u*i]=0u;
    OriginalDisposalResourceServices<Ops> services(o);auto queue=OriginalDisposalProducerQueue(o);
    auto load=[&](U blocking){return InvokeOriginalDisposalLoadWithQueue(svc,owner,key,0x8000u,0x4321u,0x5555u,blocking,o,queue);};
    Ops::Check(services.Reserve(owner,key)==1u&&services.Reserve(owner,key)==2u);
    Ops::Check(!load(0x100u)&&!o.loads&&o.ReadWord(q+28u)==1u);
    if(mode&8u)Ops::Check(o.Pump());
    Ops::Check(load(mode&16u?255u:1u)==0x8800u&&o.loads==1u&&o.prepares==1u&&o.publishes==1u&&o.barriers==1u);
    Ops::Check(o.ReadWord(0x8810u)==2u&&!o.ReadWord(owner+40u)&&o.live.size()==1u);
    services.Release(0x8800u);services.Release(0x8800u);Ops::Check(o.destroys==1u&&o.live.empty()&&!o.ReadWord(owner+32u));
    o.current=0x1234u;Ops::Check(load(mode&32u?0u:1u)==0x8900u&&o.loads==2u&&o.prepares==2u&&o.barriers==1u);
    Ops::Check(o.live.empty()&&!o.lock&&!o.ReadWord(q+28u)&&o.tokens.at(0x4000u)==cap&&!o.tokens.at(0x4008u));
    o.m[0x9200u]=0u;o.m[0x9204u]=0x80000000u;o.m[0x9208u]=0x80000000u;o.m[0x920cu]=0xffffffffu;
    Ops::Check(FindOriginalDisposalSortedKey(0x80000000u,0x9200u,4u,o)==1u&&FindOriginalDisposalSortedKey(1u,0x9200u,4u,o)==0xffffffffu&&FindOriginalDisposalSortedKey(0u,0u,0u,o)==0xffffffffu);
  }
}
