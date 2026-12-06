#pragma once
#include "eor_original_vm_floating_literal.h"
#include <array>
#include <cstdlib>
#include <string_view>

inline void TestOriginalVmFixedFormatter(){
  using namespace hulk::eor::source_fields;using U=std::uint32_t;using Q=std::uint64_t;
  struct Ops{
    std::array<unsigned char,4096> m{};U invalid=0;
    U ReadByte(U a){if(a==0x6200u)return 46u;return m.at(a);}
    U ReadHalf(U a){return (ReadByte(a)<<8u)|ReadByte(a+1u);}
    U ReadWord(U a){if(a==0x82e33254u)return 0x6100u;if(a==0x6100u)return 0x6200u;return (ReadHalf(a)<<16u)|ReadHalf(a+2u);}
    void WriteByte(U a,U v){m.at(a)=static_cast<unsigned char>(v);}
    void WriteHalf(U a,U v){WriteByte(a,v>>8u);WriteByte(a+1u,v);}
    void WriteWord(U a,U v){WriteHalf(a,v>>16u);WriteHalf(a+2u,v);}
    U VmFormatErrnoAddress(){return 0x20u;}
    void VmFormatInvalidParameter(){++invalid;}
    void MoveVmFormatBytes(U d,U s,U n){if(d>s){while(n){--n;WriteByte(d+n,ReadByte(s+n));}}else for(U i=0;i<n;++i)WriteByte(d+i,ReadByte(s+i));}
    void FillVmFormatBytes(U d,U v,U n){for(U i=0;i<n;++i)WriteByte(d+i,v);}
    void CopyVmFormatSpecial(U d,U n,U p){const std::string_view s=p==0x8207f98cu?"1#QNAN":p==0x8207f994u?"1#INF":p==0x8207f99cu?"1#IND":p==0x8207f9a4u?"1#SNAN":"";if(n!=22u||s.empty())std::abort();for(U i=0;i<s.size();++i)WriteByte(d+i,static_cast<unsigned char>(s[i]));WriteByte(d+static_cast<U>(s.size()),0u);}
  } ops;
  const auto check=[](bool b){if(!b)std::abort();};
  constexpr U dst=0x400u,scratch=0x100u;
  struct Case{Q bits;int precision;std::string_view text;};
  constexpr Case cases[]={{0u,3,"0.000"},{0x8000000000000000ull,3,"-0.000"},{0xbfc0000000000000ull,2,"-0.13"},{0x3ff4000000000000ull,3,"1.250"},{0x7ff0000000000000ull,2,"1.#J"},{0xfff0000000000000ull,3,"-1.#IO"},{0x7ff8000000000000ull,3,"1.#QO"},{0xfff8000000000000ull,3,"-1.#IO"},{0x7ff0000000000001ull,3,"1.#SO"},{1u,3,"0.000"}};
  for(const auto& c:cases){
    ops.m.fill(0x7eu);ops.WriteWord(0x20u,0u);
    check(FormatOriginalVmFixedBinary64(c.bits,dst,320u,c.precision,scratch,ops));
    for(U i=0;i<c.text.size();++i)check(ops.ReadByte(dst+i)==static_cast<unsigned char>(c.text[i]));
    check(!ops.ReadByte(dst+static_cast<U>(c.text.size()))&&ops.ReadByte(dst-1u)==0x7eu&&ops.ReadByte(dst+320u)==0x7eu&&!ops.ReadWord(0x20u));
  }
  const auto before=ops.m;check(!FormatOriginalVmFixedBinary64(0u,dst,319u,3,scratch,ops)&&ops.m==before);
  OriginalVmFormatCall call{0x82073640u,{0x3ff0000000000000ull,0xc000000000000000ull,0x3fe0000000000000ull,0x8000000000000000ull},4u};
  constexpr std::string_view text="[1.00, -2.00, 0.50, -0.00]";
  for(U cap=0;cap<=text.size()+2u;++cap){
    ops.m.fill(0x7eu);ops.WriteWord(0x20u,0u);std::int32_t ret=99;
    check(FormatOriginalVmFloatingLiteral(dst,cap,call,scratch,ret,ops));
    check(ret==(cap<text.size()?-1:static_cast<std::int32_t>(text.size())));
    for(U i=0;i<cap&&i<text.size();++i)check(ops.ReadByte(dst+i)==static_cast<unsigned char>(text[i]));
    if(cap>text.size())check(!ops.ReadByte(dst+static_cast<U>(text.size())));
    check(ops.ReadByte(dst-1u)==0x7eu&&ops.ReadByte(dst+cap)==0x7eu);
    check(ops.ReadWord(0x20u)==(cap<=text.size()?34u:0u));
  }
  std::int32_t ret=99;ops.WriteWord(0x20u,0u);
  check(FormatOriginalVmFloatingLiteral(0u,0u,call,scratch,ret,ops)&&ret==static_cast<std::int32_t>(text.size())&&!ops.ReadWord(0x20u));
  check(FormatOriginalVmFloatingLiteral(0u,1u,call,scratch,ret,ops)&&ret==-1&&ops.invalid==1u&&ops.ReadWord(0x20u)==22u);
  call.count=3u;const auto after=ops.m;check(!FormatOriginalVmFloatingLiteral(dst,320u,call,scratch,ret,ops)&&ops.m==after);
}
