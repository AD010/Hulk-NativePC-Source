#pragma once
#include "eor_original_deferred_disposal.h"
#include <cstdlib>
#include <map>
#include <vector>

inline void TestOriginalDeferredDisposal(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  struct Ops{
    std::map<U,U> m,live;std::vector<U> deleted,transferred;U next=0xa000u,locks=0,grows=0,tickets=0,polls=0;bool locked=false,complete=false,fail=false;
    static void Check(bool b){if(!b)std::abort();}
    U ReadWord(U a){return m.at(a);}
    U ReadByte(U a){return ReadWord(a)&255u;}
    void WriteWord(U a,U v){m[a]=v;}
    void WriteByte(U a,U v){m[a]=v&255u;}
    U AllocateVmValue(U n,U b){Check(n==b&&(n==8u||n==12u));if(n==12u&&fail)return 0u;const U p=next;next+=16u;Check(!live.contains(p));live[p]=n;return p;}
    void ReleaseVmValue(U p,U n,U b){Check(n==b&&live.at(p)==n);live.erase(p);}
    void LockOriginalDisposal(U a,U b){Check(!locked&&a==0x21c8u&&b==0xffffffffu);locked=true;++locks;}
    void UnlockOriginalDisposal(U a){Check(locked&&a==0x21c8u);locked=false;}
    U QueryOriginalDisposalClass(U f,U p){Check(locked&&f==0x1111u&&(p==0x3000u||p==0x3100u||p==0x3200u));return p==0x3100u?0x101u:0x100u;}
    void GrowOriginalDisposalCommands(U a,U b){Check(locked&&a==0x82e68480u&&b==1u&&!grows);++grows;WriteWord(a+180u,0xb000u);WriteWord(a+184u,0xb018u);}
    void CallOriginalDisposalDelete(U f,U p){Check(!locked&&f==0x2222u&&ReadByte(0x53c0u)==1u&&live.at(p)==160u);live.erase(p);deleted.push_back(p);}
    U CallOriginalDisposalTicketSubmit(U f,U p,U a){Check(f==0x3333u&&p==0x6000u&&ReadByte(0x53c0u)==1u&&live.at(a)==8u&&ReadByte(a+4u)==1u);transferred.push_back(a);return 0x5678u;}
    U CallOriginalDisposalTicketPoll(U f,U p,U a){Check(f==0x4444u&&p==0x6000u&&a==0x5678u);++polls;return complete?0x101u:0x100u;}
    void CallOriginalDisposalTicketRelease(U f,U p,U a){Check(f==0x5555u&&p==0x6000u&&(a==0x1234u||a==0x5678u));++tickets;}
  };
  const auto check=Ops::Check;
  constexpr U manager=0x2000u,render=0x5000u,commands=0x82e68480u,state=0x82e2d350u;
  for(U mode=0;mode<16u;++mode){
    Ops o;const bool alternate=bool(mode&1u),grow=bool(mode&2u),old=bool(mode&4u),fail=bool(mode&8u);
    const U cmd=grow?0xb000u:0x8000u;
    o.m={{manager+448u,0u},{manager+452u,0u},{commands+180u,0x8000u},{commands+184u,grow?0x8000u:0x8018u},{0x82e78710u,render},{render+948u,0u},{render+960u,0u},{state+4u,old?0x1234u:0xffffffffu},{state,0u},{0x82e72ddcu,0x6000u},{0x6000u,0x6100u},{0x6138u,0x3333u},{0x613cu,0x4444u},{0x6140u,0x5555u},{0x3000u,0x4000u},{0x3100u,0x4000u},{0x3200u,0x4000u},{0x4004u,0x2222u},{0x4008u,0x1111u}};
    for(U p:{0x3000u,0x3100u,0x3200u})o.live[p]=160u;
    QueueOriginalDeferredDisposal(manager,0x3000u,o);QueueOriginalDeferredDisposal(manager,0x3100u,o);
    o.fail=fail;QueueOriginalDeferredDisposal(manager,0x3200u,o);o.fail=false;
    const U first=o.ReadWord(manager+448u),second=o.ReadWord(manager+452u);
    check(!o.locked&&first!=second&&o.live.at(first)==8u&&o.live.at(second)==8u&&o.locks==3u);
    check(o.ReadWord(o.ReadWord(first))==0x3000u&&o.ReadWord(o.ReadWord(second))==0x3100u);
    FlushOriginalDeferredDisposals(manager,alternate,o);
    check(o.locks==4u&&!o.locked&&!o.ReadWord(manager+448u)&&!o.ReadWord(manager+452u)&&o.grows==U(grow));
    check(o.ReadWord(commands+180u)==cmd+24u&&o.ReadWord(cmd)==0x825d2cc8u&&o.ReadWord(cmd+4u)==12u&&o.ReadWord(cmd+8u)==(alternate?second:first));
    check(o.ReadWord(cmd+12u)==(alternate?0x825d2ce0u:0x825d2cc8u)&&o.ReadWord(cmd+20u)==(alternate?first:second));
    check(!ExecuteOriginalDeferredDisposalCommand(0x825d2cd0u,0u,o));
    for(U a:{cmd,cmd+12u})check(ExecuteOriginalDeferredDisposalCommand(o.ReadWord(a),a,o));
    ConsumeOriginalDeferredDisposals(render,o);
    check(!o.ReadWord(render+948u)&&!o.ReadByte(render+960u));
    if(alternate){
      check(o.deleted==std::vector<U>{0x3100u}&&o.transferred==std::vector<U>{first}&&o.tickets==U(old));
      check(o.live.contains(first)&&o.live.contains(0x3000u)&&o.live.contains(0x3200u)&&!o.live.contains(second));
      check(o.ReadWord(state)==2u&&o.ReadWord(state+4u)==0x5678u);
      PollOriginalAsyncDisposal(state,o);check(o.ReadWord(state)==2u&&o.polls==1u);
      o.complete=true;PollOriginalAsyncDisposal(state,o);check(o.ReadWord(state)==3u&&o.ReadWord(state+4u)==0xffffffffu&&o.tickets==1u+U(old)&&o.polls==2u);
      PollOriginalAsyncDisposal(state,o);check(o.polls==2u);
      // Async list is still owned by the external resource service in this
      // model. It is deliberately NOT freed by the recovered renderer.
    }else{
      check(o.deleted.size()==(fail?2u:3u)&&o.deleted.front()==0x3000u&&o.deleted.back()==0x3100u&&o.transferred.empty());
      check(o.live.size()==U(fail)&&o.live.contains(0x3200u)==fail);
    }
    ConsumeOriginalDeferredDisposals(render,o);check(!o.ReadWord(render+948u));
  }
}
