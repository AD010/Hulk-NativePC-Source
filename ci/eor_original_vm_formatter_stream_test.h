#pragma once
#include "eor_original_vm_formatter_stream.h"
#include "eor_original_vm_formatter_contract.h"
#include <array>
#include <cstdlib>

inline void TestOriginalVmFormatterStream(){
  using namespace hulk::eor::source_fields;using U=std::uint32_t;
  struct Ops{
    std::array<unsigned char,1024> mem{};
    static void Check(bool b){if(!b)std::abort();}
    U ReadByte(U p){Check(p<mem.size());return mem[p];}
    U ReadHalf(U p){return (ReadByte(p)<<8u)|ReadByte(p+1u);}
    U ReadWord(U p){return (ReadHalf(p)<<16u)|ReadHalf(p+2u);}
    void WriteByte(U p,U v){Check(p<mem.size());mem[p]=static_cast<unsigned char>(v);}
    void WriteHalf(U p,U v){WriteByte(p,v>>8u);WriteByte(p+1u,v);}
    void WriteWord(U p,U v){WriteHalf(p,v>>16u);WriteHalf(p+2u,v);}
    U VmFormatErrnoAddress(){return 0x40u;}
    void VmFormatInvalidParameter(U e){WriteWord(VmFormatErrnoAddress(),e);}
    void Save(OriginalVmFormatStream& s){WriteWord(0x80u,s.cursor);WriteWord(0x84u,s.remaining);WriteWord(0x88u,s.base);WriteWord(0x8cu,s.flags);}
    void Load(OriginalVmFormatStream& s){s={ReadWord(0x80u),ReadWord(0x84u),ReadWord(0x88u),ReadWord(0x8cu)};}
    // Fixture renderer emits a fixed span, not the unrecovered CRT parser.
    std::int32_t VmFormatStream(OriginalVmFormatStream& s,const OriginalVmFormatCall&){
      Save(s);WriteWord(0xa0u,0u);EmitOriginalVmFormatSpan(0x100u,5u,0x80u,0xa0u,*this);Load(s);
      const auto n=ReadWord(0xa0u);return n==0xffffffffu?-1:static_cast<std::int32_t>(n);
    }
    void VmFormatOverflowTerminator(OriginalVmFormatStream& s){Save(s);OriginalVmStringOverflow(0x80u,*this);Load(s);}
  } ops;
  const auto check=Ops::Check;
  constexpr U dst=0x200u,stream=0x80u,count=0xa0u,cursor=0xb0u;
  for(U i=0;i<5u;++i)ops.WriteByte(0x100u+i,'A'+i);
  OriginalVmFormatCall call;call.literal=0x82063434u;
  for(U capacity=0;capacity<=8u;++capacity){
    for(U i=0;i<10u;++i)ops.WriteByte(dst-1u+i,0x7eu);
    ops.WriteWord(0x40u,0u);
    check(FormatOriginalVmBounded(dst,capacity,call,ops)==(capacity<5u?-1:5));
    for(U i=0;i<capacity&&i<5u;++i)check(ops.ReadByte(dst+i)=='A'+i);
    if(capacity>5u)check(!ops.ReadByte(dst+5u));
    check(ops.ReadByte(dst-1u)==0x7eu&&ops.ReadByte(dst+capacity)==0x7eu);
    check(ops.ReadWord(0x40u)==(capacity<=5u?34u:0u));
    check((ops.ReadWord(stream+12u)&32u)==(capacity<=5u?32u:0u));
  }
  ops.WriteWord(0x40u,0u);check(FormatOriginalVmBounded(0u,0u,call,ops)==5&&!ops.ReadWord(0x40u));
  check(FormatOriginalVmBounded(0u,1u,call,ops)==-1&&ops.ReadWord(0x40u)==22u);
  OriginalVmFormatStream state{dst,2u,dst,66u};ops.Save(state);ops.WriteWord(count,0u);
  RepeatOriginalVmFormatByte(0x141u,4u,stream,count,ops);
  check(ops.ReadByte(dst)=='A'&&ops.ReadByte(dst+1u)=='A'&&ops.ReadWord(count)==0xffffffffu&&ops.ReadWord(stream)==dst+2u);
  check(ops.ReadWord(stream+4u)==0xffffffffu&&ops.ReadWord(stream+12u)==98u);
  state={0u,0u,0u,66u};ops.Save(state);ops.WriteWord(count,7u);
  EmitOriginalVmFormatSpan(0xffffffffu,0xffffffffu,stream,count,ops);check(ops.ReadWord(count)==6u);
  RepeatOriginalVmFormatByte(0u,3u,stream,count,ops);check(ops.ReadWord(count)==9u&&!ops.ReadWord(stream+4u));
  for(U misalign=0;misalign<8u;++misalign){
    const U p=0x300u+misalign,next=((p+7u)&~7u)+8u;
    ops.WriteWord(next-8u,0x01234567u);ops.WriteWord(next-4u,0x89abcdefu);
    ops.WriteWord(cursor,p);check(TakeOriginalVmFormatArgWord(cursor,ops)==0x89abcdefu&&ops.ReadWord(cursor)==next);
    ops.WriteWord(cursor,p);check(TakeOriginalVmFormatArgDouble(cursor,ops)==0x0123456789abcdefull&&ops.ReadWord(cursor)==next);
    ops.WriteWord(cursor,p);check(TakeOriginalVmFormatArgHalf(cursor,ops)==0xcdefu&&ops.ReadWord(cursor)==next);
  }
}
