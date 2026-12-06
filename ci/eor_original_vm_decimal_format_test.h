#pragma once
#include "eor_original_vm_decimal_format.h"
#include <map>
#include <vector>
#include <string>
#include <cstdlib>

inline void TestOriginalVmDecimalFormat(){
  using namespace hulk::eor::source_fields;using U=std::uint32_t;
  struct Ops{
    std::map<U,U> m;U invalid=0;
    U ReadWord(U p){return m.at(p);} U ReadByte(U p){return m.at(p)&255u;}
    void WriteWord(U p,U v){m[p]=v;} void WriteByte(U p,U v){m[p]=v&255u;}
    U VmFormatErrnoAddress(){return 0x5000u;}
    void VmFormatInvalidParameter(){++invalid;}
    void MoveVmFormatBytes(U d,U s,U n){std::vector<U> tmp;for(U i=0;i<n;++i)tmp.push_back(ReadByte(s+i));for(U i=0;i<n;++i)WriteByte(d+i,tmp[i]);}
    void FillVmFormatBytes(U d,U v,U n){for(U i=0;i<n;++i)WriteByte(d+i,v);}
    void Text(U p,const std::string& s){for(U i=0;i<s.size();++i)WriteByte(p+i,static_cast<unsigned char>(s[i]));WriteByte(p+static_cast<U>(s.size()),0u);}
    std::string Text(U p){std::string s;for(U i=0;ReadByte(p+i);++i)s.push_back(static_cast<char>(ReadByte(p+i)));return s;}
  } ops;
  const auto check=[](bool b){if(!b)std::abort();};
  constexpr U buf=0x2000u,rec=0x3000u,src=0x4000u;
  InitializeOriginalVmFloatDispatch(ops);
  check(ops.ReadWord(0x82e32ac8u)==0x82740768u&&ops.ReadWord(0x82e32ad4u)==0x8273f918u);
  ops.m[0x82e33254u]=0x6000u;ops.m[0x6000u]=0x6100u;ops.m[0x6100u]=46u;ops.m[rec+12u]=src;
  struct Case{const char* digits;std::int32_t pos,precision;bool neg;const char* expected;};
  constexpr Case cases[]={{"9995",1,2,false,"10.00"},{"12345",1,3,false,"1.235"},{"125",0,2,true,"-0.13"},{"49",-2,3,false,"0.005"},{"5",-2,3,false,"0.005"},{"1",3,2,false,"100.00"},{"5",0,0,false,"1"},{"4",0,0,true,"-0"},{"1235",3,0,false,"124"}};
  for(const auto& c:cases){
    ops.Text(src,c.digits);ops.WriteWord(rec,c.neg?45u:32u);ops.WriteWord(rec+4u,static_cast<U>(c.pos));
    ops.WriteWord(0x5000u,0u);ops.WriteByte(buf-1u,0x7eu);ops.WriteByte(buf+64u,0x7eu);
    check(!RoundOriginalVmDecimalDigits(buf+(c.neg?1u:0u),63u,c.pos+c.precision,rec,ops));
    check(!AssembleOriginalVmFixedDigits(buf,64u,c.precision,rec,ops));
    check(ops.Text(buf)==c.expected&&!ops.ReadWord(0x5000u));
    check(ops.ReadByte(buf-1u)==0x7eu&&ops.ReadByte(buf+64u)==0x7eu);
  }
  ops.Text(src,"125");ops.WriteWord(rec,32u);ops.WriteWord(rec+4u,1u);ops.m[0x6100u]=44u;
  check(!RoundOriginalVmDecimalDigits(buf,64u,2,rec,ops)&&!AssembleOriginalVmFixedDigits(buf,64u,1,rec,ops)&&ops.Text(buf)=="1,3");
  check(RoundOriginalVmDecimalDigits(buf,2u,1,rec,ops)==34u&&!ops.ReadByte(buf)&&ops.ReadWord(0x5000u)==34u);
  check(RoundOriginalVmDecimalDigits(0u,64u,1,rec,ops)==22u&&ops.ReadWord(0x5000u)==22u);
  check(AssembleOriginalVmFixedDigits(buf,0u,1,rec,ops)==22u&&ops.invalid==3u);
}
