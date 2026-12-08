#pragma once
#include "eor_original_disposal_startup.h"
#include <map>
#include <vector>
#include <cstdlib>

inline void TestOriginalDisposalStartup(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  struct Ops{
    std::map<U,U> m,tokens;std::vector<U> closed,freed;U attempts=0,fail=0,capacity=0,lock=0,threads=0,waits=0,names=0,post=0;
    static void Check(bool b){if(!b)std::abort();}
    U ReadWord(U a){return m.at(a);} U ReadByte(U a){return ReadWord(a)>>24u;}
    void WriteWord(U a,U v){m[a]=v;} void WriteByte(U a,U v){m[a]=(m.at(a)&0xffffffu)|((v&255u)<<24u);}
    U CallOriginalDisposalTaggedAllocate(U n){Check(n==4u*capacity);if(fail&4u)return 0u;return 0x8000u;}
    void CallOriginalDisposalTaggedFree(U p){freed.push_back(p);}
    U CallOriginalDisposalCreateSemaphore(U a,U initial,U maximum,U name){Check(!a&&!name&&maximum==capacity&&initial==(attempts?0u:capacity));U bit=1u<<attempts++,h=0x4000u+8u*(attempts-1u);if(fail&bit)return 0u;Check(tokens.emplace(h,initial).second);return h;}
    void CallOriginalDisposalCloseHandle(U h){Check(!lock);closed.push_back(h);if(h!=0x7777u)Check(tokens.erase(h)==1u);}
    U CallOriginalDisposalSemaphoreWait(U h,U t,U a){Check(!lock&&a==1u&&(t==0u||t==0xffffffffu));auto& count=tokens.at(h);if(!count)return 258u;--count;return 0u;}
    U CallOriginalDisposalSemaphoreSignal(U h,U n,U p){Check(!lock&&n==1u&&!p&&tokens.at(h)<capacity);++tokens.at(h);return 1u;}
    void LockOriginalDisposalTicket(U a,U t){Check(!lock&&a==0x20cb4u&&t==0xffffffffu);lock=a;}
    void UnlockOriginalDisposalTicket(U a){Check(lock==a);lock=0u;}
    OriginalThreadCreateResult CallOriginalThreadCreate(U a,U b,U c,U d,U e){Check(!a&&b==32768u&&c==0x826cd498u&&d==0x20004u&&e==4u&&names==1u);++threads;return {0x7777u,0x5000u};}
    void CallOriginalThreadPriority(U h,U p){Check(h==0x7777u&&p==1u);}
    void CallOriginalThreadResume(U h,U a){Check(h==0x7777u&&!a&&ReadWord(0x2000cu)==0x5000u);}
    void CallOriginalThreadName(U dst,U name){Check(dst==0x2001cu&&name==0x82068fb0u);++names;}
    void CallOriginalThreadPostStart(U h){Check(h==0x7777u&&threads==1u);++post;}
    void CallOriginalThreadWait(U h,U t){Check(h==0x7777u&&t==0xffffffffu);++waits;}
  };
  constexpr U svc=0x20000u,w=svc+4u,q=svc+3212u,out=0x9000u;
  for(U mode=0;mode<128u;++mode){
    Ops o;const bool start=mode>=64u;const U borrowed=(mode&8u)?0xa000u:0u;
    o.capacity=start?64u:1u+((mode>>4u)&3u);o.fail=start?0u:mode&7u;
    for(U off=0;off<40u;off+=4u)o.WriteWord(q+off,0x12345678u);
    o.m[w+4u]=0u;o.m[w+8u]=0u;o.m[w+12u]=0u;o.m[w+16u]=0u;o.m[w+20u]=0u;o.m[OriginalThreadList]=0u;o.m[0x82072e24u]=1u;o.m[svc+84u]=0x00123456u;
    bool ok;
    if(start){StartOriginalDisposalService(svc,o);ok=true;Ops::Check(o.names==1u&&o.post==1u&&o.threads==1u&&o.ReadByte(svc+84u)==1u&&FindOriginalThread(0x5000u,o)==w);}
    else ok=InitializeOriginalDisposalRing(q,o.capacity,borrowed,o);
    const bool owns=start||!borrowed;
    const bool expect=!(o.fail&3u)&&(!owns||!(o.fail&4u));
    Ops::Check(ok==expect&&o.attempts==2u);
    if(!ok){Ops::Check(o.tokens.empty()&&o.ReadWord(q+24u)==0x12345678u&&o.ReadWord(q+16u)==0x12345678u&&o.ReadWord(q+20u)==0x12345678u&&o.ReadWord(q+28u)==0x12345678u&&!o.ReadByte(q+36u));Ops::Check(o.freed.size()==U(owns)&&o.closed.size()==2u-U(bool(o.fail&1u))-U(bool(o.fail&2u)));continue;}
    Ops::Check(o.ReadWord(q+24u)==o.capacity&&o.ReadByte(q+36u)==U(owns)&&o.ReadWord(q+32u)==(owns?0x8000u:borrowed));
    for(U cycle=0;cycle<3u;++cycle){for(U i=0;i<o.capacity;++i)Ops::Check(EnqueueOriginalDisposalRing(q,1u+i+cycle*o.capacity,0u,o));Ops::Check(!EnqueueOriginalDisposalRing(q,0xdeadbeefu,0u,o));for(U i=0;i<o.capacity;++i)Ops::Check(DequeueOriginalDisposalRing(q,out,0u,o)&&o.ReadWord(out)==1u+i+cycle*o.capacity);Ops::Check(!DequeueOriginalDisposalRing(q,out,0u,o));}
    DestroyOriginalDisposalRing(q,o);Ops::Check(o.tokens.empty()&&o.freed.size()==U(owns)&&o.closed==std::vector<U>({0x4000u,0x4008u}));
    if(start){JoinOriginalThread(w,o);JoinOriginalThread(w,o);Ops::Check(o.waits==1u&&o.closed.back()==0x7777u&&!o.ReadWord(w+4u)&&o.ReadWord(w+8u)==0x5000u);}
  }
}
