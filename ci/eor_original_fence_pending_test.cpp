#include "../native_port/src/eor_original_fence_pending.h"
#include <cstdlib>
#include <iostream>
using namespace hulk::eor::xdk;
static void Check(bool v){if(!v)std::abort();}
int main(){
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
  uint64_t checked=0;
  for(auto ticket:edge)for(auto issued:edge)for(auto completed:edge)
  for(size_t fail=0;fail<=3u;++fail){
    const std::array<uint32_t,3> addr{device+10896u,device+10908u,writeback};
    const std::array<uint32_t,3> val{writeback,issued,completed};
    size_t reads=0;
    const auto result=ReadOriginalFenceWaitSatisfied(device,ticket,
        [&](uint32_t address,std::byte* out,size_t size) noexcept {
          Check(reads<addr.size() && address==addr[reads] && size==4u);
          const auto value=val[reads++];
          if(reads==fail)return false;
          for(unsigned j=0;j<4u;++j)out[j]=std::byte((value>>(24u-8u*j))&255u);
          return true;
        });
    if(!ticket)Check(result && *result && !reads);
    else if(fail)Check(!result && reads==fail);
    else Check(result && *result==!oracle(ticket,ticket^1u,issued,completed) && reads==3u);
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
  std::cout<<"1004096 native fence comparisons; 56 source read-order/failure cases; "
           <<checked<<" native wait/no-kick cases\n";
}
