#pragma once
#include "eor_original_vm_integer_formatter.h"
#include <array>
#include <cstdlib>
#include <string_view>

inline void TestOriginalVmIntegerFormatter(){
  using namespace hulk::eor::source_fields;using U=std::uint32_t;
  struct Ops{
    std::array<unsigned char,512> mem{};
    U ReadWord(U p){U v=0;for(U i=0;i<4u;++i)v=(v<<8u)|mem.at(p+i);return v;}
    void WriteByte(U p,U v){mem.at(p)=static_cast<unsigned char>(v);}
    void WriteWord(U p,U v){for(U i=0;i<4u;++i)WriteByte(p+i,v>>(24u-8u*i));}
    U VmFormatErrnoAddress(){return 0x20u;}
  } ops;
  const auto check=[](bool b){if(!b)std::abort();};
  struct Case{U literal,word;std::string_view text;};
  constexpr Case cases[]={{0x82063434u,0u,"0"},{0x82063434u,0xffffffffu,"-1"},{0x82063434u,0x80000000u,"-2147483648"},{0x82063434u,0x7fffffffu,"2147483647"},{0x820729e8u,0u,"crc[0x00000000]"},{0x820729e8u,0xffffffffu,"crc[0xffffffff]"},{0x820729e8u,0x1234abcdu,"crc[0x1234abcd]"}};
  for(const auto& c:cases){
    const U size=static_cast<U>(c.text.size());OriginalVmFormatCall call{c.literal,{c.word},1u};
    for(U cap=0;cap<=size+2u;++cap){
      ops.mem.fill(0x7eu);ops.WriteWord(0x20u,0u);std::int32_t ret=99;
      check(FormatOriginalVmIntegerLiteral(0x100u,cap,call,0x80u,ret,ops));
      check(ret==(cap<size?-1:static_cast<std::int32_t>(size)));
      for(U i=0;i<cap&&i<size;++i)check(ops.mem[0x100u+i]==static_cast<unsigned char>(c.text[i]));
      if(cap>size)check(!ops.mem[0x100u+size]);
      check(ops.mem[0xffu]==0x7eu&&ops.mem[0x100u+cap]==0x7eu);
      check(ops.ReadWord(0x20u)==(cap<=size?34u:0u));
    }
    std::int32_t ret=99;ops.WriteWord(0x20u,0u);
    check(FormatOriginalVmIntegerLiteral(0u,0u,call,0x80u,ret,ops)&&ret==static_cast<std::int32_t>(size)&&!ops.ReadWord(0x20u));
    check(FormatOriginalVmIntegerLiteral(0u,1u,call,0x80u,ret,ops)&&ret==-1&&ops.ReadWord(0x20u)==22u);
  }
  OriginalVmFormatCall unsupported{0x82072610u,{0u},1u};std::int32_t ret=99;const auto before=ops.mem;
  check(!FormatOriginalVmIntegerLiteral(0x100u,16u,unsupported,0x80u,ret,ops)&&ret==99&&ops.mem==before);
}
