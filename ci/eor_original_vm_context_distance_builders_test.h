#pragma once
#include "eor_original_vm_context_distance_builders.h"
#include <array>
#include <cstdlib>

inline void TestOriginalVmContextDistanceBuilders(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  const auto check=[](bool b){if(!b)std::abort();};
  struct Base{
    std::array<unsigned char,0x8000> m{};U reads=0,writes=0;
    U ReadByte(U a){++reads;return m.at(a);}
    U ReadWord(U a){++reads;if(a==0x820005a0u)return 0u;if(a==0x82000ce8u)return 0x40a00000u;if(a==0x820024f4u)return 0x3fc00000u;if(a==0x82004500u)return 0x41700000u;U v=0;for(U i=0;i<4u;++i)v=(v<<8u)|m.at(a+i);return v;}
    void WriteByte(U a,U v){++writes;m.at(a)=static_cast<unsigned char>(v);}
    void Word(U a,U v){for(U i=0;i<4u;++i)m.at(a+i)=static_cast<unsigned char>(v>>((3u-i)*8u));}
    void F(U a,float v){Word(a,std::bit_cast<U>(v));}
  };
  struct Ops:Base{
    U callbacks=0;
    U CallContextDistanceRadiusBits(U f,U p){
      if(p!=0x2000u)std::abort();
      ++callbacks;
      if(callbacks==1u){if(f!=0x1234u)std::abort();Word(p,0x5200u);Word(0x1004u,0x4100u);return 0x40a00000u;}
      if(callbacks!=2u||f!=0x5678u)std::abort();
      return 0x41200000u;
    }
  } ops;
  constexpr U f=0x1000u,o=0x2000u,a=0x4000u;
  ops.Word(f+4u,a);ops.Word(f+12u,o);ops.WriteByte(o+216u,2u);
  ops.F(o+756u,3.f);ops.F(o+760u,0.f);ops.F(o+764u,4.f);
  ops.Word(a+12u,0x12345678u);
  // Test all static radius sources independently, including equality.
  constexpr U cases[][2]={{0x824635f8u,1360u},{0x82463678u,1364u},{0x824636f8u,1368u},{0x82463778u,1372u},{0x82459ae0u,1372u},{0x82459b60u,1380u},{0x82459c68u,1372u},{0x82459d20u,1372u},{0x8245eab8u,1364u}};
  for(const auto& c:cases){
    ops.F(o+c[1],5.f);check(TryBuildOriginalContextDistance(c[0],f,ops)&&ops.ReadWord(a+12u)==0x00345678u);
    ops.F(o+c[1],6.f);check(TryBuildOriginalContextDistance(c[0],f,ops)&&ops.ReadWord(a+12u)==0x01345678u);
    ops.F(o+c[1],0.f);
  }
  ops.F(o+1384u,5.f);check(TryBuildOriginalContextDistance(0x82431428u,f,ops)&&ops.ReadByte(a+12u)==0u);
  ops.F(o+760u,100.f);check(TryBuildOriginalContextDistance(0x82126da0u,f,ops)&&ops.ReadByte(a+12u)==1u);
  check(TryBuildOriginalContextDistance(0x8217c750u,f,ops)&&ops.ReadByte(a+12u)==1u);
  ops.F(o+760u,0.f);ops.F(o+1364u,5.f);check(TryBuildOriginalContextDistance(0x8244b878u,f,ops)&&ops.ReadByte(a+12u)==0u);
  ops.F(o+1364u,3.f);check(TryBuildOriginalContextDistance(0x8244b878u,f,ops)&&ops.ReadByte(a+12u)==1u);
  ops.Word(o,0x5000u);ops.Word(0x5000u+572u,0x1234u);ops.Word(0x5200u+572u,0x5678u);
  ops.Word(0x410cu,0xdeadbeefu);check(TryBuildOriginalContextDistance(0x82485470u,f,ops));
  check(ops.callbacks==2u&&ops.ReadWord(0x410cu)==0x01adbeefu&&ops.ReadByte(a+12u)==1u);
  Base unavailable;check(!TryBuildOriginalContextDistance(0x8249ab80u,0u,unavailable)&&!unavailable.reads&&!unavailable.writes);
  check(!TryBuildOriginalContextDistance(0xffffffffu,0u,ops));
}
