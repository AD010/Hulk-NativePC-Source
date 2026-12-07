#pragma once
#include "eor_original_vm_context_native_builders.h"
#include <array>
#include <cstdlib>
#include <vector>

inline void TestOriginalVmContextLeafBuilders(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  struct Ops{
    std::array<unsigned char,0x8000> mem{};
    std::vector<std::array<U,3>> writes;
    U ReadByte(U a){return mem.at(a);}
    U ReadWord(U a){if(a==0x820005a0u)return 0u;if(a==0x82002414u)return 0x41a00000u;if(a==0x82000ce8u)return 0x40a00000u;U v=0;for(U i=0;i<4u;++i)v=(v<<8u)|ReadByte(a+i);return v;}
    void WriteByte(U a,U v){mem.at(a)=static_cast<unsigned char>(v);writes.push_back({1u,a,v&255u});}
    void WriteWord(U a,U v){for(U i=0;i<4u;++i)mem.at(a+i)=static_cast<unsigned char>(v>>((3u-i)*8u));writes.push_back({4u,a,v});}
    U CallContextWeaponObject(U f,U p){if(f!=0x1234u||p!=0x7100u)std::abort();WriteWord(0x1004u,0x4100u);return 0x7200u;}
    U CallContextWeaponKind(U f,U p){if(f!=0x5678u||p!=0x7200u)std::abort();return 6u;}
  } ops;
  const auto check=[](bool b){if(!b)std::abort();};
  constexpr U f=0x1000u,o=0x2000u,a=0x4000u,args=0x5000u,value=0x6000u,state=0x7000u;
  ops.WriteWord(f,args);ops.WriteWord(f+4u,a);ops.WriteWord(f+8u,state);ops.WriteWord(f+12u,o);ops.WriteWord(args,value);
  for(U v=0;v<256u;++v){
    ops.WriteByte(o+969u,v);ops.WriteByte(o+976u,v);ops.WriteByte(o+1210u,v);ops.WriteWord(a+12u,0x11223344u);
    check(TryBuildOriginalContextNative(0x8216c280u,f,ops)&&ops.ReadWord(a+12u)==((v<<24u)|0x223344u));
    check(TryBuildOriginalContextNative(0x823d3dd8u,f,ops)&&ops.ReadByte(a+12u)==((v>>5u)&1u));
    check(TryBuildOriginalContextNative(0x82401458u,f,ops)&&ops.ReadByte(a+12u)==(v>>7u));
    ops.WriteWord(o+1216u,v);ops.writes.clear();
    check(TryBuildOriginalContextNative(0x82187130u,f,ops));
    check(ops.writes==std::vector<std::array<U,3>>{{1u,a+12u,0u},{1u,a+12u,v==0u?1u:0u}});
    ops.WriteByte(value+12u,v);check(TryBuildOriginalContextNative(0x82430e08u,f,ops)&&ops.ReadByte(state+70u)==v);
    check(TryBuildOriginalContextNative(0x82149fb0u,f,ops)&&ops.ReadByte(o+1580u)==v);
  }
  ops.WriteWord(value+12u,0xc0200000u);check(TryBuildOriginalContextNative(0x821516f0u,f,ops)&&ops.ReadWord(o+1584u)==0xc0200000u);
  ops.WriteWord(o+80u,0x40400000u);ops.WriteWord(o+84u,0x40800000u);ops.WriteWord(o+88u,0u);
  ops.WriteWord(o+1420u,0u);ops.WriteWord(o+1424u,0u);ops.WriteWord(o+1428u,0u);
  check(TryBuildOriginalContextNative(0x824153a0u,f,ops)&&ops.ReadWord(a+12u)==0x41c80000u);
  ops.WriteWord(o+1408u,0u);check(TryBuildOriginalContextNative(0x82187260u,f,ops)&&!ops.ReadByte(a+12u));
  ops.WriteWord(o+1408u,1u);check(TryBuildOriginalContextNative(0x821fc6d8u,f,ops)&&ops.ReadByte(a+12u)==1u);
  ops.WriteWord(o+1656u,0x7100u);ops.WriteWord(0x7100u,0x7400u);ops.WriteWord(0x7450u,0x1234u);ops.WriteWord(0x7200u,0x7500u);ops.WriteWord(0x7508u,0x5678u);
  ops.WriteWord(0x410cu,0xdeadbeefu);check(TryBuildOriginalContextNative(0x82143680u,f,ops));
  check(ops.ReadWord(a+12u)==0xe19aa417u&&ops.ReadWord(0x410cu)==0xe19aa417u&&ops.ReadWord(f+4u)==0x4100u);
  // Original signed predicates are not interchangeable with nonzero tests.
  ops.WriteWord(f+4u,a);
  for(U n:{0u,1u,0x7fffffffu,0x80000000u,0xffffffffu}){
    ops.WriteWord(o+1432u,n);ops.WriteWord(o+1444u,n);
    check(TryBuildOriginalContextNative(0x82136ef0u,f,ops)&&ops.ReadByte(a+12u)==(n!=0u));
    check(TryBuildOriginalContextNative(0x82151940u,f,ops)&&ops.ReadByte(a+12u)==(n!=0u&&n<=0x7fffffffu));
    ops.WriteWord(o+1504u,0x3f800000u);ops.WriteWord(o+1508u,n);
    check(TryBuildOriginalContextNative(0x82459da8u,f,ops)&&ops.ReadByte(a+12u)==(n!=0u&&n<=0x7fffffffu));
    check(TryBuildOriginalContextNative(0x8245a3b8u,f,ops)&&ops.ReadByte(a+12u)==(n==0u||n>0x7fffffffu));
    ops.WriteWord(o+1216u,n);check(TryBuildOriginalContextNative(0x821194b0u,f,ops)&&ops.ReadByte(a+12u)==(n==0u));
  }
  ops.WriteWord(o+1392u,0x80000000u);ops.WriteWord(o+1396u,1u);
  check(TryBuildOriginalContextNative(0x824855a0u,f,ops)&&ops.ReadByte(a+12u)==1u);
  ops.WriteWord(o+1460u,0u);ops.WriteWord(o+80u,0u);ops.WriteWord(o+88u,0u);ops.WriteWord(o+1232u,0u);
  for(U x:{0x419fffffu,0x41a00000u,0x41a00001u}){
    ops.WriteWord(o+1224u,x);
    check(TryBuildOriginalContextNative(0x821828d0u,f,ops)&&ops.ReadByte(a+12u)==(x<0x41a00000u));
  }
  ops.WriteWord(o+1452u,0x12345678u);ops.WriteWord(o+1456u,0x87654321u);
  ops.WriteWord(o+1516u,0xaabbccddu);ops.writes.clear();
  check(TryBuildOriginalContextNative(0x82123350u,f,ops));
  check(ops.writes==std::vector<std::array<U,3>>{{4u,o+1440u,0u},{4u,o+1444u,0u},{1u,o+1517u,0u},{4u,o+1448u,0x12345678u}});
  check(ops.ReadWord(o+1516u)==0xaa00ccddu);ops.writes.clear();
  check(TryBuildOriginalContextNative(0x82114e50u,f,ops));
  check(ops.writes==std::vector<std::array<U,3>>{{4u,o+1440u,1u},{4u,o+1444u,0u},{1u,o+1517u,0u},{4u,o+1448u,0x87654321u}});
  // Range wrappers use the original target-position helper, with three
  // distinct coordinate sources and a strict height gate for ranged only.
  ops.WriteWord(o+1364u,0x41200000u);ops.WriteWord(o+1368u,0x41200000u);
  for(U src=0;src<3u;++src){
    ops.WriteByte(o+216u,src==0u?2u:0u);ops.WriteWord(o+388u,src==1u?0x3000u:0u);
    for(U j=0;j<3u;++j)ops.WriteWord(o+80u+4u*j,0u);
    for(U y:{0x409fffffu,0x40a00000u,0xc0a00000u}){
      for(U x:{0x411fffffu,0x41200000u,0x41200001u}){
        const std::array<U,3> xyz{x,y,0u};
        for(U j=0;j<3u;++j){ops.WriteWord(o+64u+4u*j,xyz[j]);ops.WriteWord(o+756u+4u*j,xyz[j]);ops.WriteWord(0x3000u+80u+4u*j,xyz[j]);}
        const auto pos=ReadOriginalContextTargetPosition(o,ops);
        check(std::bit_cast<U>(pos.x)==x&&std::bit_cast<U>(pos.y)==y&&std::bit_cast<U>(pos.z)==0u);
        for(U method:{0x8217ac60u,0x821639f0u})check(TryBuildOriginalContextNative(method,f,ops)&&ops.ReadByte(a+12u)==(x<0x41200000u&&y==0x409fffffu));
        for(U method:{0x82130080u,0x82179b10u,0x82170600u})check(TryBuildOriginalContextNative(method,f,ops)&&ops.ReadByte(a+12u)==(x<0x41200000u));
      }
    }
  }
  const auto before=ops.mem;ops.writes.clear();
  check(TryBuildOriginalContextNative(0x82459da0u,0u,ops)&&ops.writes.empty()&&ops.mem==before);
  check(!TryBuildOriginalContextNative(0xffffffffu,0u,ops)&&ops.writes.empty()&&ops.mem==before);
}
