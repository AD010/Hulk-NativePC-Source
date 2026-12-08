#pragma once
#include "eor_original_async_disposal_worker.h"
#include <cstdlib>
#include <map>
#include <vector>

inline void TestOriginalAsyncDisposalWorker(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  struct Ops{
    std::map<U,U> m,live;std::vector<U> commands,deleted;U next=0x6000u,locks=0;bool locked=false;
    static void Check(bool ok){if(!ok)std::abort();}
    U ReadWord(U a){return m.at(a);}
    U ReadByte(U a){return ReadWord(a)>>24u;}
    void WriteWord(U a,U v){m[a]=v;}
    void WriteByte(U a,U v){m[a]=(ReadWord(a)&0xffffffu)|((v&255u)<<24u);}
    U AllocateVmValue(U n,U b){Check(n==b&&n==36u);const auto p=next;next+=64u;Check(live.emplace(p,n).second);for(U i=0;i<n;i+=4u)m[p+i]=0xababababu;return p;}
    void ReleaseVmValue(U p,U n,U b){Check(live.at(p)==n&&(n==b||(n==160u&&b==1u)));live.erase(p);}
    void LockOriginalDisposalTicket(U a,U timeout){Check(!locked&&a==0x20c70u&&timeout==0xffffffffu);locked=true;++locks;}
    void UnlockOriginalDisposalTicket(U a){Check(locked&&a==0x20c70u);locked=false;}
    void EnqueueOriginalDisposalTicketCommand(U a,U cmd,U f){Check(!locked&&a==0x20c8cu&&f==1u&&live.at(cmd)==36u);commands.push_back(cmd);}
    void CallOriginalDisposalDelete(U f,U p){Check(f==0x1111u&&live.at(p)==160u);deleted.push_back(p);ReleaseVmValue(p,160u,1u);}
    void CallOriginalDisposalDestructor(U f,U p,U flags){Check(f==0x2222u&&flags==1u&&live.at(p)==160u);deleted.push_back(p);ReleaseVmValue(p,160u,1u);}
  };
  const auto check=Ops::Check;constexpr U svc=0x20000u,list=0x8000u;
  for(U mode=0;mode<64u;++mode){
    Ops o;const U start=mode&1u?255u:7u,skip=(mode>>1u)&3u,count=(mode>>3u)&3u;const bool keep=bool(mode&32u);
    o.WriteWord(svc+3160u,start);for(U i=0;i<256u;++i){o.WriteWord(svc+92u+12u*i,0xabcdefu);o.WriteWord(svc+96u+12u*i,0xffffffffu);}
    for(U i=0;i<skip;++i)o.WriteByte(svc+92u+12u*((start+i)&255u),1u);
    o.live[list]=8u;o.WriteWord(list,count?0x8100u:0u);
    for(U i=0;i<count;++i){const U n=0x8100u+16u*i,p=0x9000u+256u*i,vt=0xb000u+8u*i;o.live[n]=12u;o.live[p]=160u;
      o.WriteWord(n,p);o.WriteWord(n+4u,i?n-16u:0x8100u+16u*(count-1u));o.WriteWord(n+8u,i+1u<count?n+16u:0u);
      o.WriteWord(p,vt);o.WriteWord(vt,i==2u?0x2222u:0x8261ee60u);o.WriteWord(vt+4u,i==0u?0x1111u:0x8261bfe0u);}
    const auto ticket=SubmitOriginalDisposalTicketNative(svc,list,o),cmd=o.commands.at(0);
    const U slot=svc+92u+12u*ticket;
    check(ticket==((start+skip)&255u)&&o.ReadWord(svc+3160u)==start+skip+1u&&o.locks==1u&&!o.locked);
    check(o.ReadWord(slot)==0x01abcdefu&&!o.ReadWord(slot+4u)&&!PollOriginalDisposalTicketNative(svc,ticket,o));
    check(o.ReadWord(cmd)==7u&&o.ReadWord(cmd+12u)==ticket&&o.ReadWord(cmd+28u)==list&&o.ReadWord(cmd+16u)==0xababababu);
    if(keep)o.WriteByte(cmd+24u,1u);
    check(ExecuteOriginalDisposalTicketCommand(svc,cmd,o));
    check(o.ReadWord(slot)==2u&&!o.ReadWord(slot+4u)&&!PollOriginalDisposalTicketNative(svc,ticket,o));
    check(o.live.size()==U(keep)&&o.live.contains(cmd)==keep&&!o.ReadWord(list));
    if(count>=2u)check(o.ReadWord(0x9100u)==0x82063d70u);
    // Do not assume the worker signals completion at +96. Independently
    // verify the exact poll/release contract using an externally set word.
    o.WriteWord(slot+4u,2u);check(PollOriginalDisposalTicketNative(svc,ticket,o));
    o.WriteWord(slot,0xff123456u);ReleaseOriginalDisposalTicketNative(svc,ticket,o);check(o.ReadWord(slot)==0x123456u&&o.ReadWord(slot+4u)==2u);
    if(keep){o.WriteWord(cmd,8u);check(!ExecuteOriginalDisposalTicketCommand(svc,cmd,o));o.ReleaseVmValue(cmd,36u,36u);}
    check(o.live.empty());
  }
}
