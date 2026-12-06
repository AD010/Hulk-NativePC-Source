#pragma once
#include "eor_original_vm_finite_decimal.h"
#include <array>
#include <cstdlib>
#include <string_view>

inline void TestOriginalVmFiniteDecimal(){
  using namespace hulk::eor::source_fields;using U=std::uint32_t;
  struct Ops{
    std::array<unsigned char,128> m{};
    U ReadByte(U a){return m.at(a);}
    U ReadHalf(U a){return ReadByte(a)*256u+ReadByte(a+1u);}
    void WriteByte(U a,U v){m.at(a)=static_cast<unsigned char>(v);}
    void WriteHalf(U a,U v){WriteByte(a,v>>8u);WriteByte(a+1u,v);}
  } ops;
  const auto check=[](bool b){if(!b)std::abort();};
  constexpr U rec=32u;
  struct Case{U exp,hi,lo,extra;std::int32_t pos,request;bool fixed,neg;std::int32_t final_pos;std::string_view text;};
  constexpr Case cases[]={{0x3ffe,0x80000000,0,0,0,17,false,false,0,"5"},
    {0x3ffe,0xffffffff,0xffffffff,0xffff,0,17,false,false,1,"1"},
    {0x3ffd,0x80000000,0,0,1,17,false,true,1,"25"},
    {0x3ffb,0xcccccccd,0,0,-2,3,true,true,-2,"1"},
    {0x3ffb,0xcccccccd,0,0,-3,3,true,true,0,"0"},
    {0x3ffe,0x80000000,0,0,1,40,false,false,1,"5"},
    {0x3ffc,0x80000000,0,0,0,2,false,false,0,"13"}};
  for(const auto& c:cases){
    ops.m.fill(0x7eu);ops.WriteByte(rec+2u,c.neg?45u:32u);
    check(ExtractOriginalVmScaledDecimal(c.exp,c.hi,c.lo,c.extra,c.pos,c.request,c.fixed,c.neg,rec,ops));
    check(std::bit_cast<std::int16_t>(static_cast<std::uint16_t>(ops.ReadHalf(rec)))==c.final_pos);
    check(ops.ReadByte(rec+2u)==(c.neg?45u:32u)&&ops.ReadByte(rec+3u)==c.text.size());
    for(U i=0;i<c.text.size();++i)check(ops.ReadByte(rec+4u+i)==static_cast<unsigned char>(c.text[i]));
    check(!ops.ReadByte(rec+4u+static_cast<U>(c.text.size()))&&ops.ReadByte(rec-1u)==0x7eu&&ops.ReadByte(rec+26u)==0x7eu);
  }
  const auto before=ops.m;
  check(!ExtractOriginalVmScaledDecimal(0x4000u,0x80000000u,0,0,0,17,false,false,rec,ops)&&ops.m==before);
  check(!ExtractOriginalVmScaledDecimal(0x3ffeu,0x80000000u,0,0,0,0,false,false,rec,ops)&&ops.m==before);
}
