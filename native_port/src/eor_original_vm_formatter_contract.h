#pragma once
#include <array>
#include <bit>
#include <cstdint>

namespace hulk::eor::source_fields {
// Verified typed arguments to the USA bounded CRT formatter. The lower
// formatter is an explicit dependency, not implemented by this contract.
struct OriginalVmFormatCall {
  std::uint32_t literal=0;
  std::array<std::uint64_t,4> args{};
  std::uint32_t count=0;
};
template<class Ops> bool BuildOriginalVmFormatCall(std::uint32_t method,std::uint32_t value,OriginalVmFormatCall& call,Ops& ops){
  call={};std::uint32_t offset=12u;
  switch(method){
    case 0x826b3230u:call.literal=0x82063434u;call.count=1u;call.args[0]=ops.ReadWord(value+12u);return true;
    case 0x826c6c98u:call.literal=0x820729e8u;call.count=1u;call.args[0]=ops.ReadWord(value+12u);return true;
    case 0x826b2cd0u:call.literal=0x82072610u;call.count=1u;break;
    case 0x826c4180u:call.literal=0x820729a8u;call.count=3u;break;
    case 0x826edff8u:call.literal=0x82073640u;call.count=4u;offset=16u;break;
    default:return false;
  }
  for(auto i=call.count;i;--i)call.args[i-1u]=std::bit_cast<std::uint64_t>(static_cast<double>(std::bit_cast<float>(ops.ReadWord(value+offset+4u*(i-1u)))));
  return true;
}
// 8273D2A8 local stream fields +0/+4/+8/+12. Lower callbacks own all
// additional CRT state and the invalid-parameter/overflow semantics.
struct OriginalVmFormatStream {
  std::uint32_t cursor,remaining,base,flags;
};
template<class Ops> std::int32_t FormatOriginalVmBounded(std::uint32_t buffer,std::uint32_t capacity,const OriginalVmFormatCall& call,Ops& ops){
  if(!call.literal||(!buffer&&capacity)){ops.VmFormatInvalidParameter(22u);return -1;}
  OriginalVmFormatStream stream{buffer,capacity>0x7fffffffu?0x7fffffffu:capacity,buffer,66u};
  const auto result=ops.VmFormatStream(stream,call);
  if(buffer){--stream.remaining;
    if(!(stream.remaining&0x80000000u))ops.WriteByte(stream.cursor,0u);
    else ops.VmFormatOverflowTerminator(stream);
  }
  return result;
}
} // namespace hulk::eor::source_fields
