#pragma once
#include "eor_original_vm_formatter_contract.h"
#include "eor_original_vm_formatter_stream.h"

namespace hulk::eor::source_fields {
// Integer subset of USA 82740BE0, for the two verified VM literals.
// Scratch: 16 bytes of stream state, one count word; no overlap with output.
// 82741434..82741524 generates digits from unsigned magnitude, and
// 82741534..827416e4 applies sign/padding and emits. No general CRT claim.
template<class Ops> bool EmitOriginalVmIntegerLiteral(const OriginalVmFormatCall& call,
    std::uint32_t stream,std::uint32_t count,Ops& ops){
  if(call.count!=1u||(call.literal!=0x82063434u&&call.literal!=0x820729e8u))return false;
  ops.WriteWord(count,0u);
  const bool hex=call.literal==0x820729e8u;
  const auto word=static_cast<std::uint32_t>(call.args[0]);
  const bool negative=!hex&&(word&0x80000000u);
  auto magnitude=negative?0u-word:word;
  std::array<std::uint32_t,10> digits{};std::uint32_t n=0;
  const auto base=hex?16u:10u;
  do{const auto d=magnitude%base;digits[n++]=d<10u?48u+d:87u+d;magnitude/=base;}while(magnitude);
  const auto put=[&](std::uint32_t c){EmitOriginalVmFormatByte(c,stream,count,ops);return ops.ReadWord(count)!=0xffffffffu;};
  if(hex){for(char c:std::array<char,6>{'c','r','c','[','0','x'})if(!put(static_cast<unsigned char>(c)))return true;
    for(auto i=n;i<8u;++i)if(!put(48u))return true;
  }else if(negative&&!put(45u))return true;
  while(n)if(!put(digits[--n]))return true;
  if(hex)put(93u);
  return true;
}
// Connect only those two literals to the recovered bounded stream wrapper.
// Unknown format calls return false, without writing output or scratch.
// Ops provides the existing address-space word/byte access and errno slot.
template<class Ops> bool FormatOriginalVmIntegerLiteral(std::uint32_t buffer,std::uint32_t capacity,
    const OriginalVmFormatCall& call,std::uint32_t scratch,std::int32_t& result,Ops& ops){
  if(call.count!=1u||(call.literal!=0x82063434u&&call.literal!=0x820729e8u))return false;
  struct Adapter{
    Ops& ops;std::uint32_t scratch;
    void WriteByte(std::uint32_t a,std::uint32_t v){ops.WriteByte(a,v);}
    void VmFormatInvalidParameter(std::uint32_t e){ops.WriteWord(ops.VmFormatErrnoAddress(),e);}
    void Save(const OriginalVmFormatStream& s){ops.WriteWord(scratch,s.cursor);ops.WriteWord(scratch+4u,s.remaining);ops.WriteWord(scratch+8u,s.base);ops.WriteWord(scratch+12u,s.flags);}
    void Load(OriginalVmFormatStream& s){s={ops.ReadWord(scratch),ops.ReadWord(scratch+4u),ops.ReadWord(scratch+8u),ops.ReadWord(scratch+12u)};}
    std::int32_t VmFormatStream(OriginalVmFormatStream& s,const OriginalVmFormatCall& c){Save(s);EmitOriginalVmIntegerLiteral(c,scratch,scratch+16u,ops);Load(s);return std::bit_cast<std::int32_t>(ops.ReadWord(scratch+16u));}
    void VmFormatOverflowTerminator(OriginalVmFormatStream& s){Save(s);OriginalVmStringOverflow(scratch,ops);Load(s);}
  } adapter{ops,scratch};
  result=FormatOriginalVmBounded(buffer,capacity,call,adapter);return true;
}
} // namespace hulk::eor::source_fields
