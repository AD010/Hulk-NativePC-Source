#include "../native_port/src/eor_original_fence_pending.h"
#include "../native_port/src/eor_native_fence_issue.h"
#include "../native_port/src/eor_native_gpu_watchdog.h"
#include <cstdlib>
#include <iostream>
using namespace hulk::eor::xdk;
static void Check(bool v){if(!v)std::abort();}
static void TestNativeFenceIssuePlan(){
  unsigned cases=0;
  for(unsigned flags=0;flags<256;++flags)for(uint32_t ext:{0u,1u,0xffffffffu}) {
    unsigned reads=0;
    auto mode=ReadOriginalFenceDeliveryMode(0x10000u,
        [&](uint32_t a)->std::optional<uint32_t>{Check(a==0x10000u+21532u && reads++==0);return ext;},
        [&](uint32_t a)->std::optional<uint8_t>{Check(a==0x10000u+10941u && reads++==1);return uint8_t(flags);});
    Check(mode && *mode==(ext!=0 || (flags/2)%2==0));Check(reads==(ext?1u:2u));++cases;
  }
  uint32_t rng=1;
  for(unsigned i=0;i<100000;++i){
    rng=rng*1664525u+1013904223u;
    NativeFenceIssueInput in{0x10000u,0x80000004u,uint32_t((rng&0x1ffff000u)|0xa0000000u),rng>>8,0x80000000u,rng,bool(i&1u)};
    if(i%5==0)in.completion=(in.completion&0x1fffffffu)|0xe0000000u;
    auto p=BuildNativeFenceIssuePlan(in);Check(bool(p));Check(p->returned==in.packet+40u);
    Check(p->count==(in.external_delivery?13u:15u));
    const auto* w=p->writes.data();
    Check(w[0].address==in.device+13244u && w[0].value==in.segment);
    Check(w[1].address==in.device+13240u && w[1].value==in.cursor);
    const auto phys=[](uint32_t x){return ((x%0x20000000u)+(x>=0xe0000000u?4096u:0u))|2u;};
    const std::array<uint32_t,10> expected{0xc0003b00u,32767u,0xc0025800u,3u,phys(in.completion+4u),in.cursor+(in.segment%4u),0xc0025800u,3u,phys(in.completion),in.ticket};
    for(unsigned j=0;j<10;++j){Check(w[j+2].address==in.packet+j*4u);Check(w[j+2].value==expected[j]);}
    if(!in.external_delivery){Check(w[12].address==in.completion && w[12].value==in.ticket);Check(w[13].address==in.completion+4u && w[13].value==expected[5]);}
    Check(w[p->count-1].address==in.device+10908u && w[p->count-1].value==uint32_t(in.ticket+2u));
    auto alias=in;alias.completion=alias.packet;Check(!BuildNativeFenceIssuePlan(alias));
    ++cases;
  }
  std::cout<<cases<<" native fence issue/mode cases passed\n";
}
static void TestNativeWatchdogSteps(){
  constexpr uint32_t watchdog=0x10050u,tls=0x20000u,device=0x30000u,clock=0x40000u,id=0x50000u,completion=0x60000u;
  uint64_t cases=0;
  for(bool disabled:{false,true})for(bool changed:{false,true})for(bool same_thread:{false,true})for(bool reset:{false,true})
  for(uint32_t elapsed:{0u,1u,4999u,5000u,5001u,UINT32_MAX})for(uint32_t now:{0u,1u,0x7fffffffu,0xfffffffeu,UINT32_MAX})
  for(uint32_t again:{0u,5u,7u,UINT32_MAX}){
    unsigned n=0,tls_reads=0,completed_reads=0;
    auto word=[&](uint32_t a)->std::optional<uint32_t>{++n;switch(a){
      case watchdog:return device;case tls+256u:return tls_reads++?id:clock;
      case device+10896u:return completion;case watchdog+8u:return 5u;
      case clock+88u:return now;case completion:return completed_reads++?again:(changed?6u:5u);
      case id+332u:return 12u;case device+10888u:return same_thread?12u:13u;
      case device+11004u:return uint32_t(reset);case watchdog+12u:return now-elapsed;
      default:std::abort();}};
    auto byte=[&](uint32_t a)->std::optional<uint8_t>{Check(a==device+10941u);return uint8_t(disabled?2u:0u);};
    auto plan=PlanNativeWatchdogStep(watchdog,tls,word,byte);
    if(disabled){Check(plan && !plan->keep_waiting && !plan->count && n==1u);}
    else if(!changed && !(same_thread&&reset) && elapsed>=5000u){Check(!plan);}
    else {Check(plan && plan->keep_waiting);unsigned i=0;
      if(changed){Check(plan->writes[i].address==watchdog+12u && plan->writes[i++].value==now);Check(plan->writes[i].address==watchdog+8u && plan->writes[i++].value==again);}
      if(same_thread&&reset){Check(plan->writes[i].address==watchdog+12u && plan->writes[i++].value==now);}
      Check(plan->count==i);Check(completed_reads==(changed?2u:1u));Check(tls_reads==2u);
    }
    ++cases;
  }
  for(uint64_t lr:{0x82880cb8ull,0x8289dba8ull,0x8289ef38ull,0x82884bf0ull,0x82884cd4ull,0x82885b7cull,0x82885c90ull,0x8289d4c4ull,0x8289dc90ull,0x8289f584ull}){
    uint32_t offset=lr==0x82880cb8ull?160u:(lr==0x8289dba8ull||lr==0x8289ef38ull?96u:80u);
    Check(NativeWatchdogCallMatches(lr,0x10000u,0x10000u+offset));Check(!NativeWatchdogCallMatches(lr,0x10000u,0x10000u+offset+4u));Check(!NativeWatchdogCallMatches(lr+4u,0x10000u,0x10000u+offset));++cases;
  }
  std::cout<<cases<<" native watchdog branch and callsite cases passed\n";
}
int main(){
  TestNativeWatchdogSteps();
  TestNativeFenceIssuePlan();
  const auto oracle=[](uint32_t requested,uint32_t first,uint32_t issued,uint32_t completed) {
    if(requested==first)return true;
    if(completed<issued)return requested>completed && requested<=issued;
    if(completed>issued)return requested>completed || requested<=issued;
    return false;
  };
  const std::array<uint32_t,8> edge{0,1,2,0x7fffffff,0x80000000,0xfffffffd,0xfffffffe,0xffffffff};
  for(auto requested:edge)for(auto first:edge)for(auto issued:edge)for(auto completed:edge)
    Check(OriginalFencePending(requested,first,issued,completed)==oracle(requested,first,issued,completed));
  uint32_t rng=0x126578ab;
  const auto next=[&](){rng=rng*1664525u+1013904223u;return rng;};
  for(uint32_t i=0;i<1000000u;++i) {
    const auto a=next(),b=next(),c=next(),d=next();
    Check(OriginalFencePending(a,b,c,d)==oracle(a,b,c,d));
  }
  constexpr uint32_t device=0x10000,slot=0x20000,writeback=0x30000;
  const std::array<uint32_t,6> addresses{0x83100adc,slot,device+10908u,
      device+10896u,device+10908u,writeback};
  const std::array<uint32_t,6> values{slot,device,0xffffffffu,writeback,1u,0xfffffffeu};
  const auto trial=[&](uint32_t requested,size_t fail_at) {
    size_t reads=0;
    auto result=ReadOriginalFencePending(requested,
        [&](uint32_t address,std::byte* out,size_t size) noexcept {
          Check(reads<addresses.size() && address==addresses[reads] && size==4u);
          const auto value=values[reads++];
          if(reads==fail_at)return false;
          for(unsigned j=0;j<4u;++j)out[j]=std::byte((value>>(24u-8u*j))&255u);
          return true;
        });
    const size_t expected_reads=requested==values[2]?3u:6u;
    if(fail_at && fail_at<=expected_reads)Check(!result && reads==fail_at);
    else Check(result && *result==oracle(requested,values[2],values[4],values[5]) &&
               reads==expected_reads);
  };
  for(auto ticket:edge)for(size_t fail=0;fail<=6u;++fail)trial(ticket,fail);
  // Source issue reads 82885974/7C/84/90; verify the retained CPU stores
  // at 8288599C/A4 rather than guessing from a later guest ring cursor.
  constexpr std::array<uint32_t,4> issue_addr{device+10896u,device+14920u,device+48u,device+10908u};
  constexpr std::array<uint32_t,3> confirm_addr{device+13244u,device+13240u,device+10896u};
  uint64_t issue_checks=0;
  for(unsigned i=0;i<100000u;++i) {
    const auto segment=next(),cursor=next(),ticket=next();
    const std::array<uint32_t,4> values_issue{writeback,segment,cursor,ticket};
    for(size_t fail=0;fail<=4u;++fail) {
      size_t reads=0;
      const auto actual=ReadOriginalFenceIssueWords(device,[&](uint32_t address,std::byte* out,size_t size) noexcept {
        Check(reads<issue_addr.size() && address==issue_addr[reads] && size==4u);
        const auto value=values_issue[reads++];
        if(reads==fail)return false;
        for(unsigned j=0;j<4u;++j)out[j]=std::byte((value>>(24u-8u*j))&255u);
        return true;
      });
      if(fail)Check(!actual && reads==fail);
      else {
        Check(actual && actual->ticket==ticket && actual->writeback.address==writeback &&
              actual->writeback.segment==segment && actual->writeback.cursor==cursor && reads==4u);
        // Independent per-bit reference for PPC clrlwi + or.
        uint32_t expected=cursor;
        for(unsigned bit=0;bit<2u;++bit)if((segment>>bit)&1u)expected|=uint32_t(1u)<<bit;
        Check(actual->writeback.EncodedCursor()==expected);
      }
      ++issue_checks;
    }
    for(size_t mutation=0;mutation<=3u;++mutation)for(size_t fail=0;fail<=3u;++fail) {
      std::array<uint32_t,3> retained{segment,cursor,writeback};
      if(mutation)retained[mutation-1u]^=4u;
      size_t reads=0;
      const auto actual=ConfirmOriginalFenceIssueWords(device,{writeback,segment,cursor},
          [&](uint32_t address,std::byte* out,size_t size) noexcept {
            Check(reads<confirm_addr.size() && address==confirm_addr[reads] && size==4u);
            const auto value=retained[reads++];
            if(reads==fail)return false;
            for(unsigned j=0;j<4u;++j)out[j]=std::byte((value>>(24u-8u*j))&255u);
            return true;
          });
      const auto stop=mutation?mutation:3u;
      const auto expected_reads=fail && fail<stop?fail:stop;
      Check(actual==(!mutation && !fail) && reads==expected_reads);
      ++issue_checks;
    }
  }
  for(uint32_t invalid:{0u,1u,0xfffffffcu}) {
    size_t reads=0;
    Check(!ReadOriginalFenceIssueWords(device,[&](uint32_t address,std::byte* out,size_t size) noexcept {
      Check(!reads++ && address==device+10896u && size==4u);
      for(unsigned j=0;j<4u;++j)out[j]=std::byte((invalid>>(24u-8u*j))&255u);
      return true;
    }) && reads==1u);
  }
  Check(!ReadOriginalFenceIssueWords(0xffffd000u,[](uint32_t,std::byte*,size_t) noexcept {Check(false);return false;}));
  uint64_t issue_call_cases=0;
  for(unsigned i=0;i<100000u;++i) {
    const uint32_t cursor=next()&~3u;
    const OriginalFenceIssueWords words{next(),{writeback,next(),cursor}};
    const uint32_t packet=cursor+4u;
    const bool expected=cursor<=UINT32_MAX-44u;
    Check(OriginalFenceIssueCallMatches(0x828863acull,packet,words)==expected);
    Check(!OriginalFenceIssueCallMatches(0x828863a8ull,packet,words));
    Check(!OriginalFenceIssueCallMatches(0x1828863acull,packet,words));
    Check(!OriginalFenceIssueCallMatches(0x828863acull,packet+4u,words));
    Check(!OriginalFenceIssueCallMatches(0x828863acull,packet+1u,words));
    auto invalid=words;invalid.writeback.address=0u;
    Check(!OriginalFenceIssueCallMatches(0x828863acull,packet,invalid));
    issue_call_cases+=6u;
  }
  for(uint32_t cursor:{0u,4u,0xffffffd0u,0xffffffd4u,0xfffffffcu}) {
    const OriginalFenceIssueWords words{0,{writeback,0,cursor}};
    Check(OriginalFenceIssueCallMatches(0x828863acull,cursor+4u,words)==(cursor<=UINT32_MAX-44u));
    ++issue_call_cases;
  }
  std::cout<<issue_call_cases<<" exact original issue caller/cursor cases\n";
  uint64_t packet_cases=0;
  const auto packet_test=[&](uint32_t address,uint32_t segment,uint32_t cursor,uint32_t ticket) {
    constexpr uint32_t packet=0x60000u;
    const auto physical=[](uint32_t va){
      return ((va%0x20000000u)+(va>=0xe0000000u?4096u:0u))|2u;
    };
    const OriginalFenceIssueWords words{ticket,{address,segment,cursor}};
    const std::array<uint32_t,10> expected{0xc0003b00u,32767u,0xc0025800u,3u,
        physical(address+4u),cursor|(segment%4u),0xc0025800u,3u,physical(address),ticket};
    std::array<std::byte,40> payload{};
    for(size_t i=0;i<expected.size();++i)for(size_t j=0;j<4u;++j)
      payload[i*4u+j]=std::byte((expected[i]>>(8u*(3u-j)))&255u);
    const auto check=[&](uint32_t returned,bool readable,bool expected_valid) {
      size_t reads=0;
      const bool ok=ConfirmOriginalFenceIssuePacket(words,packet,returned,
          [&](uint32_t at,std::byte* out,size_t size) noexcept {
            Check(!reads++ && at==packet && size==payload.size());
            if(!readable)return false;
            for(size_t i=0;i<size;++i)out[i]=payload[i];
            return true;
          });
      Check(ok==expected_valid && reads==(returned==packet+40u?1u:0u));
      ++packet_cases;
    };
    check(packet+40u,true,true);
    check(packet+36u,true,false);
    check(packet+40u,false,false);
    for(size_t i=0;i<payload.size();++i)for(unsigned bit=0;bit<8u;++bit) {
      payload[i]^=std::byte(1u<<bit);check(packet+40u,true,false);
      payload[i]^=std::byte(1u<<bit);
    }
  };
  for(uint32_t address:{4u,0x1ffffffcu,0x20000000u,0xdffffffcu,0xe0000000u,0xfffffff8u})
    for(auto ticket:edge)packet_test(address,0xffffffffu,0x12345678u,ticket);
  for(unsigned i=0;i<1000u;++i) {
    auto address=next()&0xfffffffcu;
    if(!address || address==0xfffffffcu)address=4u;
    const auto segment=next(),cursor=next(),ticket=next();
    packet_test(address,segment,cursor,ticket);
  }
  const auto no_packet_read=[](uint32_t,std::byte*,size_t) noexcept {Check(false);return false;};
  Check(!ConfirmOriginalFenceIssuePacket({2u,{writeback,0,0}},0xffffffe0u,8u,no_packet_read));
  Check(!ConfirmOriginalFenceIssuePacket({2u,{writeback,0,0}},3u,43u,no_packet_read));
  Check(!ConfirmOriginalFenceIssuePacket({2u,{0xfffffffcu,0,0}},4u,44u,no_packet_read));
  std::cout<<packet_cases<<" original fence packet identity and mutation cases\n";
  std::cout<<issue_checks<<" source issue/writeback identity cases\n";
  uint64_t checked=0;
  // Model the four actual early return branches and the two calls
  // that must stay with the original owning service. Each memory read
  // is checked in order, including changing writeback pointers/counters.
  constexpr uint32_t second_writeback=0x50000u;
  const auto in_pending_interval=[](uint32_t ticket,uint32_t issued,uint32_t completed) {
    if(completed<issued)return completed<ticket && ticket<=issued;
    if(completed>issued)return ticket>completed || ticket<=issued;
    return false;
  };
  for(auto ticket:edge)for(auto issued:edge)for(auto completed:edge)
  for(auto current:edge)for(auto second_issued:edge)for(auto second_completed:edge)
  for(uint32_t mode:{0u,1u,0x80000000u}) {
    std::array<uint32_t,7> addr{device+10896u,device+10908u,writeback,
        device+10908u,device+10896u,device+10908u,second_writeback};
    std::array<uint32_t,7> val{writeback,issued,completed,current,
        second_writeback,second_issued,second_completed};
    size_t expected_reads=0;
    bool expected=true;
    if(ticket) {
      expected_reads=3;
      if(in_pending_interval(ticket,issued,completed)) {
        if(ticket==current) {
          expected_reads=5;addr[4]=device+13232u;val[4]=mode;
          expected=mode!=0u;
        } else {
          expected_reads=7;
          expected=!in_pending_interval(ticket,second_issued,second_completed);
        }
      }
    }
    // Every possible read failure in this path must refuse native return.
    for(size_t fail=0;fail<=expected_reads;++fail) {
      size_t reads=0;
      const auto result=ReadOriginalFenceWaitSatisfied(device,ticket,
          [&](uint32_t address,std::byte* out,size_t size) noexcept {
            Check(reads<expected_reads && address==addr[reads] && size==4u);
            const auto value=val[reads++];
            if(reads==fail)return false;
            for(unsigned j=0;j<4u;++j)out[j]=std::byte((value>>(24u-8u*j))&255u);
            return true;
          });
      if(fail)Check(!result && reads==fail);
      else Check(result && *result==expected && reads==expected_reads);
      ++checked;
    }
  }
  // Near 32-bit address boundary: initial state is readable but the
  // current-ticket mode field is outside the guest address space.
  {
    constexpr uint32_t high_device=0xffffd000u;
    const std::array<uint32_t,4> addr{high_device+10896u,high_device+10908u,
        writeback,high_device+10908u};
    const std::array<uint32_t,4> val{writeback,2u,0u,2u};
    size_t reads=0;
    const auto result=ReadOriginalFenceWaitSatisfied(high_device,2u,
        [&](uint32_t address,std::byte* out,size_t size) noexcept {
          Check(reads<addr.size() && address==addr[reads] && size==4u);
          const auto value=val[reads++];
          for(unsigned j=0;j<4u;++j)out[j]=std::byte((value>>(24u-8u*j))&255u);
          return true;
        });
    Check(!result && reads==4u);
    ++checked;
  }
  for(auto issued:edge)for(auto completed:edge)for(bool empty:{false,true})
  for(size_t fail=0;fail<=5u;++fail){
    const std::array<uint32_t,5> addr{device+14928u,device+48u,
        device+10896u,device+10908u,writeback};
    const std::array<uint32_t,5> val{0x40000u,empty?0x3fffcu:0x40000u,
        writeback,issued,completed};
    size_t reads=0;
    const auto result=ReadOriginalFenceOutstandingWithoutKick(device,
        [&](uint32_t address,std::byte* out,size_t size) noexcept {
          Check(reads<addr.size() && address==addr[reads] && size==4u);
          const auto value=val[reads++];
          if(reads==fail)return false;
          for(unsigned j=0;j<4u;++j)out[j]=std::byte((value>>(24u-8u*j))&255u);
          return true;
        });
    const size_t expected_reads=empty?5u:2u;
    if(fail && fail<=expected_reads)Check(!result && reads==fail);
    else if(!empty)Check(!result && reads==expected_reads);
    else {
      // Independent wrap-safe check: 0, 1, 2 outstanding are false.
      const bool expected=completed!=issued && completed!=uint32_t(issued-1u) &&
                          completed!=uint32_t(issued-2u);
      Check(result && *result==expected && reads==expected_reads);
    }
    ++checked;
  }
  uint64_t poll_cases=0;
  const auto test_poll=[&](uint32_t ticket,uint32_t first,uint32_t issued,uint32_t completed) {
    const std::array<uint32_t,6> addr{0x83100adcu,slot,device+10908u,
        device+10896u,device+10908u,writeback};
    const std::array<uint32_t,6> val{slot,device,first,writeback,issued,completed};
    const size_t expected_reads=!ticket?0u:(ticket==first?3u:6u);
    for(size_t fail=0;fail<=expected_reads;++fail){
      size_t reads=0;
      auto result=ReadOriginalFencePollWithoutKick(ticket,[&](uint32_t address,std::byte* out,size_t size) noexcept {
        Check(reads<expected_reads && address==addr[reads] && size==4u);
        const auto value=val[reads++];
        if(reads==fail)return false;
        for(unsigned j=0;j<4u;++j)out[j]=std::byte((value>>(24u-8u*j))&255u);
        return true;
      });
      if(fail)Check(!result && reads==fail);
      else if(!ticket)Check(result==false && !reads);
      else if(ticket==first)Check(!result && reads==3u);
      else Check(result && *result==in_pending_interval(ticket,issued,completed) && reads==6u);
      ++poll_cases;
    }
  };
  for(auto ticket:edge)for(auto first:edge)for(auto issued:edge)for(auto completed:edge)
    test_poll(ticket,first,issued,completed);
  for(unsigned i=0;i<100000u;++i){
    const auto ticket=next(),first=next(),issued=next(),completed=next();
    test_poll(ticket,first,issued,completed);
    if(i%16u==0u)test_poll(ticket,ticket,issued,completed);
  }
  uint64_t global_wait_cases=0;
  const auto test_global_wait=[&](uint32_t ticket,uint32_t issued,uint32_t completed) {
    const std::array<uint32_t,5> addr{0x83100adcu,slot,device+10896u,device+10908u,writeback};
    const std::array<uint32_t,5> val{slot,device,writeback,issued,completed};
    for(size_t fail=0;fail<=addr.size();++fail) {
      size_t reads=0;
      const auto result=ReadOriginalGlobalFenceWaitSatisfied(ticket,[&](uint32_t address,std::byte* out,size_t size) noexcept {
        Check(reads<addr.size() && address==addr[reads] && size==4u);
        const auto value=val[reads++];
        if(reads==fail)return false;
        for(unsigned j=0;j<4u;++j)out[j]=std::byte((value>>(24u-8u*j))&255u);
        return true;
      });
      if(fail)Check(!result && reads==fail);
      else Check(result && *result==!in_pending_interval(ticket,issued,completed) && reads==addr.size());
      ++global_wait_cases;
    }
  };
  for(auto ticket:edge)for(auto issued:edge)for(auto completed:edge)test_global_wait(ticket,issued,completed);
  for(unsigned i=0;i<100000u;++i) {
    const auto ticket=next(),issued=next(),completed=next();
    test_global_wait(ticket,issued,completed);
    if(i%16u==0u)test_global_wait(0u,issued,completed);
  }
  uint64_t watchdog_cases=0;
  // Fixture models actual ordered loads and the original three writes,
  // with distinct TLS pointers for time and thread ID. A path that would
  // write anything or call recovery must be rejected by the read-only leaf.
  constexpr uint32_t watchdog=0x40000u,tls=0x50000u,clock_thread=0x60000u,id_thread=0x70000u;
  for(bool disabled:{false,true})for(bool changed:{false,true})
  for(bool same_thread:{false,true})for(bool reset:{false,true})
  for(uint32_t elapsed:{0u,1u,4999u,5000u,5001u,UINT32_MAX})for(auto now:edge) {
    const std::array<uint32_t,12> addresses_watch{watchdog,device+10941u,tls+256u,
        device+10896u,watchdog+8u,clock_thread+88u,writeback,tls+256u,
        id_thread+332u,device+10888u,same_thread?device+11004u:watchdog+12u,watchdog+12u};
    const std::array<uint32_t,12> values_watch{device,disabled?2u:0u,clock_thread,
        writeback,5u,now,changed?6u:5u,id_thread,7u,same_thread?7u:8u,
        same_thread?uint32_t(reset):uint32_t(now-elapsed),uint32_t(now-elapsed)};
    const size_t n=disabled?2u:changed?7u:same_thread?(reset?11u:12u):11u;
    const std::optional<bool> expected=disabled?std::optional<bool>(false):
        changed||(same_thread&&reset)||elapsed>=5000u?std::nullopt:std::optional<bool>(true);
    for(size_t fail=0;fail<=n;++fail) {
      size_t reads=0;
      const auto result=ReadOriginalGpuWatchdogNoMutation(watchdog,tls,
          [&](uint32_t address,std::byte* out,size_t size) noexcept {
            Check(reads<n && address==addresses_watch[reads] && size==(reads==1u?1u:4u));
            const auto v=values_watch[reads++];
            if(reads==fail)return false;
            for(size_t j=0;j<size;++j)out[j]=std::byte((v>>(8u*(size-1u-j)))&255u);
            return true;
          });
      if(fail)Check(!result && reads==fail);
      else Check(result==expected && reads==n);
      ++watchdog_cases;
    }
  }
  std::cout<<watchdog_cases<<" read-only watchdog and timeout cases\n";
  std::cout<<global_wait_cases<<" global watchdog-free wait cases\n";
  std::cout<<poll_cases<<" native no-Kick poll read-order and result cases\n";
  std::cout<<"1004096 native fence comparisons; 56 source read-order/failure cases; "
           <<checked<<" native wait/no-kick cases\n";
}
