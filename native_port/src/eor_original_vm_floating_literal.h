#pragma once
#include "eor_original_vm_fixed_formatter.h"
#include "eor_original_vm_formatter_contract.h"
#include "eor_original_vm_formatter_stream.h"

namespace hulk::eor::source_fields {
// The three actual VM floating literals, not a general printf parser.
// Output stream uses 20 bytes, fixed formatter scratch 86 bytes and
// per-component buffer 320 bytes (426 disjoint writable scratch bytes).
// Ops supplies the recovered fixed formatter's memory and locale contract.
// Accept binary64 arguments; original VM wrappers promote binary32.
template<class Ops> bool FormatOriginalVmFloatingLiteral(std::uint32_t buffer,std::uint32_t capacity,
    const OriginalVmFormatCall& call,std::uint32_t scratch,std::int32_t& result,Ops& ops){
  const bool scalar=call.literal==0x82072610u&&call.count==1u;
  const bool three=call.literal==0x820729a8u&&call.count==3u;
  const bool four=call.literal==0x82073640u&&call.count==4u;
  if(!scalar&&!three&&!four)return false;
  struct Adapter{
    Ops& ops;std::uint32_t scratch;bool ok=true;
    void WriteByte(std::uint32_t a,std::uint32_t v){ops.WriteByte(a,v);}
    void VmFormatInvalidParameter(std::uint32_t e){ops.WriteWord(ops.VmFormatErrnoAddress(),e);ops.VmFormatInvalidParameter();}
    void Save(const OriginalVmFormatStream& s){ops.WriteWord(scratch,s.cursor);ops.WriteWord(scratch+4u,s.remaining);ops.WriteWord(scratch+8u,s.base);ops.WriteWord(scratch+12u,s.flags);}
    void Load(OriginalVmFormatStream& s){s={ops.ReadWord(scratch),ops.ReadWord(scratch+4u),ops.ReadWord(scratch+8u),ops.ReadWord(scratch+12u)};}
    std::int32_t VmFormatStream(OriginalVmFormatStream& s,const OriginalVmFormatCall& c){
      Save(s);const auto count=scratch+16u,component=scratch+106u;ops.WriteWord(count,0u);
      const auto put=[&](std::uint32_t v){EmitOriginalVmFormatByte(v,scratch,count,ops);return ops.ReadWord(count)!=0xffffffffu;};
      const bool vector=c.count!=1u;
      bool active=!vector||put(91u);
      for(std::uint32_t i=0;active&&i<c.count;++i){
        if(i&&(!put(44u)||!put(32u)))break;
        if(!FormatOriginalVmFixedBinary64(c.args[i],component,320u,vector?2:3,scratch+20u,ops)){
          ok=false;ops.WriteWord(count,0xffffffffu);break;
        }
        std::uint32_t length=0;while(length<320u&&ops.ReadByte(component+length))++length;
        if(length==320u){ok=false;ops.WriteWord(count,0xffffffffu);break;}
        EmitOriginalVmFormatSpan(component,length,scratch,count,ops);active=ops.ReadWord(count)!=0xffffffffu;
      }
      if(vector&&ops.ReadWord(count)!=0xffffffffu)put(93u);
      Load(s);return std::bit_cast<std::int32_t>(ops.ReadWord(count));
    }
    void VmFormatOverflowTerminator(OriginalVmFormatStream& s){Save(s);OriginalVmStringOverflow(scratch,ops);Load(s);}
  } adapter{ops,scratch};
  result=FormatOriginalVmBounded(buffer,capacity,call,adapter);return adapter.ok;
}
} // namespace hulk::eor::source_fields
