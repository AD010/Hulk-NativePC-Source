#pragma once
#include "eor_original_vm_extended_decimal.h"
#include <array>
#include <cstdlib>
#include <string_view>

inline void TestOriginalVmExtendedDecimal(){
  using namespace hulk::eor::source_fields;using U=std::uint32_t;using Q=std::uint64_t;
  struct Ops{
    std::array<unsigned char,128> m{};
    U ReadByte(U a){return m.at(a);}
    U ReadHalf(U a){return (ReadByte(a)<<8u)|ReadByte(a+1u);}
    U ReadWord(U a){return (ReadHalf(a)<<16u)|ReadHalf(a+2u);}
    void WriteByte(U a,U v){m.at(a)=static_cast<unsigned char>(v);}
    void WriteHalf(U a,U v){WriteByte(a,v>>8u);WriteByte(a+1u,v);}
    void WriteWord(U a,U v){WriteHalf(a,v>>16u);WriteHalf(a+2u,v);}
    void CopyVmFormatSpecial(U d,U n,U p){
      const std::string_view s=p==0x8207f98cu?"1#QNAN":p==0x8207f994u?"1#INF":p==0x8207f99cu?"1#IND":p==0x8207f9a4u?"1#SNAN":"";
      if(n!=22u||s.empty())std::abort();
      for(U i=0;i<s.size();++i)WriteByte(d+i,static_cast<unsigned char>(s[i]));
      WriteByte(d+static_cast<U>(s.size()),0u);
    }
  } ops;
  const auto check=[](bool b){if(!b)std::abort();};
  struct Case{Q bits;U exponent,hi,lo;bool special;std::string_view text;};
  constexpr Case cases[]={
    {0u,0u,0u,0u,true,"0"},{0x8000000000000000ull,0x8000u,0u,0u,true,"0"},
    {1u,0x3bcdu,0x80000000u,0u,false,""},
    {0x000fffffffffffffull,0x3c00u,0xffffffffu,0xfffff000u,false,""},
    {0x0010000000000000ull,0x3c01u,0x80000000u,0u,false,""},
    {0x3ff0000000000000ull,0x3fffu,0x80000000u,0u,false,""},
    {0xbff8000000000000ull,0xbfffu,0xc0000000u,0u,false,""},
    {0x7fefffffffffffffull,0x43feu,0xffffffffu,0xfffff800u,false,""},
    {0x7ff0000000000000ull,0x7fffu,0x80000000u,0u,true,"1#INF"},
    {0xfff0000000000000ull,0xffffu,0x80000000u,0u,true,"1#INF"},
    {0x7ff8000000000000ull,0x7fffu,0xc0000000u,0u,true,"1#QNAN"},
    {0xfff8000000000000ull,0xffffu,0xc0000000u,0u,true,"1#IND"},
    {0x7ff0000000000001ull,0x7fffu,0x80000000u,0x800u,true,"1#SNAN"}};
  for(const auto& c:cases){
    ops.m.fill(0x7eu);ops.WriteWord(0,static_cast<U>(c.bits>>32u));ops.WriteWord(4,static_cast<U>(c.bits));
    ExtendOriginalVmBinary64(32u,0u,ops);
    check(ops.ReadHalf(32u)==c.exponent&&ops.ReadWord(34u)==c.hi&&ops.ReadWord(38u)==c.lo);
    check(ops.ReadByte(31u)==0x7eu&&ops.ReadByte(42u)==0x7eu);
    const auto before=ops.m;U result=99u;
    check(BuildOriginalVmSpecialDigits(32u,64u,result,ops)==c.special);
    if(!c.special){check(ops.m==before&&result==99u);continue;}
    const bool zero=(c.exponent&0x7fffu)==0u;
    check(result==(zero?1u:0u)&&ops.ReadHalf(64u)==(zero?0u:1u));
    check(ops.ReadByte(66u)==((c.exponent&0x8000u)?45u:32u)&&ops.ReadByte(67u)==c.text.size());
    for(U i=0;i<c.text.size();++i)check(ops.ReadByte(68u+i)==static_cast<unsigned char>(c.text[i]));
    check(!ops.ReadByte(68u+static_cast<U>(c.text.size()))&&ops.ReadByte(63u)==0x7eu&&ops.ReadByte(90u)==0x7eu);
  }
}
