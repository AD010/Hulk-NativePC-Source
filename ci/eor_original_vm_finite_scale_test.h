#pragma once
#include "eor_original_vm_finite_scale.h"
#include "eor_original_vm_extended_decimal.h"
#include <array>
#include <cstdlib>
#include <string_view>

inline void TestOriginalVmFiniteScale(){
  using namespace hulk::eor::source_fields;using U=std::uint32_t;
  struct Ops{
    std::array<unsigned char,128> m{};
    U ReadByte(U a){return m.at(a);}
    U ReadHalf(U a){return ReadByte(a)*256u+ReadByte(a+1u);}
    U ReadWord(U a){return (ReadHalf(a)<<16u)|ReadHalf(a+2u);}
    void WriteByte(U a,U v){m.at(a)=static_cast<unsigned char>(v);}
    void WriteHalf(U a,U v){WriteByte(a,v>>8u);WriteByte(a+1u,v);}
    void WriteWord(U a,U v){WriteHalf(a,v>>16u);WriteHalf(a+2u,v);}
  } ops;
  const auto check=[](bool b){if(!b)std::abort();};
  constexpr U src=8u,ext=20u,rec=40u;
  struct Case{std::uint64_t bits;std::int32_t position;std::string_view digits;};
  constexpr Case cases[]={{1ull,-323,"49406564584124654"},{0xfffffffffffffull,-307,"22250738585072009"},
    {0x10000000000000ull,-307,"22250738585072014"},{0x3ff0000000000000ull,1,"1"},
    {0xbfe0000000000000ull,0,"5"},{0x7fefffffffffffffull,309,"17976931348623157"},
    {0x3fb999999999999aull,0,"10000000000000001"},{0x4023ffffffffffffull,1,"99999999999999982"},
    {0x4059000000000000ull,3,"1"},{0x3ff0000000000001ull,1,"10000000000000002"}};
  for(const auto& c:cases){
    ops.m.fill(0x7eu);ops.WriteWord(src,static_cast<U>(c.bits>>32u));ops.WriteWord(src+4u,static_cast<U>(c.bits));
    ExtendOriginalVmBinary64(ext,src,ops);const auto sign_exp=ops.ReadHalf(ext);
    const OriginalVmExtended80 in{sign_exp&0x7fffu,ops.ReadWord(ext+2u),ops.ReadWord(ext+6u),0u};
    check(BuildOriginalVmFiniteDigits(in,17,false,(sign_exp&0x8000u)!=0u,rec,ops));
    check(std::bit_cast<std::int16_t>(static_cast<std::uint16_t>(ops.ReadHalf(rec)))==c.position);
    check(ops.ReadByte(rec+2u)==((c.bits>>63u)?45u:32u)&&ops.ReadByte(rec+3u)==c.digits.size());
    for(U i=0;i<c.digits.size();++i)check(ops.ReadByte(rec+4u+i)==static_cast<unsigned char>(c.digits[i]));
    check(!ops.ReadByte(rec+4u+static_cast<U>(c.digits.size()))&&ops.ReadByte(rec-1u)==0x7eu&&ops.ReadByte(rec+26u)==0x7eu);
  }
  const auto before=ops.m;check(!BuildOriginalVmFiniteDigits({0x7fffu,0x80000000u,0u,0u},17,false,false,rec,ops)&&ops.m==before);
  check(!BuildOriginalVmFiniteDigits({0x3fffu,0x80000000u,0u,0u},0,false,false,rec,ops)&&ops.m==before);
}
