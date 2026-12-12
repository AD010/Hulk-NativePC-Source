#include "../native_port/src/eor_native_guest_signal_service.h"
#include <array>
#include <cassert>
#include <cstdint>
#include <utility>
#include <vector>

using namespace hulk::eor::gpu;

struct Counts {
  uint32_t Total_A=0,Total_B=0,ZPass_A=0,ZPass_B=0;
  uint32_t ZFail_A=0,ZFail_B=0,StencilFail_A=0,StencilFail_B=0;
};

int main() {
  constexpr uint32_t word=0x11223344u;
  constexpr std::array<uint32_t,4> expected{
      0x11223344u,0x22114433u,0x44332211u,0x33441122u};
  for(uint32_t mode=0;mode<4;++mode) {
    assert(NativeGuestWordForHost(word,mode)==expected[mode]);
    uint32_t stored_address=UINT32_MAX,stored_value=0;
    StoreNativeGuestWord(0x100u+mode,word,[&](uint32_t a,uint32_t v) {
      stored_address=a;stored_value=v;
    });
    assert(stored_address==0x100u);
    assert(stored_value==expected[mode]);
    assert(LoadNativeGuestWord(0x100u+mode,[&](uint32_t a) {
      assert(a==0x100u);return stored_value;
    })==word);
  }

  std::vector<uint32_t> order;
  const std::array<uint32_t,4> regs{0,0xffff0000u,0x00ff00ffu,0x01010101u};
  uint32_t rmw_written=0;
  DeliverNativeGuestRegisterRmw(0xc0000001u,2u,3u,
      [&](uint32_t r){order.push_back(r);return regs[r];},
      [&](uint32_t r,uint32_t v){order.push_back(0x80000000u|r);rmw_written=v;});
  assert((order==std::vector<uint32_t>{1u,2u,3u,0x80000001u}));
  assert(rmw_written==0x01ff0101u);

  order.clear();
  uint32_t reg_store_address=0,reg_store_value=0;
  DeliverNativeGuestRegisterWord(7u,0x201u,
      [&](uint32_t r){order.push_back(r);return word;},
      [&](uint32_t a,uint32_t v){order.push_back(0x80000000u);reg_store_address=a;reg_store_value=v;});
  assert((order==std::vector<uint32_t>{7u,0x80000000u}));
  assert(reg_store_address==0x200u && reg_store_value==expected[1]);

  std::vector<uint32_t> memory_order;
  uint32_t next_word=0;
  DeliverNativeGuestMemoryWords(0x300u,3u,
      [&]{memory_order.push_back(0x10000000u+next_word);return ++next_word;},
      [&](uint32_t a,uint32_t v){memory_order.push_back(a);memory_order.push_back(v);});
  assert((memory_order==std::vector<uint32_t>{
      0x10000000u,0x300u,0x01000000u,
      0x10000001u,0x304u,0x02000000u,
      0x10000002u,0x308u,0x03000000u}));

  assert(!NativeGuestCompare(0u,0x50u,0xffu,0x50u));
  assert(NativeGuestCompare(1u,0x40u,0xffu,0x50u));
  assert(NativeGuestCompare(2u,0x50u,0xffu,0x50u));
  assert(NativeGuestCompare(3u,0x50u,0xffu,0x50u));
  assert(NativeGuestCompare(4u,0x51u,0xffu,0x50u));
  assert(NativeGuestCompare(5u,0x60u,0xffu,0x50u));
  assert(NativeGuestCompare(6u,0x60u,0xffu,0x50u));
  assert(NativeGuestCompare(7u,0u,0u,UINT32_MAX));

  uint32_t reads=0,barriers=0;
  const bool register_ready=PollNativeGuestWait(3u,9u,0x50u,0xffu,9u,
      [&](uint32_t r){assert(r==9u);return ++reads==1u?0u:0x50u;},
      [&](uint32_t){assert(false);return 0u;},
      [&]{++barriers;});
  assert(register_ready && reads==2u && barriers==1u);

  uint32_t loaded_address=0;
  const bool memory_ready=PollNativeGuestWait(0x13u,0x205u,0x50u,0xffu,9u,
      [&](uint32_t){assert(false);return 0u;},
      [&](uint32_t a){loaded_address=a;return 0x50u;},
      [&]{assert(false);});
  assert(memory_ready && loaded_address==0x204u);

  uint32_t conditional_address=0,conditional_value=0;
  DeliverNativeGuestConditionalWord({0x113u,0x205u,0x50u,0xffu,0x303u,word},
      [&](uint32_t){assert(false);return 0u;},
      [&](uint32_t a){assert(a==0x204u);return 0x50u;},
      [&](uint32_t,uint32_t){assert(false);},
      [&](uint32_t a,uint32_t v){conditional_address=a;conditional_value=v;});
  assert(conditional_address==0x300u && conditional_value==expected[3]);

  uint32_t conditional_register=0,conditional_register_value=0;
  DeliverNativeGuestConditionalWord({3u,4u,0x50u,0xffu,0x45u,word},
      [&](uint32_t r){assert(r==4u);return 0x50u;},
      [&](uint32_t){assert(false);return 0u;},
      [&](uint32_t r,uint32_t v){conditional_register=r;conditional_register_value=v;},
      [&](uint32_t,uint32_t){assert(false);});
  assert(conditional_register==0x45u && conditional_register_value==word);

  uint32_t initiator=0;
  assert(ImportNativeGuestEventFlag(1u,[]{return 0xdeadbeefu;},
      [&](uint32_t v){initiator=v;}));
  assert(initiator==0x2fu);
  assert(!ImportNativeGuestEventFlag(2u,[]{return 0xffffffffu;},
      [&](uint32_t){assert(false);}));

  std::vector<uint32_t> completion_order;
  uint32_t completion_address=0,completion_value=0;
  DeliverNativeGuestCompletionWord({0x8000002au,0x401u,7u},
      [&](uint32_t v){assert(v==0x2au);completion_order.push_back(1u);},
      [&]{completion_order.push_back(2u);return word;},
      [&](uint32_t a,uint32_t v){completion_address=a;completion_value=v;completion_order.push_back(3u);});
  assert((completion_order==std::vector<uint32_t>{1u,2u,3u}));
  assert(completion_address==0x400u && completion_value==expected[1]);
  completion_order.clear();
  DeliverNativeGuestCompletionWord({0x3fu,0x402u,word},
      [&](uint32_t v){assert(v==0x3fu);completion_order.push_back(1u);},
      [&]()->uint32_t{assert(false);return 0u;},
      [&](uint32_t a,uint32_t v){assert(a==0x400u&&v==expected[2]);completion_order.push_back(2u);});
  assert((completion_order==std::vector<uint32_t>{1u,2u}));

  std::vector<std::pair<uint32_t,uint32_t>> interrupts;
  DeliverNativeGuestInterruptMask(0x2du,[&](uint32_t source,uint32_t cpu) {
    interrupts.emplace_back(source,cpu);
  });
  assert((interrupts==std::vector<std::pair<uint32_t,uint32_t>>{
      {1u,0u},{1u,2u},{1u,3u},{1u,5u}}));

  uint32_t polls=0,long_waits=0,short_waits=0,running_checks=0;
  const bool completed=RunNativeGuestWait(0x100u,
      [&]{return ++polls==4u;},
      [&]{++long_waits;},
      [&]{++short_waits;},
      [&]{++running_checks;return true;});
  assert(completed && polls==4u && long_waits==3u &&
         short_waits==0u && running_checks==3u);
  polls=long_waits=short_waits=running_checks=0;
  const bool cancelled=RunNativeGuestWait(1u,
      [&]{++polls;return false;},
      [&]{++long_waits;},
      [&]{++short_waits;},
      [&]{++running_checks;return false;});
  assert(!cancelled && polls==1u && short_waits==1u &&
         long_waits==0u && running_checks==1u);

  constexpr uintptr_t physical_base=0x100000000ull;
  const auto packet=NativeGuestExecutedPacketAddress(
      physical_base,physical_base+0x1000u,64u,0u);
  assert(packet && *packet==0x1030u);
  assert(!NativeGuestExecutedPacketAddress(
      physical_base,physical_base+0x1001u,64u,0u));

  assert(NativeGuestConstantRegister(0u)==0x4000u);
  assert(NativeGuestConstantRegister(0x00010007u)==0x4807u);
  assert(!NativeGuestConstantRegister(0x00050000u));
  const auto constant=DecodeNativeGuestConstantLoad(
      0x40001000u,0x00020005u,3u);
  assert(constant && constant->address==0x1000u &&
         constant->first_register==0x4905u && constant->words==3u);
  assert(!DecodeNativeGuestConstantLoad(0x3ffffff0u,0u,8u));

  const auto shader=DecodeNativeGuestShaderPointer(0x00002001u,4u);
  assert(shader && shader->stage==1u &&
         shader->address==0x2000u && shader->words==4u);
  assert(!DecodeNativeGuestShaderPointer(0x00002002u,4u));
  assert(!DecodeNativeGuestShaderPointer(0x00002000u,0x00010004u));

  uint32_t draw_remaining=2u,draw_base=0,draw_size=0,next_count=0;
  assert(ImportNativeGuestDrawRegisters(0u,draw_remaining,
      [&]{return ++next_count==1u?0x100u:0x200u;},
      [&](uint32_t v){draw_base=v;},
      [&](uint32_t v){draw_size=v;}));
  assert(draw_remaining==0u && draw_base==0x100u &&
         draw_size==0x200u && next_count==2u);
  assert(ImportNativeGuestDrawRegisters(1u,draw_remaining,
      [&]()->uint32_t{assert(false);return 0u;},
      [&](uint32_t){assert(false);},[&](uint32_t){assert(false);}));

  alignas(4) const std::array<uint8_t,16> ring{
      0,1,2,3,4,5,6,7,8,9,10,11,0x11,0x22,0x33,0x44};
  std::array<uint32_t,2> immediate{};
  assert(VisitNativeGuestImmediateWords(ring.data(),ring.size(),12u,8u,2u,
      [&](const uint32_t* words,size_t n) {
        assert(words && n==2u);
        immediate={words[0],words[1]};
      }));
  assert(immediate[0]==0x44332211u && immediate[1]==0x07060504u);

  Counts counts{};
  counts.ZPass_A=0xedfeffffu;
  bool resolved=false;
  assert(TryDeliverNativeGuestOcclusion(&counts,0x500u,
      [&](uint32_t address,uint64_t* out) {
        assert(address==0x500u);resolved=true;*out=0x123456789ull;return true;
      }));
  assert(resolved && counts.Total_A==UINT32_MAX &&
         counts.Total_B==0u && counts.ZPass_A==UINT32_MAX &&
         counts.ZPass_B==0u && counts.ZFail_A==0u &&
         counts.StencilFail_B==0u);
  Counts unresolved{};
  unresolved.ZPass_B=0xedfeffffu;
  assert(!TryDeliverNativeGuestOcclusion(&unresolved,0x500u,
      [&](uint32_t,uint64_t*){return false;}));
  assert(unresolved.ZPass_B==0xedfeffffu);

  return 0;
}
