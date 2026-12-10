#include "../native_port/src/eor_native_segment_completion.h"
#include "../native_port/src/eor_native_prefix_queue.h"
#include "../native_port/src/eor_native_guest_signal_service.h"
#include <cstdlib>
#include <algorithm>
#include <array>
#include <deque>
#include <iostream>
#include <vector>
#include <thread>
using namespace hulk::eor::gpu;
static void Check(bool v){if(!v)std::abort();}
static void TestNativeGuestEventFlag(){
  uint64_t cases=0;
  for(uint32_t low=0;low<64u;++low)for(uint32_t high=0;high<1024u;++high)
    for(uint32_t count:{0u,1u,2u,3u,16384u,0xffffffffu}){
      const uint32_t word=((high*0x9e3779b9u)&~0x3fu)|low;
      unsigned phase=0;
      const bool accepted=ImportNativeGuestEventFlag(count,[&](){Check(phase==0);++phase;return word;},
          [&](uint32_t bits){Check(phase==1 && bits==low);++phase;});
      Check(accepted==(count==1u) && phase==(accepted?2u:0u));
      ++cases;
    }
  std::cout<<cases<<" native event flag import cases passed\n";
}
static void TestNativeGuestDirectConstants(){
  uint64_t cases=0;
  for(uint32_t index=0;index<65536u;++index)for(uint32_t high:{0u,0x10000u,0x12340000u,0xffff0000u})
    for(uint32_t count:{0u,1u,2u,3u,63u,256u,16384u}){
      unsigned phase=0;
      const bool ok=ImportNativeGuestDirectConstants(count,[&](){Check(phase==0);++phase;return high|index;},
          [&](uint32_t first,uint32_t words){Check(phase==1);++phase;Check(first==index && words==count-1u);});
      Check(ok==(count!=0u));Check(phase==(count?2u:0u));++cases;
    }
  std::cout<<cases<<" direct constant packet cases passed\n";
}
static void TestNativeGuestConstantImport(){
  constexpr std::array<uint32_t,5> base{0x4000,0x4800,0x4900,0x4908,0x2000};
  uint64_t mapping=0,loads=0;
  for(uint32_t type=0;type<256;++type)
    for(uint32_t index=0;index<2048;++index)
      for(uint32_t ignored:{0u,0xff00f800u}){
        auto got=NativeGuestConstantRegister((type<<16u)|index|ignored);
        Check(bool(got)==(type<base.size()));
        if(got)Check(*got==base[type]+index);
        ++mapping;
      }
  for(uint32_t alias=0;alias<8;++alias)
    for(uint32_t type=0;type<8;++type)
      for(uint32_t remaining=1;remaining<=16384;++remaining) {
        const uint32_t address=(alias<<29u)|(0x20000000u-remaining);
        for(uint32_t words:{0u,1u,(remaining/4u)&4095u,(remaining/4u+1u)&4095u,4095u}) {
          auto got=DecodeNativeGuestConstantLoad(address,(type<<16u)|0x7ffu,words|0xdeadf000u);
          const bool valid=type<5u && uint64_t(words)*4u<=remaining;
          Check(bool(got)==valid);
          if(got)Check(got->address==(address&0x3fffffffu) &&
              got->first_register==base[type]+2047u && got->words==words);
          ++loads;
        }
      }
  std::cout<<mapping<<" typed constant mappings and "<<loads<<" physical span checks passed\n";
}
static void TestNativeGuestDrawImport(){
  uint64_t cases=0;
  for(uint32_t source=0;source<4;++source)
    for(uint32_t count=0;count<64;++count)
      for(uint32_t seed=0;seed<1024;++seed) {
        const std::array<uint32_t,2> words{seed*0x9e3779b9u,~(seed*0x85ebca6bu)};
        uint32_t remaining=count,reads=0;
        std::vector<uint32_t> order;
        const bool accepted=ImportNativeGuestDrawRegisters(source,remaining,[&](){
          Check(reads<2u);order.push_back(0u);return words[reads++];
        },[&](uint32_t v){Check(v==words[0]);order.push_back(1u);},
          [&](uint32_t v){Check(v==words[1]);order.push_back(2u);});
        const uint32_t consumed=source==0u?std::min(count,2u):0u;
        Check(accepted==(source==1u || source==2u || (source==0u && count>=2u)));
        Check(reads==consumed && remaining==count-consumed);
        Check(order.size()==consumed*2u);
        for(uint32_t i=0;i<consumed;++i)Check(order[i*2u]==0u && order[i*2u+1u]==i+1u);
        ++cases;
      }
  std::cout<<cases<<" provider-free draw register import cases passed\n";
}
static void TestNativeShaderPointer(){
  using hulk::eor::gpu::DecodeNativeGuestShaderPointer;
  uint64_t cases=0;
  for(uint32_t alias=0;alias<8;++alias)
    for(uint32_t stage=0;stage<4;++stage)
      for(uint32_t start:{0u,1u,65535u})
        for(uint32_t remaining=1;remaining<=2048;++remaining)
          for(uint32_t words:{0u,1u,remaining-1u,remaining,remaining+1u,65535u}) {
            const uint32_t address=(alias<<29u)|(0x20000000u-remaining*4u);
            const auto p=DecodeNativeGuestShaderPointer(address|stage,(start<<16u)|words);
            const bool valid=stage<2u && start==0u && words<=remaining;
            Check(bool(p)==valid);
            if(p)Check(p->stage==stage && p->address==address && p->words==words);
            ++cases;
          }
  for(uint32_t alias=0;alias<8;++alias)for(uint32_t stage=0;stage<2;++stage){
    const auto p=DecodeNativeGuestShaderPointer((alias<<29u)|stage,65535u);
    Check(p && p->address==(alias<<29u) && p->words==65535u);
    ++cases;
  }
  std::cout<<cases<<" native shader pointer boundary cases passed\n";
}
static void TestNativeImmediateWords(){
  uint64_t cases=0;
  for(size_t words=1;words<=32;++words) {
    std::vector<uint32_t> storage(words+1);
    auto* raw=reinterpret_cast<uint8_t*>(storage.data());
    for(size_t i=0;i<storage.size()*4u;++i)raw[i]=uint8_t(i*37u+19u);
    for(size_t skew:{0u,1u})for(size_t at=0;at<words;++at)
      for(size_t available=0;available<=words;++available)
        for(size_t n=0;n<=words+1u;++n) {
          const auto* ring=raw+skew;
          unsigned calls=0;
          const bool ok=VisitNativeGuestImmediateWords(ring,words*4u,at*4u,available*4u,uint32_t(n),
              [&](const uint32_t* p,uint32_t count){
                ++calls;Check(count==n);
                if(!n){Check(!p);return;}
                const auto* data=reinterpret_cast<const uint8_t*>(p);
                for(size_t byte=0;byte<n*4u;++byte)Check(data[byte]==ring[(at*4u+byte)%(words*4u)]);
                if(!skew && at+n<=words)Check(data==ring+at*4u);
              });
          Check(ok==(n<=available));Check(calls==unsigned(ok));++cases;
        }
  }
  std::array<uint32_t,4> storage{};
  const auto* p=reinterpret_cast<const uint8_t*>(storage.data());
  const auto reject=[](const uint32_t*,uint32_t){std::abort();};
  Check(!VisitNativeGuestImmediateWords(nullptr,16,0,8,2,reject));
  Check(!VisitNativeGuestImmediateWords(p,0,0,0,0,reject));
  Check(!VisitNativeGuestImmediateWords(p,15,0,8,2,reject));
  Check(!VisitNativeGuestImmediateWords(p,16,16,8,2,reject));
  Check(!VisitNativeGuestImmediateWords(p,16,1,8,2,reject));
  Check(!VisitNativeGuestImmediateWords(p,16,0,20,2,reject));
  Check(!VisitNativeGuestImmediateWords(p,16,0,7,1,reject));
  Check(!VisitNativeGuestImmediateWords(p,16,0,16,UINT32_MAX,reject));
  std::cout<<cases+8u<<" native immediate shader ring range cases passed\n";
}
static void TestNativeWaitSchedulingAndQuery(){
  uint64_t cases=0;
  for(uint32_t interval:{0u,1u,255u,256u,257u,UINT32_MAX})
    for(unsigned match=0;match<20u;++match)for(unsigned stop=1;stop<=21u;++stop){
      unsigned polls=0,waits=0;std::vector<unsigned> order;
      const auto result=RunNativeGuestWait(interval,[&]{order.push_back(1);return polls++==match;},
          [&]{order.push_back(2);++waits;},[&]{order.push_back(3);++waits;},
          [&]{order.push_back(4);return waits<stop;});
      Check(result==(match<stop));Check(waits==(match<stop?match:stop));
      Check(polls==waits+unsigned(result));
      for(unsigned i=0;i<waits;++i){Check(order[i*3]==1u);Check(order[i*3+1]==(interval>=256u?2u:3u));Check(order[i*3+2]==4u);}
      Check(order.size()==size_t(waits*3u+unsigned(result)));
      if(result)Check(order.back()==1u);
      ++cases;
    }
  struct Counts {uint32_t Total_A,Total_B,ZFail_A,ZFail_B,ZPass_A,ZPass_B,StencilFail_A,StencilFail_B;};
  static_assert(sizeof(Counts)==32u);
  constexpr uint32_t marker=0xedfeffffu;
  for(unsigned mask=0;mask<16u;++mask)for(bool resolver_ok:{false,true})
    for(uint64_t value:std::array<uint64_t,7>{0,1,65535,0x7fffffff,0xffffffff,0x100000000ull,UINT64_MAX}){
      Counts c{9,10,mask&1u?marker:11u,mask&2u?marker:12u,
          mask&4u?marker:13u,mask&8u?marker:14u,15,16};
      const auto before=c;unsigned calls=0;
      auto resolve=[&](uint32_t address,uint64_t* result){++calls;Check(address==0x1234u);Check(std::memcmp(&c,&before,sizeof(c))==0);*result=value;return resolver_ok;};
      Check(TryDeliverNativeGuestOcclusion(&c,0x1234u,resolve)==bool(mask&&resolver_ok));
      Check(calls==unsigned(mask!=0));
      if(mask&&resolver_ok){const auto expected=value>UINT32_MAX?UINT32_MAX:uint32_t(value);
        Check(c.Total_A==expected && c.ZPass_A==expected && !c.Total_B && !c.ZFail_A && !c.ZFail_B && !c.ZPass_B && !c.StencilFail_A && !c.StencilFail_B);
        Check(!TryDeliverNativeGuestOcclusion(static_cast<Counts*>(nullptr),0x1234u,resolve));
        Check(calls==1u);
      }else Check(std::memcmp(&c,&before,sizeof(c))==0);
      ++cases;
    }
  std::cout<<cases<<" native guest wait scheduling and query delivery cases passed\n";
}
static void TestNativeGuestSignalDelivery(){
  uint32_t rng=0xb47f92e1u;
  uint64_t cases=0;
  const auto next=[&](){rng=rng*1664525u+1013904223u;return rng;};
  // Independent byte-index permutations; verify the actual stored host
  // word, not just the numerical value before the byte-order conversion.
  constexpr unsigned permutation[4][4]={{0,1,2,3},{1,0,3,2},{3,2,1,0},{2,3,0,1}};
  for(unsigned i=0;i<100000u;++i)for(uint32_t endian=0;endian<4u;++endian)
  for(bool counter:{false,true}) {
    const uint32_t initiator=(next()&0x7fffffffu)|(counter?0x80000000u:0u);
    const uint32_t address=(next()&~3u)|endian;
    const uint32_t value=next(),initial_counter=next();
    uint32_t live_counter=initial_counter;
    unsigned stage=0;
    uint32_t expected=0;
    // WriteRegister is observable before the counter sample.
    const uint32_t source=counter?initial_counter+1u:value;
    for(unsigned b=0;b<4u;++b)
      expected|=((source>>(permutation[endian][b]*8u))&0xffu)<<(b*8u);
    DeliverNativeGuestCompletionWord({initiator,address,value},[&](uint32_t bits){
      Check(stage++==0u && bits==(initiator&63u));++live_counter;
    },[&](){Check(counter && stage++==1u);return live_counter;},
    [&](uint32_t at,uint32_t word){
      Check(stage++==(counter?2u:1u) && at==(address&~3u) && word==expected);
    });
    Check(stage==(counter?3u:2u));++cases;
  }
  // The original 82885958 sends cursor first, ticket last, with 8-in-32.
  std::array<uint32_t,2> words{};
  unsigned register_writes=0;
  auto write_register=[&](uint32_t bits){Check(bits==3u);++register_writes;};
  const auto no_counter=[](){Check(false);return 0u;};
  auto store=[&](uint32_t at,uint32_t word){
    Check(at==0x10000u || at==0x10004u);
    words[(at-0x10000u)/4u]=word;
    if(at==0x10000u)Check(words[1]==0x44332211u);
  };
  DeliverNativeGuestCompletionWord({3u,0x10006u,0x11223344u},write_register,no_counter,store);
  Check(words[0]==0u && words[1]==0x44332211u);
  DeliverNativeGuestCompletionWord({3u,0x10002u,0x12345678u},write_register,no_counter,store);
  Check(words[0]==0x78563412u && register_writes==2u);
  // Ascending original CPU callback order; all high bits are ignored.
  for(uint32_t low=0;low<64u;++low)for(unsigned i=0;i<1000u;++i) {
    const uint32_t mask=(next()&~63u)|low;
    uint32_t seen=0,last=0;bool first=true;
    DeliverNativeGuestInterruptMask(mask,[&](uint32_t source,uint32_t cpu){
      Check(source==1u && cpu<6u && (first || cpu>last));
      Check(!(seen&(1u<<cpu)));seen|=1u<<cpu;last=cpu;first=false;
    });
    Check(seen==low);++cases;
  }
  std::cout<<cases<<" typed native writeback and IRQ delivery cases passed\n";
}
static void TestNativeGuestMemoryDelivery(){
  uint32_t rng=0x9516d483u;
  const auto next=[&](){rng=rng*1664525u+1013904223u;return rng;};
  constexpr unsigned permutation[4][4]={{0,1,2,3},{1,0,3,2},{3,2,1,0},{2,3,0,1}};
  const auto swap=[&](uint32_t v,uint32_t mode){
    uint32_t result=0;
    for(unsigned b=0;b<4u;++b)result|=((v>>(permutation[mode&3u][b]*8u))&0xffu)<<(b*8u);
    return result;
  };
  uint64_t cases=0;
  for(unsigned i=0;i<10000u;++i)for(uint32_t mode=0;mode<4u;++mode){
    const uint32_t address=(i%2u?0xfffffffcu:(next()&~3u))|mode;
    const uint32_t reg=next(),value=next();
    unsigned stage=0;
    DeliverNativeGuestRegisterWord(reg,address,[&](uint32_t r){Check(stage++==0u && r==reg);return value;},
        [&](uint32_t at,uint32_t word){Check(stage++==1u && at==(address&~3u) && word==swap(value,mode));});
    Check(stage==2u);++cases;
    StoreNativeGuestBigEndianWord(address,value,[&](uint32_t at,uint32_t word){Check(at==address && word==swap(value,2u));});++cases;
    const std::array<uint32_t,5> words{next(),next(),next(),next(),next()};
    const unsigned count=i%6u;
    stage=0;
    DeliverNativeGuestMemoryWords(address,count,[&](){Check(stage%2u==0u && stage/2u<count);return words[stage++/2u];},
        [&](uint32_t at,uint32_t word){const auto j=stage/2u;Check(stage++%2u==1u && j<count && at==uint32_t((address&~3u)+j*4u) && word==swap(words[j],mode));});
    Check(stage==2u*count);++cases;
    for(uint32_t cond=0;cond<8u;++cond)for(bool mem_poll:{false,true})for(bool mem_write:{false,true}){
      const uint32_t control=(next()&~0x117u)|cond|(mem_poll?0x10u:0u)|(mem_write?0x100u:0u);
      const uint32_t dest=next(),raw=next(),mask=next();
      const uint32_t v=mem_poll?swap(raw,mode):raw;
      const uint32_t masked=v&mask;
      const uint32_t ref=i%3u==0u?masked:(i%3u==1u?0u:next());
      const int relation=masked==ref?0:(masked<ref?-1:1);
      // Separate truth table indexed by relation, not a transcription of switch.
      constexpr bool matches[8][3]={{false,false,false},{true,false,false},{true,true,false},{false,true,false},{true,false,true},{false,true,true},{false,false,true},{true,true,true}};
      const bool expected=matches[cond][relation+1];
      stage=0;
      DeliverNativeGuestConditionalWord({control,address,ref,mask,dest,value},
          [&](uint32_t r){Check(!mem_poll && stage++==0u && r==address);return raw;},
          [&](uint32_t at){Check(mem_poll && stage++==0u && at==(address&~3u));return raw;},
          [&](uint32_t r,uint32_t word){Check(expected && !mem_write && stage++==1u && r==dest && word==value);},
          [&](uint32_t at,uint32_t word){Check(expected && mem_write && stage++==1u && at==(dest&~3u) && word==swap(value,dest));});
      Check(stage==(expected?2u:1u));++cases;
    }
  }
  std::cout<<cases<<" native memory delivery and conditional-write cases passed\n";
}
static void TestNativeGuestPacketAddress(){
  constexpr uintptr_t base=0x40000000u;
  uint64_t trials=0;
  for(size_t cap=16;cap<=1024;cap+=4){
    for(size_t header=0;header<cap;header+=4){
      const auto after=(header+16u)%cap;
      const auto first=NativeGuestExecutedPacketAddress(base,base,cap,after);
      const auto last=NativeGuestExecutedPacketAddress(base,base+0x20000000u-cap,cap,after);
      Check(first && *first==header);
      Check(last && *last==0x20000000u-cap+header);
      ++trials;
    }
    Check(!NativeGuestExecutedPacketAddress(base,base-4u,cap,0));
    Check(!NativeGuestExecutedPacketAddress(base,base+0x20000000u-cap+4u,cap,0));
    Check(!NativeGuestExecutedPacketAddress(base,base+1u,cap,0));
    Check(!NativeGuestExecutedPacketAddress(base,base,cap,cap));
    Check(!NativeGuestExecutedPacketAddress(base,base,cap,1));
  }
  Check(!NativeGuestExecutedPacketAddress(0,0,16,0));
  Check(!NativeGuestExecutedPacketAddress(base,base,12,0));
  Check(!NativeGuestExecutedPacketAddress(base,base,17,0));
  Check(!NativeGuestExecutedPacketAddress(base,base,0x20000004u,0));
  Check(!NativeGuestExecutedPacketAddress(base,UINTPTR_MAX,16,0));
  constexpr uintptr_t arena=0x20000000u;
  constexpr uintptr_t top=UINTPTR_MAX-(arena-1u);
  Check(!NativeGuestExecutedPacketAddress(top+4u,top+4u,16,0));
  Check(!NativeGuestExecutedPacketAddress(base+1u,base+1u,16,0));
  for(uintptr_t origin:{base,top,top-4u}) {
    for(size_t cap=16;cap<=1024;cap+=4) {
      for(size_t header=0;header<cap;header+=4) {
        const size_t after=(header+16u)%cap;
        for(uintptr_t start:{uintptr_t(0),arena-cap}) {
          const auto got=NativeGuestExecutedPacketAddress(origin,origin+start,cap,after);
          Check(got && *got==start+header);++trials;
        }
      }
    }
  }
  for(uintptr_t d=0;d<=4096;d+=4) {
    const auto origin=top+d;
    const auto got=NativeGuestExecutedPacketAddress(origin,origin,16,0);
    Check(bool(got)==(d==0));++trials;
  }
  std::cout<<trials<<" wrapped physical packet positions passed\n";
}
static void TestAbandonedSourceCheckpoints(){
  struct Device {};struct Context {};
  using G=NativeSegmentSyncGeneration<Device,Context,int>;
  Device d,d2;Context c,c2;
  uint64_t trials=0;
  for(unsigned i=0;i<10000u;++i)for(bool observed:{false,true})for(bool drop:{false,true}){
    OriginalSegmentAuthority auth;G g(&d,&c,&auth);
    const NativeSegmentBoundary mark{4,0xfffffffeu+i*2u,1,OriginalFenceWritebackIdentity{0x10000u,1,0x2000u}};
    Check(g.BeginSignal());Check(g.completion.RecordSubmittedBatch(1,std::span(&mark,1),1));g.MarkFlushed();
    if(observed)Check(g.Observe(1));
    g.AbandonSourceCheckpoints(drop?1u+i%256u:0u);
    Check(auth.Valid()!=drop);Check(g.HasSourceAuthority()!=drop);Check(!g.failed);
    Check(g.completion.LastSubmitted()==1u && g.completion.LastCompleted()==(observed?1u:0u));
    G next(&d2,&c2,&auth);Check(next.HasSourceAuthority()!=drop);
    if(drop){Check(!g.Completed(1,4,mark.ticket));Check(!g.CompletedWriteback(1,4,mark.ticket));Check(!g.Observe(1));Check(!g.BeginSignal());Check(!g.TryCommitWriteback(1,mark,[](const NativeSegmentBoundary&) noexcept{return true;}));}
    else{Check(g.Observe(1));Check(g.CompletedWriteback(1,4,mark.ticket)==mark);Check(g.TryCommitWriteback(1,mark,[](const NativeSegmentBoundary&) noexcept{return true;}));}
    ++trials;
  }
  std::cout<<trials<<" abandoned checkpoint scenarios passed\n";
}
static void TestNativeGuestWaitPoll(){
  uint64_t trials=0;
  constexpr uint32_t reg=0x1234u;
  uint32_t rng=0x4783412u;
  const auto next=[&](){rng=rng*1664525u+1013904223u;return rng;};
  constexpr unsigned perm[4][4]={{0,1,2,3},{1,0,3,2},{3,2,1,0},{2,3,0,1}};
  constexpr bool table[8][3]={{false,false,false},{true,false,false},{true,true,false},{false,true,false},{true,false,true},{false,true,true},{false,false,true},{true,true,true}};
  for(unsigned i=0;i<10000u;++i)for(uint32_t cond=0;cond<8u;++cond)for(uint32_t kind=0;kind<6u;++kind){
    const bool mem=kind>=2u,coherent=kind==1u;
    const uint32_t poll=mem?(0xfffffffcu|(kind-2u)):(coherent?reg:reg+1u);
    const uint32_t raw=next(),after=next(),mask=next();
    uint32_t v=coherent?after:raw;
    if(mem){v=0;for(unsigned b=0;b<4u;++b)v|=((raw>>(8u*perm[kind-2u][b]))&255u)<<(8u*b);}
    const uint32_t masked=v&mask;
    const uint32_t ref=i%3u==0u?masked:(i%3u==1u?0u:next());
    const int relation=masked==ref?0:(masked<ref?-1:1);
    const uint32_t control=(next()&~0x17u)|cond|(mem?0x10u:0u);
    unsigned stage=0;
    const bool result=PollNativeGuestWait(control,poll,ref,mask,reg,
      [&](uint32_t addr){Check(!mem && addr==poll && (stage==0u || (coherent && stage==2u)));return stage++==0u?raw:after;},
      [&](uint32_t addr){Check(mem && addr==(poll&~3u) && stage++==0u);return raw;},
      [&](){Check(coherent && stage++==1u);});
    Check(stage==(coherent?3u:1u));Check(result==table[cond][relation+1]);++trials;
  }
  std::cout<<trials<<" native WAIT_REG_MEM poll cases passed\n";
}
static void TestOriginalIssueGuard(){
  uint64_t cases=0;
  struct Device {};struct Context {};
  using G=NativeSegmentSyncGeneration<Device,Context,int>;
  Device d;Context c;
  for(unsigned i=0;i<10000u;++i)for(bool recognized:{false,true})for(bool recorded:{false,true})for(bool unwind:{false,true}){
    OriginalSegmentAuthority auth;
    G g(&d,&c,&auth);
    const NativeSegmentBoundary mark{4,2u+i*2u,1,OriginalFenceWritebackIdentity{0x10000u,1,0x2000u}};
    Check(g.BeginSignal());Check(g.completion.RecordSubmittedBatch(1,std::span(&mark,1),1));g.MarkFlushed();Check(g.Observe(1));
    try {
      OriginalSegmentIssueGuard guard(auth,recognized);
      if(recorded)guard.Recorded();
      if(unwind)throw 1;
    } catch(int) {}
    const bool lost=recognized && !recorded;
    Check(auth.Valid()!=lost);Check(g.HasSourceAuthority()!=lost);Check(!g.failed);
    Check(g.completion.LastCompleted()==1u);
    Check(g.CompletedWriteback(1,4,mark.ticket).has_value()!=lost);
    Check(g.TryCommitWriteback(1,mark,[](const NativeSegmentBoundary&) noexcept{return true;})!=lost);
    ++cases;
  }
  std::cout<<cases<<" original issue guard cases passed\n";
}
static void TestNativeGuestRegisterRmw(){
  uint64_t count=0;uint32_t rng=1234567;auto next=[&](){rng=rng*1664525u+1013904223u;return rng;};
  for(unsigned i=0;i<100000;++i)for(uint32_t mode=0;mode<4;++mode){
    const auto dest=next()&0x1fffu;const uint32_t flags=mode<<30;
    const uint32_t control=flags|(next()&0x3fffe000u)|dest;
    const uint32_t a=i%3?next():dest,b=i%5?next():dest;
    const std::array<uint32_t,3> values{next(),next(),next()};
    std::array<uint32_t,3> registers{dest,0,0};unsigned reads=1;
    if(mode&2)registers[reads++]=a&0x1fffu;
    if(mode&1)registers[reads++]=b&0x1fffu;
    unsigned n=0;uint32_t expected=values[0];unsigned at=1;
    expected&=(mode&2)?values[at++]:a;expected|=(mode&1)?values[at++]:b;
    DeliverNativeGuestRegisterRmw(control,a,b,[&](uint32_t reg){Check(n<reads && reg==registers[n]);return values[n++];},
        [&](uint32_t reg,uint32_t value){Check(n++==reads && reg==dest && value==expected);});
    Check(n==reads+1);++count;
  }
  std::cout<<count<<" RMW cases passed\n";
}
static void TestOriginalSourceScopeEpoch(){
  NativeSourceScopeEpoch scope;
  const auto initial=scope.Read();
  Check(initial.CanPublish(0) && !initial.CanPublish(1));
  Check(scope.Enter(true)); // standalone original Kick
  const auto kick=scope.Read();
  Check(kick.CanPublish(1) && !kick.CanPublish(0));
  Check(!scope.Matches(initial,1) && scope.Matches(kick,1));
  Check(scope.Enter(true)); // nested NewSegment
  Check(scope.Read().CanPublish(2) && !scope.Read().CanPublish(1));
  Check(scope.Leave(true));
  Check(!scope.Matches(kick,1)); // same depth is NOT same issue epoch
  Check(scope.Enter(false)); // any unfinished source Draw blocks admission
  Check(!scope.Read().CanPublish(1));
  Check(scope.Leave(false));
  const auto before_foreign=scope.Read();
  std::atomic<unsigned> phase{0};
  std::thread foreign([&](){
    Check(!scope.Read().CanPublish(0));
    Check(scope.Enter(true));
    phase.store(1,std::memory_order_release);
    while(phase.load(std::memory_order_acquire)!=2u)std::this_thread::yield();
    Check(scope.Leave(true));
    Check(scope.Enter(false));
    phase.store(3,std::memory_order_release);
    while(phase.load(std::memory_order_acquire)!=4u)std::this_thread::yield();
    Check(scope.Leave(false));
  });
  while(phase.load(std::memory_order_acquire)!=1u)std::this_thread::yield();
  Check(!scope.Read().CanPublish(1)); // a second producer is in Kick
  phase.store(2,std::memory_order_release);
  while(phase.load(std::memory_order_acquire)!=3u)std::this_thread::yield();
  Check(!scope.Read().CanPublish(1)); // foreign incomplete Draw
  phase.store(4,std::memory_order_release);
  foreign.join();
  Check(scope.Read().CanPublish(1) && !scope.Matches(before_foreign,1));
  Check(scope.Leave(true) && scope.Read().CanPublish(0));
  Check(!scope.Matches(initial,0));
  // Reference counts for independently nested source calls across two
  // logical producers, without relying on either producer's local depth.
  uint32_t rng=0x93f761b2u,graphics=0,segments[2]{};
  for(unsigned i=0;i<400000u;++i) {
    rng=rng*1664525u+1013904223u;
    const auto before=scope.Read();
    const unsigned owner=(rng>>16u)&1u;
    const bool segment=(rng&0x100u)!=0u;
    auto& depth=segment?segments[owner]:graphics;
    const bool enter=!depth || (depth<31u && (rng&0x800u));
    Check(enter?scope.Enter(segment):scope.Leave(segment));
    if(enter)++depth;else --depth;
    const auto stamp=scope.Read();
    Check(stamp!=before);
    for(unsigned t=0;t<2u;++t) {
      const bool allowed=!graphics && !segments[t^1u];
      Check(stamp.CanPublish(segments[t])==allowed);
      Check(scope.Matches(stamp,segments[t])==allowed);
      Check(!scope.Matches(before,segments[t]));
    }
  }
  while(graphics){Check(scope.Leave(false));--graphics;}
  for(auto& count:segments)while(count){Check(scope.Leave(true));--count;}
  Check(scope.Read().CanPublish(0));
  NativeSourceScopeEpoch overflow;
  for(uint32_t i=0;i<NativeSourceScopeEpoch::MaxDepth;++i)Check(overflow.Enter(true));
  Check(!overflow.Enter(true) && !overflow.Read().CanPublish(NativeSourceScopeEpoch::MaxDepth));
  Check(!overflow.Leave(true));
  NativeSourceScopeEpoch underflow;
  Check(!underflow.Leave(false) && !underflow.Read().CanPublish(0) && !underflow.Enter(false));
  std::cout<<"400000 source scope transitions, nested Kick, foreign producer and epoch invalidation passed\n";
}
static void TestSegmentGenerationLifetime(){
  struct Device {};struct Context {};
  using Generation=NativeSegmentSyncGeneration<Device,Context,std::shared_ptr<uint64_t>>;
  Device device,other_device;Context context,other_context;
  std::shared_ptr<Generation> persistent;
  const NativeSegmentBoundary first{4,0xfffffffeu,3,OriginalFenceWritebackIdentity{0x10000u,1u,0x2000u}};
  const NativeSegmentBoundary second{4,0,7,OriginalFenceWritebackIdentity{0x10000u,2u,0x3000u}};
  auto a=AcquireNativeSegmentSyncGeneration(&device,&context,&persistent);
  a->fence=std::make_shared<uint64_t>(1u);
  auto weak=std::weak_ptr<Generation>(a);
  Check(!a->NeedsObservation());
  Check(a->BeginSignal() && !a->BeginSignal());
  Check(a->completion.RecordSubmittedBatch(1,std::span(&first,1),1));
  Check(!a->NeedsObservation()); // not flushed yet
  a->MarkFlushed();a->AbortUnflushedSignal();Check(!a->failed);
  Check(a->NeedsObservation());
  Check(!a->completion.CompletedWriteback(1,4,first.ticket));
  a.reset(); // the target graph/scene owner is gone, not the device owner
  Check(!weak.expired());
  auto b=AcquireNativeSegmentSyncGeneration(&device,&context,&persistent);
  Check(b==weak.lock() && b->fence && *b->fence==1u);
  Check(b->NeedsObservation()); // survives scene recreation
  Check(b->Observe(1));Check(!b->NeedsObservation());
  Check(b->completion.CompletedWriteback(1,4,first.ticket)==first);
  Check(b->completion.NextSignal()==2u);
  Check(b->BeginSignal());
  Check(b->completion.RecordSubmittedBatch(2,std::span(&second,1),2));
  b->MarkFlushed();b->AbortUnflushedSignal();Check(!b->failed);
  Check(b->completion.Completed(2,4,second.ticket)==false);
  Check(b->Observe(2));
  Check(b->completion.CompletedWriteback(2,4,second.ticket)==second);
  Check(b->CompletedWriteback(1,4,first.ticket)==first);
  Check(!b->Observe(3) && b->failed); // impossible native fence observation
  Check(!b->Observe(2) && !b->BeginSignal());
  Check(!b->Completed(1,4,first.ticket));
  Check(!b->CompletedWriteback(2,4,second.ticket));
  auto c=AcquireNativeSegmentSyncGeneration(&device,&context,&persistent);
  Check(c==b && c->failed && c->completion.NextSignal()==3u);
  // A changed context requires a fresh fence AND a fresh ledger.
  auto d=AcquireNativeSegmentSyncGeneration(&device,&other_context,&persistent);
  Check(d!=c && !d->failed && !d->fence && d->completion.NextSignal()==1u);
  Check(!d->completion.CompletedWriteback(2,4,second.ticket));
  // Enqueue succeeded but Flush did not: no subsequent owner may reuse
  // that fence or reinterpret its records as confirmed completion.
  Check(d->BeginSignal());
  Check(d->completion.RecordSubmittedBatch(3,std::span(&first,1),1));
  d->AbortUnflushedSignal();Check(d->failed && !d->signal_pending);
  Check(!d->Observe(1) && !d->Completed(3,4,first.ticket));
  Check(AcquireNativeSegmentSyncGeneration(&device,&other_context,&persistent)==d);
  b.reset();c.reset();Check(weak.expired());
  auto e=AcquireNativeSegmentSyncGeneration(&other_device,&other_context,&persistent);
  Check(e!=d && e==persistent && e->completion.NextSignal()==1u);
  auto f=AcquireNativeSegmentSyncGeneration<Generation>(static_cast<Device*>(nullptr),&other_context,&persistent);
  Check(f!=e && persistent==e);
  // A queued but not yet flushed signal cannot become a completed ticket.
  auto unflushed=AcquireNativeSegmentSyncGeneration<Generation>(&device,&context,nullptr);
  Check(unflushed->BeginSignal());
  Check(unflushed->completion.RecordSubmittedBatch(1,std::span(&first,1),1));
  Check(unflushed->Observe(0));
  Check(!unflushed->Observe(1));
  Check(unflushed->failed && !unflushed->CompletedWriteback(1,4,first.ticket));
  // The previous flushed signal may finish while a later one is queued.
  auto ordered=AcquireNativeSegmentSyncGeneration<Generation>(&device,&context,nullptr);
  Check(ordered->BeginSignal());
  Check(ordered->completion.RecordSubmittedBatch(1,std::span(&first,1),1));
  ordered->MarkFlushed();
  Check(ordered->BeginSignal());
  Check(ordered->completion.RecordSubmittedBatch(2,std::span(&second,1),2));
  Check(ordered->NeedsObservation());
  Check(ordered->Observe(1));Check(!ordered->NeedsObservation());
  Check(ordered->CompletedWriteback(1,4,first.ticket)==first);
  Check(!ordered->CompletedWriteback(2,4,second.ticket));
  ordered->MarkFlushed();Check(ordered->NeedsObservation());
  Check(ordered->Observe(2));Check(!ordered->NeedsObservation());
  Check(ordered->CompletedWriteback(2,4,second.ticket)==second);
  // Repeated scene ownership churn must not reset timeline signal identity.
  for(uint64_t i=1;i<=10000u;++i){
    auto owner=AcquireNativeSegmentSyncGeneration(&other_device,&other_context,&persistent);
    const NativeSegmentBoundary mark{4,uint32_t(i*2u),1u};
    Check(owner==e && owner->completion.NextSignal()==i);
    Check(owner->BeginSignal());
    Check(owner->completion.RecordSubmittedBatch(i,std::span(&mark,1),i));
    owner->MarkFlushed();
    Check(owner->completion.Completed(i,4,mark.ticket)==false);
    Check(owner->Observe(i));Check(owner->completion.Completed(i,4,mark.ticket)==true);
  }
  std::cout<<"10000 native segment generation owner replacements passed\n";
}
static void TestWritebackGenerationReplacement(){
  struct Device {OriginalSegmentAuthority* authority;};struct Context {};
  using Base=NativeSegmentSyncGeneration<Device,Context,int>;
  struct Generation:Base {
    Generation(Device* d,Context* c):Base(d,c,d?d->authority:nullptr){}
  };
  for(unsigned mode=0;mode<4u;++mode){
    OriginalSegmentAuthority auth;Device d{&auth};Context a,b,c;
    std::shared_ptr<Generation> persistent;
    auto old=AcquireNativeSegmentSyncGeneration(&d,&a,&persistent);
    const NativeSegmentBoundary first{4,2,1,OriginalFenceWritebackIdentity{0x10000u,1,0x2000u}};
    const NativeSegmentBoundary next{4,4,1,OriginalFenceWritebackIdentity{0x10000u,2,0x3000u}};
    unsigned calls=0;auto commit=[&](const NativeSegmentBoundary&) noexcept {++calls;return true;};
    if(mode!=0){
      Check(old->BeginSignal());
      Check(old->completion.RecordSubmittedBatch(1,std::span(&first,1),1));
      if(mode!=3){old->MarkFlushed();Check(old->Observe(1));}
      if(mode==2)Check(old->TryCommitWriteback(1,first,commit));
    }
    Check(AcquireNativeSegmentSyncGeneration(&d,&a,&persistent)==old);
    // An incomplete construction must not replace the current owner.
    auto invalid=AcquireNativeSegmentSyncGeneration<Generation>(&d,static_cast<Context*>(nullptr),&persistent);
    Check(invalid!=old && persistent==old);
    auto fresh=AcquireNativeSegmentSyncGeneration(&d,&b,&persistent);
    Check(fresh!=old && auth.Valid());
    if(mode!=0 && mode!=3)Check(old->CompletedWriteback(1,4,2)==first);
    // The old generation is read-only. A late Flush cannot certify an
    // unflushed checkpoint, and even a pristine retired owner cannot enqueue.
    Check(!old->BeginSignal() && !old->HasSourceAuthority());
    if(mode==3){old->MarkFlushed();Check(!old->Observe(1) && old->failed);}
    if(mode==0)Check(!old->Completed(1,4,2));
    Check(!old->TryCommitWriteback(1,first,commit));
    // Even a second replacement before recording anything must preserve
    // the lost-history state. Observation remains available for QA.
    fresh=AcquireNativeSegmentSyncGeneration(&d,&c,&persistent);
    Check(fresh->BeginSignal());
    Check(fresh->completion.RecordSubmittedBatch(2,std::span(&next,1),1));
    fresh->MarkFlushed();Check(fresh->Observe(1));
    Check(fresh->CompletedWriteback(2,4,4)==next);
    Check(fresh->TryCommitWriteback(2,next,commit)==(mode==0));
    Check(calls==unsigned(mode==0 || mode==2));
  }
}
static void TestRecoveryRevokesSourceAuthority(){
  struct Device {};struct Context {};
  using Generation=NativeSegmentSyncGeneration<Device,Context,std::shared_ptr<uint64_t>>;
  Device device,other;Context context;
  const NativeSegmentBoundary mark{4,0xfffffffeu,3,OriginalFenceWritebackIdentity{0x10000u,1u,0x2000u}};
  // Exercise recovery before enqueue, before Flush, before Observe and
  // after a confirmed native completion. The actual queue/ledger does not
  // become invalid just because the guest completion owner is revoked.
  for(unsigned i=0;i<10000u;++i)for(unsigned point=0;point<4u;++point) {
    OriginalSegmentAuthority authority;
    Generation g(&device,&context,&authority);
    if(point==0)authority.Revoke();
    if(point!=0) {
      Check(g.BeginSignal());
      Check(g.completion.RecordSubmittedBatch(1,std::span(&mark,1),1));
      if(point==1)authority.Revoke();
      g.MarkFlushed();
      if(point==2)authority.Revoke();
      if(point==3) {
        Check(g.Observe(1));Check(g.CompletedWriteback(1,4,mark.ticket)==mark);
        authority.Revoke();
      }
    }
    Check(!g.HasSourceAuthority() && !g.BeginSignal() && !g.Observe(1));
    Check(!g.Completed(1,4,mark.ticket) && !g.CompletedWriteback(1,4,mark.ticket));
    Check(!g.failed); // independent native rendering remains available
    Check(g.completion.LastCompleted()==(point==3?1u:0u));
    // Changing owner, device or context is not a guest recovery proof.
    Generation next(&other,&context,&authority);
    Check(!next.HasSourceAuthority() && !next.BeginSignal());
    Check(!next.CompletedWriteback(1,4,mark.ticket));
    authority.Revoke();Check(!authority.Valid());
  }
  std::cout<<"40000 original recovery authority transition cases passed\n";
}
static void TestSealedSourceAuthority(){
  struct Device {}; struct Context {};
  using G=NativeSegmentSyncGeneration<Device,Context,int>;
  Device d,d2;Context c,c2;
  uint64_t cases=0;
  for(unsigned i=0;i<10000;++i) for(unsigned mode=0;mode<12;++mode) for(bool observed:{false,true}) {
    OriginalSegmentAuthority auth;
    G g(&d,&c,&auth);
    const uint32_t ticket=0xfffffffeu+i*2u;
    const std::array<NativeSegmentBoundary,3> marks{{
      {4,ticket,3,OriginalFenceWritebackIdentity{0x10000u,1u,0x2000u}},
      {4,ticket+2u,3,OriginalFenceWritebackIdentity{0x10000u,2u,0x3000u}},
      {4,ticket+4u,9,OriginalFenceWritebackIdentity{0x10000u,3u,0x4000u}}}};
    Check(g.BeginSignal());Check(g.completion.RecordSubmittedBatch(1,std::span(marks).first(2),1));g.MarkFlushed();
    if(observed)Check(g.Observe(1));
    Check(g.Completed(1,4,ticket)==observed);
    auto final=marks;auto view=std::span<const NativeSegmentBoundary>(final);
    size_t commands=9,expected=2;uint32_t device=4;uint64_t frame=1;
    switch(mode){
      case 0:break;
      case 1:final[0].prefix=2;break;
      case 2:final[0].ticket-=2u;break;
      case 3:final[0].writeback->cursor+=4u;break;
      case 4:final[0].writeback->segment^=1u;break;
      case 5:final[0].writeback->address+=8u;break;
      case 6:final[0].writeback.reset();break;
      case 7:view=view.first(1);break;
      case 8:commands=8;break;
      case 9:device=8;break;
      case 10:expected=0;break;
      case 11:frame=2;break;
    }
    Check(g.ValidateSealedPrefix(frame,view,commands,device,expected)==(mode==0));
    if(mode==0){Check(auth.Valid());Check(g.Observe(1));Check(g.CompletedWriteback(1,4,ticket)==marks[0]);}
    else {Check(!auth.Valid() && !g.failed && !g.HasSourceAuthority());Check(!g.Completed(1,4,ticket));Check(!g.CompletedWriteback(1,4,ticket));Check(!g.BeginSignal() && !g.Observe(1));G next(&d2,&c2,&auth);Check(!next.HasSourceAuthority());Check(g.completion.LastCompleted()==(observed?1u:0u));}
    ++cases;
  }
  {OriginalSegmentAuthority auth;G g(&d,&c,&auth);const NativeSegmentBoundary bad{4,0,0};Check(!g.ValidateSealedPrefix(1,std::span(&bad,1),9,4,0));Check(auth.Valid());Check(g.ValidateSealedPrefix(1,{},9,4,0));g.InvalidateSource();Check(!auth.Valid() && !g.failed);}
  std::cout<<cases<<" sealed-prefix transition cases passed\n";
}
static void TestRealCompletionWitness(){
  uint64_t count=0;
  for(uint32_t i=0;i<20000;++i){
    NativeSegmentCompletion ledger;
    const std::array<NativeSegmentBoundary,2> a{{{4,2u*i,1},{4,2u*i+2u,2}}};
    const NativeSegmentBoundary b{4,2u*i+4u,3};
    Check(ledger.RecordSubmittedBatch(1,a,1));Check(ledger.RecordSubmittedBatch(1,std::span(&b,1),2));
    uint32_t seen=0;
    auto visit=[&](const NativeSegmentCompletion::Record& r,uint64_t observed) noexcept {
      Check(r.frame==1 && r.boundary.device==4 && r.signal<=observed);
      Check(r.boundary.ticket==2u*i+seen*2u);++seen;
    };
    ledger.VisitCompletedAfter(0,visit);Check(seen==0);
    Check(!ledger.Observe(3));ledger.VisitCompletedAfter(0,visit);Check(seen==0);
    Check(ledger.Observe(1));ledger.VisitCompletedAfter(0,visit);Check(seen==2);
    ledger.VisitCompletedAfter(1,visit);Check(seen==2);
    Check(ledger.Observe(2));ledger.VisitCompletedAfter(1,visit);Check(seen==3);
    Check(!ledger.Observe(1));ledger.VisitCompletedAfter(2,visit);Check(seen==3);++count;
  }
  std::cout<<count<<" completion witness cases passed\n";
}
static void TestWritebackContinuity(){
  uint64_t trials=0;
  for(unsigned i=0;i<10000u;++i)for(bool new_frame:{false,true})for(unsigned mode=0;mode<5u;++mode){
    NativeSegmentCompletion ledger;
    const uint32_t ticket=0xfffffffeu+i*2u;
    const NativeSegmentBoundary first{4u,ticket,1u,OriginalFenceWritebackIdentity{0x10000u,1u,0x2000u}};
    auto second=first;second.prefix=2u;second.ticket+=mode==1u?4u:2u;
    if(mode==2u)second.device=8u;
    if(mode==3u)second.writeback->address+=8u;
    if(mode==4u){second.writeback->segment+=1u;second.writeback->cursor+=4u;}
    const uint64_t frame=(new_frame || mode==2u)?2u:1u;
    unsigned calls=0;
    const auto commit=[&](const NativeSegmentBoundary&) noexcept {++calls;return true;};
    Check(ledger.RecordSubmittedBatch(1,std::span(&first,1),1));Check(ledger.Observe(1));
    Check(ledger.TryCommitWriteback(1,first,commit));
    Check(ledger.RecordSubmittedBatch(frame,std::span(&second,1),2));Check(ledger.Observe(2));
    Check(ledger.Completed(frame,second.device,second.ticket)==true);
    const bool continuous=mode==0u || mode==4u;
    Check(ledger.TryCommitWriteback(frame,second,commit)==continuous);
    Check(calls==(continuous?2u:1u));
    auto third=second;third.ticket+=2u;third.prefix+=1u;
    Check(ledger.RecordSubmittedBatch(frame,std::span(&third,1),3));Check(ledger.Observe(3));
    Check(ledger.TryCommitWriteback(frame,third,commit)==continuous);
    ++trials;
  }
  // A delivered anchor survives retirement of the whole older record.
  NativeSegmentCompletion ledger;
  const auto commit=[](const NativeSegmentBoundary&) noexcept {return true;};
  for(uint32_t i=1;i<=NativeSegmentCompletion::Capacity+2u;++i){
    NativeSegmentBoundary mark{4u,i*2u,1u,OriginalFenceWritebackIdentity{0x10000u,1u,0x2000u}};
    Check(ledger.RecordSubmittedBatch(i,std::span(&mark,1),i));Check(ledger.Observe(i));
    Check(ledger.TryCommitWriteback(i,mark,commit));
  }
  const uint64_t frame=NativeSegmentCompletion::Capacity+3u;
  NativeSegmentBoundary gap{4u,uint32_t(frame*2u+2u),1u,OriginalFenceWritebackIdentity{0x10000u,1u,0x2000u}};
  Check(ledger.RecordSubmittedBatch(frame,std::span(&gap,1),frame));Check(ledger.Observe(frame));
  Check(!ledger.TryCommitWriteback(frame,gap,commit));
  std::cout<<trials<<" writeback continuity cases passed\n";
}
static void TestWritebackCommit(){
  struct Device {};struct Context {};
  using G=NativeSegmentSyncGeneration<Device,Context,int>;
  Device d;Context c;
  for(unsigned i=0;i<10000u;++i){
    OriginalSegmentAuthority auth;G g(&d,&c,&auth);
    uint32_t t=0xfffffffeu+2u*i;
    const std::array<NativeSegmentBoundary,2> marks{{{4,t,1,OriginalFenceWritebackIdentity{0x10000u,1,0x2000u}}, {4,t+2u,2,OriginalFenceWritebackIdentity{0x10000u,2,0x3000u}}}};
    unsigned calls=0;auto commit=[&](const NativeSegmentBoundary&) noexcept {++calls;return true;};
    Check(g.BeginSignal());Check(g.completion.RecordSubmittedBatch(1,std::span(marks).first(1),1));
    Check(!g.TryCommitWriteback(1,marks[0],commit));g.MarkFlushed();
    Check(!g.TryCommitWriteback(1,marks[0],commit));
    Check(g.BeginSignal());Check(g.completion.RecordSubmittedBatch(1,std::span(marks).last(1),2));g.MarkFlushed();
    Check(g.Observe(1));
    Check(!g.TryCommitWriteback(1,marks[1],commit));
    Check(!g.TryCommitWriteback(2,marks[0],commit));
    auto wrong=marks[0];wrong.writeback->address+=8u;
    Check(!g.TryCommitWriteback(1,wrong,commit));
    wrong=marks[0];wrong.prefix+=1u;Check(!g.TryCommitWriteback(1,wrong,commit));
    Check(calls==0);
    Check(!g.TryCommitWriteback(1,marks[0],[](const NativeSegmentBoundary&) noexcept {return false;}));
    Check(g.TryCommitWriteback(1,marks[0],commit));
    Check(!g.TryCommitWriteback(1,marks[0],commit));
    Check(!g.TryCommitWriteback(1,marks[1],commit));
    Check(g.Observe(2));Check(g.TryCommitWriteback(1,marks[1],commit));
    Check(!g.TryCommitWriteback(1,marks[1],commit));Check(calls==2);
    auth.Revoke();Check(!g.TryCommitWriteback(1,marks[1],commit));
  }
  for(bool delivered:{false,true}){
    OriginalSegmentAuthority auth;G g(&d,&c,&auth);
    auto commit=[](const NativeSegmentBoundary&) noexcept {return true;};
    for(uint32_t i=1;i<=NativeSegmentCompletion::Capacity+1u;++i){
      NativeSegmentBoundary m{4,i*2u,1,OriginalFenceWritebackIdentity{0x10000u,1,0x2000u}};
      Check(g.BeginSignal());Check(g.completion.RecordSubmittedBatch(i,std::span(&m,1),i));g.MarkFlushed();Check(g.Observe(i));
      if(delivered || i==NativeSegmentCompletion::Capacity+1u)Check(g.TryCommitWriteback(i,m,commit)==delivered);
    }
  }
  {OriginalSegmentAuthority auth;G g(&d,&c,&auth);const std::array<NativeSegmentBoundary,2> marks{{{4,2,1},{4,4,2,OriginalFenceWritebackIdentity{0x10000u,1,0x2000u}}}};Check(g.BeginSignal());Check(g.completion.RecordSubmittedBatch(1,marks,1));g.MarkFlushed();Check(g.Observe(1));Check(!g.TryCommitWriteback(1,marks[1],[](const NativeSegmentBoundary&) noexcept{return true;}));}
  for(unsigned i=0;i<1000u;++i){
    OriginalSegmentAuthority auth;
    std::atomic<bool> entered=false,started=false;
    unsigned words=0;
    std::thread recovery([&]{while(!entered.load(std::memory_order_acquire))std::this_thread::yield();started.store(true,std::memory_order_release);auth.Revoke();Check(words==2u);});
    Check(auth.TryCommit([&]() noexcept {++words;entered.store(true,std::memory_order_release);while(!started.load(std::memory_order_acquire))std::this_thread::yield();Check(auth.Valid());++words;return true;}));
    recovery.join();Check(!auth.Valid());Check(!auth.TryCommit([&]() noexcept{++words;return true;}));Check(words==2u);
  }
  std::cout<<"10000 ordered writeback trials, 514 ledger retirement cases, missing witness and 1000 concurrent recovery trials passed\n";
}
static void TestTicketChronology(){
  // All adjacent deltas are valid under the old check, but the total
  // traverses an entire counter and repeats the same ticket in one frame.
  const std::array<NativeSegmentBoundary,5> ambiguous{{{4,0,1},
      {4,0x60000000u,1},{4,0xc0000000u,1},{4,0xfffffffeu,1},{4,0,1}}};
  Check(!ValidNativeSegmentBoundaries(ambiguous,1,4));
  NativeSegmentCompletion ledger;
  Check(ledger.RecordSubmittedBatch(1,std::span(ambiguous).first(2),1));
  Check(ledger.Observe(1));
  Check(!ledger.RecordSubmittedBatch(1,std::span(ambiguous).subspan(2),2));
  Check(ledger.NextSignal()==2 && ledger.Completed(1,4,0)==true);
  // A different frame owns a new ticket span, not the old completion.
  Check(ledger.RecordSubmittedBatch(2,std::span(ambiguous).first(1),2));
  Check(ledger.Completed(2,4,0)==false);
  Check(!ledger.RecordSubmittedBatch(1,std::span(ambiguous).first(1),3));
  // Eviction cannot forget the modular distance from the first ticket.
  NativeSegmentCompletion evicted;
  Check(evicted.RecordSubmittedBatch(1,std::span(ambiguous).first(1),1));
  Check(evicted.Observe(1));
  std::array<NativeSegmentBoundary,NativeSegmentCompletion::Capacity> fill{};
  for(size_t i=0;i<fill.size();++i)fill[i]={4,0x60000000u+uint32_t(i*2u),1};
  Check(evicted.RecordSubmittedBatch(1,fill,2));
  Check(!evicted.Completed(1,4,0));
  Check(evicted.Observe(2));
  Check(!evicted.RecordSubmittedBatch(1,std::span(ambiguous).subspan(2,1),3));
  Check(evicted.NextSignal()==3);
  // FIFO consumption must not reset the source epoch's chronology.
  NativePrefixQueue<uint32_t,4,32,16> fifo;
  Check(fifo.Begin(1));
  Check(fifo.Push({1,0,0,1,0},1u)==NativePrefixAdmission::Accepted);
  Check(bool(fifo.Take()));
  Check(fifo.PushCheckpoint(1,ambiguous[0],0u)==NativePrefixAdmission::Accepted);
  Check(bool(fifo.Take()));
  Check(fifo.PushCheckpoint(1,ambiguous[1],0u)==NativePrefixAdmission::Accepted);
  Check(bool(fifo.Take()));
  Check(fifo.PushCheckpoint(1,ambiguous[2],0u)==NativePrefixAdmission::Invalid);
  Check(!fifo.Close(1,1,0));
  Check(fifo.Begin(2));
  Check(fifo.Push({2,0,0,1,0},1u)==NativePrefixAdmission::Accepted);
  const std::array<NativeSegmentBoundary,3> wrapped{{{4,0xfffffffeu,1},{4,0,1},{4,2,1}}};
  for(auto mark:wrapped)Check(fifo.PushCheckpoint(2,mark,0u)==NativePrefixAdmission::Accepted);
  Check(fifo.Close(2,1,0));
  // Independent oracle: form exact nonnegative unwrapped integer distances.
  uint32_t rng=0x29c157e3u;
  auto next=[&](){rng=rng*1664525u+1013904223u;return rng;};
  for(unsigned trial=0;trial<100000u;++trial){
    NativeSegmentChronology c;
    uint32_t ticket=next(),prefix=1;uint64_t total=0;
    Check(c.Append({4,ticket,prefix},32,4));
    for(unsigned n=0;n<8;++n){
      const uint32_t delta=next();
      const uint32_t candidate=ticket+delta;
      const bool expected=delta!=0 && !(delta&1u) && total+delta<0x80000000ull;
      Check(c.Append({4,candidate,prefix+1},32,4)==expected);
      if(expected){ticket=candidate;total+=delta;++prefix;}
    }
  }
  std::cout<<"100000 independent modular ticket chronology trials (800000 appends) passed\n";
}
static void TestLiveCheckpointRetryAfterObservation(){
  // Fill the real ledger with an unobserved previous epoch. The next
  // valid source label must wait without losing chronology. A timer
  // observation frees capacity even when no new source delta arrives.
  NativeSegmentCompletion ledger;
  std::array<NativeSegmentBoundary,NativeSegmentCompletion::Capacity> marks{};
  for(size_t i=0;i<marks.size();++i)
    marks[i]={4u,static_cast<uint32_t>(i*2u),static_cast<uint32_t>(i+1u)};
  Check(ledger.RecordSubmittedBatch(1,marks,1));
  const NativeSegmentBoundary next{4u,512u,1u};
  const auto batch=std::span(&next,1);
  Check(ledger.CanRecordChronology(2,batch));
  Check(!ledger.CanRecordBatch(2,batch));
  Check(!ledger.RecordSubmittedBatch(2,batch,2));
  Check(!ledger.Completed(2,4,512u));
  Check(ledger.Observe(1));
  Check(ledger.CanRecordBatch(2,batch));
  Check(ledger.RecordSubmittedBatch(2,batch,2));
  Check(ledger.Completed(2,4,512u)==false);
  Check(!ledger.CanRecordChronology(2,batch)); // duplicate, not backpressure
  Check(!ledger.CanRecordChronology(1,batch)); // stale epoch
  Check(ledger.Observe(2));
  Check(ledger.Completed(2,4,512u)==true);
}
static void TestSealedCheckpointCapacity(){
  // Verify the minimum required native signal against a separate FIFO
  // of batch sizes, including completed records and shared host signals.
  for(uint32_t first=1;first<NativeSegmentCompletion::Capacity;++first) {
    NativeSegmentCompletion ledger;
    std::vector<NativeSegmentBoundary> a,b,c;
    for(uint32_t i=0;i<first;++i)a.push_back({4u,2u*i,i+1u});
    for(uint32_t i=first;i<NativeSegmentCompletion::Capacity;++i)
      b.push_back({4u,2u*i,i+1u});
    Check(ledger.RecordSubmittedBatch(1,a,1));
    Check(ledger.RecordSubmittedBatch(1,b,2));
    for(uint32_t n=1;n<=NativeSegmentCompletion::Capacity;++n){
      c.push_back({4u,512u+2u*(n-1u),n});
      Check(ledger.CompletionNeededForBatch(2,c)==(n<=first?1u:2u));
      Check(!ledger.CanRecordBatch(2,c));
    }
    Check(ledger.Observe(1));
    for(uint32_t n=1;n<=NativeSegmentCompletion::Capacity;++n) {
      const auto prefix=std::span<const NativeSegmentBoundary>(c).first(n);
      Check(ledger.CompletionNeededForBatch(2,prefix)==(n<=first?0u:2u));
      Check(ledger.CanRecordBatch(2,prefix)==(n<=first));
    }
    Check(ledger.Observe(2));
    Check(ledger.CompletionNeededForBatch(2,c)==0u);
    Check(ledger.RecordSubmittedBatch(2,c,3));
    Check(!ledger.CompletionNeededForBatch(2,c)); // duplicate
    Check(!ledger.CompletionNeededForBatch(1,a)); // stale epoch
  }
}
static void TestPhysicalWriterAbandonment(){
  struct Device{};struct Context{};
  using G=NativeSegmentSyncGeneration<Device,Context,int>;
  for(unsigned mode=0;mode<8u;++mode){
    OriginalSegmentAuthority auth;Device d;Context c;
    G g(&d,&c,&auth);
    const NativeSegmentBoundary mark{4,2,1,OriginalFenceWritebackIdentity{0x10000u,1,0x2000u}};
    Check(g.BeginSignal());
    Check(g.completion.RecordSubmittedBatch(1,std::span(&mark,1),1));
    g.MarkFlushed();
    if(mode&1u)auth.AbandonPhysicalWriteback();
    Check(g.Observe(1));
    if(mode&2u)auth.AbandonPhysicalWriteback();
    unsigned calls=0;
    auto commit=[&](const NativeSegmentBoundary&) noexcept {++calls;return true;};
    Check(g.TryCommitWriteback(1,mark,commit)==!(mode&3u));
    Check(calls==unsigned(!(mode&3u)));
    Check(auth.Valid() && g.HasSourceAuthority());
    Check(g.CompletedWriteback(1,4,2)==mark);
    Check(auth.TryCommit([]() noexcept{return true;})); // source issue still permitted
    if(mode&4u)auth.AbandonPhysicalWriteback();
    G fresh(&d,&c,&auth);
    Check(fresh.BeginSignal());
    Check(fresh.completion.RecordSubmittedBatch(2,std::span(&mark,1),1));
    fresh.MarkFlushed();Check(fresh.Observe(1));
    Check(fresh.TryCommitWriteback(2,mark,commit)==(mode==0u));
    Check(auth.WritebackValid()==(mode==0u));
    auth.Revoke();Check(!auth.WritebackValid() && !g.HasSourceAuthority());
  }
}
static void TestNativePhysicalFencePair(){
  struct Device{};struct Context{};
  using G=NativeSegmentSyncGeneration<Device,Context,int>;
  uint64_t cases=0;
  for(uint32_t base:{0x80001000u,0xa0001000u,0xc0001000u,0xe0001000u,
      0xdffffffcu,0xfffffffcu,0x1ffffffcu,0x80001001u,0u})
    for(uint32_t ticket:{0u,2u,0xfffffffeu,0x12345678u})
      for(uint32_t segment=0;segment<8u;++segment)for(bool permit:{false,true}) {
        const auto pair=hulk::eor::xdk::PlanNativeFencePhysicalPair(base,segment,0x82002000u,ticket);
        const auto issue=hulk::eor::xdk::BuildNativeFenceIssuePlan(
            {0x82010000u,0x82002004u,base,segment,0x82002000u,ticket,true});
        if(pair){
          Check(issue.has_value());
          Check(pair->address==(issue->writes[10].value&~3u));
          Check(pair->address+4u==(issue->writes[6].value&~3u));
          Check(pair->cursor_host_word==NativeGuestWordForHost(issue->writes[7].value,2u));
          Check(pair->ticket_host_word==NativeGuestWordForHost(issue->writes[11].value,2u));
        }
        if(!OriginalFenceWritebackIdentity{base,segment,0x82002000u}.Valid()) {
          Check(!pair);++cases;continue;
        }
        OriginalSegmentAuthority auth;Device d;Context c;G g(&d,&c,&auth);
        const NativeSegmentBoundary mark{4,ticket,1,OriginalFenceWritebackIdentity{base,segment,0x82002000u}};
        Check(g.BeginSignal());
        Check(g.completion.RecordSubmittedBatch(1,std::span(&mark,1),1));
        g.MarkFlushed();
        unsigned acquisitions=0,stores=0;
        std::array<uint32_t,2> words{0x12345678u,0x87654321u};
        const auto initial=words;
        auto acquire=[&](uint32_t address,size_t bytes) noexcept -> std::optional<unsigned> {
          ++acquisitions;Check(pair && address==pair->address && bytes==8u);
          return permit?std::optional<unsigned>{1u}:std::nullopt;
        };
        auto store=[&](unsigned& lease,size_t offset,uint32_t word) noexcept {
          Check(lease==1u);Check(offset==(stores==0u?4u:0u));
          Check(words[0]==initial[0]);
          words[offset/4u]=word;++stores;
        };
        Check(!g.TryDeliverPhysicalWriteback(1,mark,acquire,store));
        Check(!acquisitions && !stores && words==initial);
        Check(g.Observe(1));
        const bool expected=pair.has_value() && permit;
        Check(g.TryDeliverPhysicalWriteback(1,mark,acquire,store)==expected);
        Check(acquisitions==unsigned(pair.has_value()) && stores==(expected?2u:0u));
        if(expected) {
          Check(words[0]==pair->ticket_host_word && words[1]==pair->cursor_host_word);
          Check(!g.TryDeliverPhysicalWriteback(1,mark,acquire,store));
          Check(acquisitions==1u && stores==2u);
        } else Check(words==initial);
        ++cases;
      }
  std::cout<<cases<<" physical fence pair scenarios passed\n";
}
static void TestFailedFenceCannotReauthorizePhysicalWriter(){
  struct Device {OriginalSegmentAuthority* authority;};struct Context {};
  using Base=NativeSegmentSyncGeneration<Device,Context,int>;
  struct G:Base {G(Device* d,Context* c):Base(d,c,d?d->authority:nullptr){}};
  const NativeSegmentBoundary first{4,2,1,OriginalFenceWritebackIdentity{0x10000u,1,0x2000u}};
  const NativeSegmentBoundary second{4,4,1,OriginalFenceWritebackIdentity{0x10000u,2,0x3000u}};
  for(unsigned mode=0;mode<5u;++mode){
    OriginalSegmentAuthority auth;Device d{&auth};Context a,b,c;
    std::shared_ptr<G> persistent;
    auto old=AcquireNativeSegmentSyncGeneration(&d,&a,&persistent);
    Check(old->BeginSignal());
    Check(old->completion.RecordSubmittedBatch(1,std::span(&first,1),1));
    if(mode==0u)old->AbortUnflushedSignal();
    if(mode==1u)Check(!old->Observe(1)); // not flushed
    if(mode==2u){old->MarkFlushed();Check(!old->Observe(2));} // impossible value
    if(mode==3u)old->FailSourceFence(); // driver/retirement exception
    if(mode==4u){
      old->MarkFlushed();Check(old->Observe(1));
      auto replacement=AcquireNativeSegmentSyncGeneration(&d,&b,&persistent);
      Check(replacement!=old);
      Check(old->CompletedWriteback(1,4,2)==first);
    }else Check(old->failed && !old->signal_pending && !old->HasSourceAuthority());
    Check(auth.Valid() && !auth.WritebackValid());
    // New persistent resources, not merely another executor of the same
    // resource owner: local ledger history cannot be relied upon here.
    std::shared_ptr<G> separate;
    auto fresh=AcquireNativeSegmentSyncGeneration(&d,&c,&separate);
    Check(fresh->BeginSignal());
    Check(fresh->completion.RecordSubmittedBatch(2,std::span(&second,1),1));
    fresh->MarkFlushed();Check(fresh->Observe(1));
    Check(fresh->CompletedWriteback(2,4,4)==second);
    unsigned calls=0;
    Check(!fresh->TryCommitWriteback(2,second,[&](const NativeSegmentBoundary&) noexcept {++calls;return true;}));
    Check(calls==0u);
  }
}
static void TestNativeWritebackFlushBoundary(){
  struct Device {};struct Context {};
  using G=NativeSegmentSyncGeneration<Device,Context,int>;
  Device d;Context c;
  const std::array<NativeSegmentBoundary,2> marks{{
      {4,2,1,OriginalFenceWritebackIdentity{0x10000u,1,0x2000u}},
      {4,4,2,OriginalFenceWritebackIdentity{0x10000u,2,0x3000u}}}};
  for(unsigned mode=0;mode<4u;++mode){
    OriginalSegmentAuthority auth;G g(&d,&c,&auth);
    unsigned calls=0;
    auto commit=[&](const NativeSegmentBoundary&) noexcept {++calls;return true;};
    Check(g.BeginSignal());
    Check(g.completion.RecordSubmittedBatch(1,std::span(marks).first(1),1));
    if(mode==0u){
      // A direct ledger observation without a successfully flushed fence
      // must not grant the physical writer permission to store either word.
      Check(g.completion.Observe(1));
      Check(!g.TryCommitWriteback(1,marks[0],commit));Check(calls==0u);
      continue;
    }
    g.MarkFlushed();Check(g.Observe(1));
    Check(g.BeginSignal());
    Check(g.completion.RecordSubmittedBatch(1,std::span(marks).last(1),2));
    if(mode==1u){
      Check(g.TryCommitWriteback(1,marks[0],commit));
      Check(!g.TryCommitWriteback(1,marks[1],commit));Check(calls==1u);
      g.MarkFlushed();Check(g.Observe(2));
      Check(g.TryCommitWriteback(1,marks[1],commit));Check(calls==2u);
    }else if(mode==2u){
      Check(g.completion.Observe(2));
      Check(!g.TryCommitWriteback(1,marks[0],commit));
      Check(!g.TryCommitWriteback(1,marks[1],commit));Check(calls==0u);
    }else{
      // A partial closed replay with an already flushed checkpoint must
      // lose source authority just like an abandoned live replay.
      g.MarkFlushed();Check(g.Observe(2));
      g.AbandonSourceCheckpoints(marks.size());
      Check(!g.TryCommitWriteback(1,marks[0],commit));
      Check(!g.Completed(1,4,2));Check(calls==0u);
      Check(!auth.Valid() && !g.failed);
    }
  }
}
// Exactly one active native fence generation owns submissions. A retired
// generation may retain confirmed historical labels, never enqueue new
// signals or certify an unflushed submission after replacement.
static void TestRetiredGenerationSubmissionExclusion(){
  struct Device {OriginalSegmentAuthority* authority;};struct Context {};
  using Base=NativeSegmentSyncGeneration<Device,Context,int>;
  struct G:Base {G(Device* d,Context* c):Base(d,c,d?d->authority:nullptr){}};
  const NativeSegmentBoundary mark{4,2,1,OriginalFenceWritebackIdentity{0x10000u,1,0x2000u}};
  const NativeSegmentBoundary later{4,4,1,OriginalFenceWritebackIdentity{0x10000u,2,0x3000u}};
  unsigned cases=0;
  for(unsigned trial=0;trial<1024u;++trial)for(unsigned mode=0;mode<5u;++mode){
    OriginalSegmentAuthority auth;Device device{&auth},replacement{&auth};Context a,b;
    std::shared_ptr<G> persistent;
    auto old=AcquireNativeSegmentSyncGeneration(&device,&a,&persistent);
    if(mode){
      Check(old->BeginSignal());
      if(mode>=2)Check(old->completion.RecordSubmittedBatch(1,std::span(&mark,1),1));
      if(mode>=3)old->MarkFlushed();
      if(mode==4)Check(old->Observe(1));
    }
    // A failed/incomplete replacement must not retire the active owner.
    auto invalid=AcquireNativeSegmentSyncGeneration<G>(&device,static_cast<Context*>(nullptr),&persistent);
    Check(invalid!=old && persistent==old && old->HasSourceAuthority());
    auto fresh=AcquireNativeSegmentSyncGeneration(trial&1u?&replacement:&device,&b,&persistent);
    Check(fresh!=old && persistent==fresh && fresh->HasSourceAuthority());
    Check(!old->HasSourceAuthority() && !old->BeginSignal() && !old->NeedsObservation());
    old->MarkFlushed();
    Check(!old->Observe(1));
    Check(old->Completed(1,4,2)==(mode==4?std::optional<bool>{true}:std::nullopt));
    Check(old->CompletedWriteback(1,4,2)==(mode==4?std::optional<NativeSegmentBoundary>{mark}:std::nullopt));
    unsigned commits=0;
    auto commit=[&](const NativeSegmentBoundary&) noexcept {++commits;return true;};
    Check(!old->TryCommitWriteback(1,mark,commit));
    Check(fresh->BeginSignal());
    Check(fresh->completion.RecordSubmittedBatch(2,std::span(&later,1),1));
    fresh->MarkFlushed();Check(fresh->Observe(1));
    Check(fresh->TryCommitWriteback(2,later,commit)==(mode==0));
    Check(commits==unsigned(mode==0));++cases;
  }
  std::cout<<cases<<" native fence owner exclusion transitions passed\n";
}
// A single real enqueue must correspond to one ledger signal. A missing
// or extra record cannot be certified by an unrelated Flush call.
static void TestExactNativeSignalFlush(){
  struct Device {};struct Context {};
  using G=NativeSegmentSyncGeneration<Device,Context,int>;
  const NativeSegmentBoundary mark{4,2,1,OriginalFenceWritebackIdentity{0x10000u,1,0x2000u}};
  const NativeSegmentBoundary second{4,4,2,OriginalFenceWritebackIdentity{0x10000u,2,0x3000u}};
  Device d;Context c;
  for(unsigned trial=0;trial<1024u;++trial)for(unsigned mode=0;mode<3u;++mode){
    OriginalSegmentAuthority auth;G g(&d,&c,&auth);
    Check(g.BeginSignal());
    if(mode)Check(g.completion.RecordSubmittedBatch(1,std::span(&mark,1),1));
    if(mode==2)Check(g.completion.RecordSubmittedBatch(1,std::span(&second,1),2));
    g.MarkFlushed();
    Check(g.failed==(mode!=1));
    Check(g.flushed_signal==(mode==1?1u:0u));
    Check(g.Observe(1)==(mode==1));
    Check(auth.WritebackValid()==(mode==1));
  }
  std::cout<<3072u<<" exact native signal flush transitions passed\n";
}
int main(){
  TestRetiredGenerationSubmissionExclusion();
  TestExactNativeSignalFlush();
  TestNativeWritebackFlushBoundary();
  TestFailedFenceCannotReauthorizePhysicalWriter();
  TestNativePhysicalFencePair();
  TestPhysicalWriterAbandonment();
  TestSealedCheckpointCapacity();
  TestLiveCheckpointRetryAfterObservation();
  TestNativeWaitSchedulingAndQuery();
  TestNativeGuestSignalDelivery();
  TestNativeGuestMemoryDelivery();
  TestNativeGuestPacketAddress();
  TestNativeGuestEventFlag();
  TestNativeGuestDirectConstants();
  TestNativeGuestConstantImport();
  TestNativeGuestDrawImport();
  TestNativeShaderPointer();
  TestNativeImmediateWords();
  TestNativeGuestWaitPoll();
  TestNativeGuestRegisterRmw();
  TestOriginalIssueGuard();
  TestAbandonedSourceCheckpoints();
  TestOriginalSourceScopeEpoch();
  TestSegmentGenerationLifetime();
  TestWritebackGenerationReplacement();
  TestRecoveryRevokesSourceAuthority();
  TestSealedSourceAuthority();
  TestWritebackCommit();
  TestWritebackContinuity();
  TestRealCompletionWitness();
  TestTicketChronology();
  NativeSegmentCompletion q;
  const std::array<NativeSegmentBoundary,3> batch{{{4,0xfffffffeu,3},{4,0,3},{4,2,9}}};
  Check(MatchesOriginalTicketIssue(0xfffffffeu,0));
  Check(!MatchesOriginalTicketIssue(0xfffffffeu,1));
  Check(ValidNativeSegmentBoundaries(batch,9,4));
  Check(!ValidNativeSegmentBoundaries(batch,8,4));
  Check(!ValidNativeSegmentBoundaries(batch,9,8));
  Check(q.RecordSubmittedBatch(1,batch,1));
  Check(q.MatchesSubmittedPrefix(1,batch,3));
  Check(!q.MatchesSubmittedPrefix(1,batch,2));
  Check(!q.MatchesSubmittedPrefix(1,std::span(batch).first(2),3));
  Check(!q.MatchesSubmittedPrefix(2,batch,3));
  Check(q.MatchesSubmittedPrefix(2,batch,0));
  Check(!q.MatchesSubmittedPrefix(0,batch,0));
  // The last exact checkpoint can still match when an earlier label changed.
  auto changed=batch;changed[0].prefix=2;
  Check(ValidNativeSegmentBoundaries(changed,9,4));
  Check(changed.back()==batch.back());
  Check(!q.MatchesSubmittedPrefix(1,changed,3));
  changed=batch;changed[0].ticket=0xfffffffcu;
  Check(ValidNativeSegmentBoundaries(changed,9,4));
  Check(!q.MatchesSubmittedPrefix(1,changed,3));
  const std::array<NativeSegmentBoundary,4> extension{{batch[0],batch[1],batch[2],{4,4,10}}};
  Check(q.MatchesSubmittedPrefix(1,extension,3));
  Check(!q.MatchesSubmittedPrefix(1,std::span(batch).last(1),1));
  Check(q.Completed(1,4,0)==false);
  Check(!q.Completed(2,4,0));
  Check(!q.Observe(2));Check(q.Completed(1,4,0)==false);
  Check(q.Observe(1));Check(q.Completed(1,4,0)==true);
  Check(!q.Observe(0));Check(!q.RecordSubmittedBatch(1,batch,2));
  std::array<NativeSegmentBoundary,NativeSegmentCompletion::Capacity> full{};
  for(size_t i=0;i<full.size();++i)full[i]={4,uint32_t(2u*i),uint32_t(i+1u)};
  Check(q.RecordSubmittedBatch(2,full,2));
  Check(!q.Completed(1,4,0));
  Check(!q.MatchesSubmittedPrefix(1,batch,3));
  Check(q.MatchesSubmittedPrefix(2,full,full.size()));
  Check(!q.RecordSubmittedBatch(3,batch,3));
  Check(q.Observe(2));Check(q.RecordSubmittedBatch(3,batch,3));
  Check(q.Completed(3,4,0)==false);
  // Separate queue submissions belonging to one source epoch are compared
  // as one ordered prefix, including 32-bit ticket rollover.
  NativeSegmentCompletion split;
  Check(split.RecordSubmittedBatch(9,std::span(batch).first(1),1));
  Check(split.MatchesSubmittedPrefix(9,extension,1));
  Check(split.RecordSubmittedBatch(9,std::span(batch).subspan(1),2));
  Check(split.MatchesSubmittedPrefix(9,extension,3));
  Check(split.Observe(1));
  Check(split.MatchesSubmittedPrefix(9,extension,3));
  Check(split.Completed(9,4,0)==false);
  // Both source writeback words remain exact until real host completion.
  NativeSegmentCompletion writes;
  auto witnessed=batch;
  witnessed[0].writeback=OriginalFenceWritebackIdentity{0x10000u,0x123u,0x2000u};
  witnessed[1].writeback=OriginalFenceWritebackIdentity{0x10000u,0x124u,0x3000u};
  // The actual FIFO owns the metadata by value and must never allow a
  // malformed first checkpoint to enter before the ledger sees it.
  NativePrefixQueue<uint32_t,8,32,16> fifo;
  Check(fifo.Begin(1));
  Check(fifo.Push({1,0,0,3,1},1u)==NativePrefixAdmission::Accepted);
  auto invalid=witnessed[0];invalid.writeback->address=0xfffffffcu;
  Check(fifo.PushCheckpoint(1,invalid,0u)==NativePrefixAdmission::Invalid);
  Check(!fifo.Close(1,3,1));
  Check(fifo.Take()->payload==1u && fifo.Empty());
  Check(fifo.Begin(2));
  Check(fifo.Push({2,0,0,3,1},2u)==NativePrefixAdmission::Accepted);
  Check(fifo.PushCheckpoint(2,witnessed[0],0u)==NativePrefixAdmission::Accepted);
  Check(fifo.PushCheckpoint(2,witnessed[1],0u)==NativePrefixAdmission::Accepted);
  Check(fifo.Close(2,3,1));
  Check(fifo.Take()->payload==2u);
  Check(fifo.Take()->checkpoint==witnessed[0]);
  Check(fifo.Take()->checkpoint==witnessed[1] && fifo.Empty());
  Check(writes.RecordSubmittedBatch(1,witnessed,1));
  Check(!writes.CompletedWriteback(1,4,0xfffffffeu));
  Check(!writes.Observe(2));
  Check(!writes.CompletedWriteback(1,4,0));
  Check(writes.Observe(1));
  const auto completion=writes.CompletedWriteback(1,4,0xfffffffeu);
  Check(completion && *completion==witnessed[0] && completion->writeback->EncodedCursor()==0x2003u);
  Check(writes.CompletedWriteback(1,4,0)==witnessed[1]);
  Check(!writes.CompletedWriteback(1,4,2)); // label has no writeback evidence
  Check(!writes.CompletedWriteback(2,4,0) && !writes.CompletedWriteback(1,8,0));
  auto changed_write=witnessed;changed_write[0].writeback->cursor^=4u;
  Check(!writes.MatchesSubmittedPrefix(1,changed_write,3));
  changed_write=witnessed;changed_write[0].writeback->segment^=4u;
  Check(!writes.MatchesSubmittedPrefix(1,changed_write,3));
  changed_write=witnessed;changed_write[0].writeback->address=0xfffffffcu;
  Check(!ValidNativeSegmentBoundaries(changed_write,9,4));
  changed_write[0].writeback->address=0xfffffff8u;
  Check(ValidNativeSegmentBoundaries(changed_write,9,4));
  Check(writes.RecordSubmittedBatch(2,full,2));
  Check(!writes.CompletedWriteback(1,4,0)); // evicted completion is not authority
  auto bad=batch;bad[1].prefix=2;Check(!ValidNativeSegmentBoundaries(bad,9,4));
  bad=batch;bad[1].ticket=1;Check(!ValidNativeSegmentBoundaries(bad,9,4));
  bad=batch;bad[1].ticket=bad[0].ticket;Check(!ValidNativeSegmentBoundaries(bad,9,4));
  bad=batch;bad[1].device=8;Check(!ValidNativeSegmentBoundaries(bad,9,4));
  // Independent reference ledger: batches occupy one real signal, and
  // eviction is allowed only for previously observed completed records.
  struct Ref {uint64_t frame,signal;NativeSegmentBoundary b;};
  std::deque<Ref> ref;
  NativeSegmentCompletion actual;
  uint64_t frame=0,signal=0,done=0;
  uint32_t rng=0x740cdef9u,ticket=0xfffffff0u;
  auto next=[&](){rng=rng*1664525u+1013904223u;return rng>>8;};
  for(unsigned i=0;i<200000u;++i){
    const auto op=next()%4u;
    if(op==0u || op==1u){
      ++frame;
      std::vector<NativeSegmentBoundary> marks;
      const auto count=1u+next()%12u;
      for(uint32_t j=0;j<count;++j){marks.push_back({4,ticket,j+1u});ticket+=2u;}
      size_t available=NativeSegmentCompletion::Capacity-ref.size();
      for(const auto& record:ref)if(record.signal<=done)++available;else break;
      const bool expected=available>=marks.size();
      Check(actual.CanRecordBatch(frame,marks)==expected);
      Check(actual.RecordSubmittedBatch(frame,marks,signal+1u)==expected);
      if(expected){
        ++signal;
        while(ref.size()+marks.size()>NativeSegmentCompletion::Capacity)ref.pop_front();
        for(auto mark:marks)ref.push_back({frame,signal,mark});
      }
    } else if(op==2u){
      const auto observed=next()%2u?signal:signal+1u;
      const bool expected=observed>=done && observed<=signal;
      Check(actual.Observe(observed)==expected);if(expected)done=observed;
    } else if(!ref.empty()){
      const auto& record=ref[next()%ref.size()];
      Check(actual.Completed(record.frame,record.b.device,record.b.ticket)==(record.signal<=done));
      Check(!actual.Completed(record.frame,8,record.b.ticket));
    }
    Check(actual.LastSubmitted()==signal && actual.LastCompleted()==done);
    if(!ref.empty()){
      for(const auto* record:{&ref.front(),&ref.back()})
        Check(actual.Completed(record->frame,record->b.device,record->b.ticket)==(record->signal<=done));
    }
  }
  std::cout<<"200000 native segment ledger transitions, wraparound and batch completion tests passed\n";
}
