#pragma once
#include "eor_original_vm_context_spatial_builders.h"
#include <cstdlib>
#include <map>
#include <vector>
#include <array>

inline void TestOriginalVmContextSpatialBuilders(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  const auto check=[](bool b){if(!b)std::abort();};
  struct Ops{
    std::map<U,U> m;std::vector<U> reads;std::vector<std::array<U,2>> writes;U calls=0;
    U ReadWord(U a){reads.push_back(a);return m.at(a);}U ReadByte(U a){return ReadWord(a)&255u;}
    void WriteByte(U a,U v){writes.push_back({a,v});m.at(a)=(m.at(a)&0xffffff00u)|(v&255u);}
    void F(U a,float v){m[a]=std::bit_cast<U>(v);}
    U CallSpatialWord(U f,U p){if(f!=0x1111u||p!=0x6000u)std::abort();++calls;m.at(0x1004u)=0x4100u;return 0x6200u;}
  } ops;
  constexpr U f=0x1000u,o=0x2000u,a=0x4000u,b=0x4100u,p=0x3000u,key=0x1234u;
  ops.m={{f+4u,a},{f+8u,0x4200u},{f+12u,o},{a+12u,0x12345677u},{b+12u,0xabcdef88u},{o+340u,0x6000u},{0x6000u,0x6100u},{0x6100u+80u,0x1111u},{o+376u,key},{o+1216u,0u},{0x6200u+52u,0x6400u},{0x6400u+20u,key},{0x6400u+24u,0x6600u},{0x6400u,0u},{0x6404u,0u},{o+216u,2u},{o+388u,p}};
  for(U q:{o,p})for(U offset:{32u,36u,40u,64u,68u,72u,80u,84u,88u,128u,132u,136u,140u,144u,148u,756u,760u,764u})ops.F(q+offset,0.f);
  ops.F(0x820005a0u,0.f);ops.F(0x820359a0u,137.f);ops.F(0x82000a44u,0.5f);
  check(TryBuildOriginalContextSpatial(0x82137090u,f,ops)&&ops.reads==std::vector<U>{f+12u,f+4u}&&ops.m.at(a+12u)==0x12345601u);
  check(TryBuildOriginalContextSpatial(0x82170f00u,f,ops)&&ops.calls==0u);
  ops.F(0x6600u+84u,137.f);ops.writes.clear();check(TryBuildOriginalContextSpatial(0x823f9710u,f,ops)&&ops.calls==1u&&ops.writes==std::vector<std::array<U,2>>{{a+12u,0u}});
  ops.m.at(f+4u)=a;ops.F(0x6600u+84u,138.f);ops.writes.clear();check(TryBuildOriginalContextSpatial(0x821367e0u,f,ops)&&ops.writes==std::vector<std::array<U,2>>{{a+12u,0u},{b+12u,1u}});
  ops.m.at(f+4u)=a;ops.m.at(o+1216u)=0xffffffffu;check(TryBuildOriginalContextSpatial(0x823f9710u,f,ops)&&ops.calls==2u);
  ops.m.at(o+1216u)=0u;ops.m.at(o+376u)=key+1u;ops.writes.clear();check(TryBuildOriginalContextSpatial(0x823f9710u,f,ops)&&ops.writes.size()==1u);
  ops.m.at(f+4u)=a;ops.F(o+756u,3.f);ops.F(o+760u,4.f);ops.F(0x4200u+40u,25.f);
  check(TryBuildOriginalContextSpatial(0x82186fc0u,f,ops)&&ops.m.at(a+12u)==0x12345600u);
  ops.F(0x4200u+40u,26.f);check(TryBuildOriginalContextSpatial(0x824310d8u,f,ops)&&ops.m.at(a+12u)==0x12345601u);
  // Linked bounds midpoint and fallback offset are distinct from ordinary target position.
  ops.m.at(o+216u)=0u;ops.F(p+128u,2.f);ops.F(p+140u,4.f);ops.F(p+132u,4.f);ops.F(p+144u,6.f);
  auto c=ReadOriginalSpatialTargetCenter(o,ops);check(c.x==3.f&&c.y==5.f&&c.z==0.f);
  ops.m.at(o+388u)=0u;ops.F(o+64u,7.f);ops.F(o+68u,-2.f);ops.F(o+72u,1.f);c=ReadOriginalSpatialTargetCenter(o,ops);check(c.x==7.f&&c.y==-2.f&&c.z==1.f);
  // Annulus excludes both boundaries and angle gate is strict.
  ops.m.at(o+216u)=2u;ops.F(o+756u,3.f);ops.F(o+764u,4.f);ops.F(o+32u,1.f);ops.F(o+1544u,3.f);ops.F(o+1364u,6.f);ops.F(o+1368u,4.f);
  check(TryBuildOriginalContextSpatial(0x821555e0u,f,ops)&&ops.m.at(a+12u)==0x12345600u);
  ops.F(o+1544u,4.f);check(TryBuildOriginalContextSpatial(0x8244bb78u,f,ops)&&ops.m.at(a+12u)==0x12345601u);
  ops.F(o+1364u,5.f);ops.reads.clear();check(TryBuildOriginalContextSpatial(0x8244bb78u,f,ops)&&ops.m.at(a+12u)==0x12345600u);
  for(U address:ops.reads)check(address!=o+1368u);
  ops.F(o+1364u,6.f);ops.F(o+1368u,5.f);check(TryBuildOriginalContextSpatial(0x8244bb78u,f,ops)&&ops.m.at(a+12u)==0x12345600u);
  check(!TryBuildOriginalContextSpatial(0xffffffffu,0u,ops));
}
