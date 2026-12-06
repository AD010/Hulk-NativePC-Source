#pragma once
#include "eor_original_vm_formatter_contract.h"
#include <cstdlib>
#include <map>
#include <vector>

inline void TestOriginalVmFormatterContract(){
  using namespace hulk::eor::source_fields;using U=std::uint32_t;
  struct Ops{
    std::map<U,U> m;std::vector<U> reads,events;U consume=0;std::int32_t result=0;
    U ReadWord(U p){reads.push_back(p);return m.at(p);}
    void WriteByte(U p,U v){events.insert(events.end(),{1u,p,v});}
    void VmFormatInvalidParameter(U e){events.insert(events.end(),{2u,e});}
    std::int32_t VmFormatStream(OriginalVmFormatStream& s,const OriginalVmFormatCall& c){events.insert(events.end(),{3u,s.cursor,s.remaining,s.base,s.flags,c.literal});s.cursor+=consume;s.remaining-=consume;return result;}
    void VmFormatOverflowTerminator(OriginalVmFormatStream& s){events.insert(events.end(),{4u,s.cursor,s.remaining,s.base,s.flags});}
  } ops;
  const auto check=[](bool ok){if(!ok)std::abort();};
  constexpr U p=0x1000u,b=0x2000u;
  ops.m={{p+12u,0xffffffffu},{p+16u,0x80000000u},{p+20u,0x3f800000u},{p+24u,0xc0000000u},{p+28u,0x3f000000u}};
  OriginalVmFormatCall call;
  check(BuildOriginalVmFormatCall(0x826b3230u,p,call,ops)&&call.literal==0x82063434u&&call.count==1u&&call.args[0]==0xffffffffu);
  check(BuildOriginalVmFormatCall(0x826c6c98u,p,call,ops)&&call.literal==0x820729e8u&&call.args[0]==0xffffffffu);
  ops.m[p+12u]=0x3f000000u;ops.reads.clear();
  check(BuildOriginalVmFormatCall(0x826b2cd0u,p,call,ops)&&call.literal==0x82072610u&&call.args[0]==0x3fe0000000000000ull);
  ops.reads.clear();check(BuildOriginalVmFormatCall(0x826c4180u,p,call,ops)&&call.literal==0x820729a8u&&call.count==3u);
  check((ops.reads==std::vector<U>{p+20u,p+16u,p+12u})&&call.args[1]==0x8000000000000000ull);
  ops.reads.clear();check(BuildOriginalVmFormatCall(0x826edff8u,p,call,ops)&&call.literal==0x82073640u&&call.count==4u);
  check((ops.reads==std::vector<U>{p+28u,p+24u,p+20u,p+16u})&&call.args[2]==0xc000000000000000ull);
  check(!BuildOriginalVmFormatCall(0u,p,call,ops)&&!call.literal);
  check(FormatOriginalVmBounded(b,4u,call,ops)==-1&&(ops.events==std::vector<U>{2u,22u}));
  call.literal=0x82063434u;
  ops.events.clear();check(FormatOriginalVmBounded(0u,1u,call,ops)==-1&&(ops.events==std::vector<U>{2u,22u}));
  ops.events.clear();ops.result=17;check(FormatOriginalVmBounded(0u,0u,call,ops)==17&&(ops.events==std::vector<U>{3u,0u,0u,0u,66u,call.literal}));
  ops.events.clear();ops.consume=3u;check(FormatOriginalVmBounded(b,4u,call,ops)==17&&(ops.events==std::vector<U>{3u,b,4u,b,66u,call.literal,1u,b+3u,0u}));
  ops.events.clear();ops.consume=4u;ops.result=-1;check(FormatOriginalVmBounded(b,4u,call,ops)==-1&&(ops.events==std::vector<U>{3u,b,4u,b,66u,call.literal,4u,b+4u,0xffffffffu,b,66u}));
  ops.events.clear();ops.consume=0u;check(FormatOriginalVmBounded(b,0u,call,ops)==-1&&(ops.events==std::vector<U>{3u,b,0u,b,66u,call.literal,4u,b,0xffffffffu,b,66u}));
  ops.events.clear();check(FormatOriginalVmBounded(b,0xffffffffu,call,ops)==-1&&(ops.events==std::vector<U>{3u,b,0x7fffffffu,b,66u,call.literal,1u,b,0u}));
}
