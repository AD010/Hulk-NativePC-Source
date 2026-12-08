#pragma once
#include "eor_original_vm_context_vapor_builders.h"
#include <array>
#include <cstdlib>
#include <map>

inline void TestOriginalVmContextVaporTeleport(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  struct Ops{
    std::map<U,U> m;U candidate=0,mode=0,acquired=0,released=0,rays=0,transforms=0,effects=0,sounds=0,reads=0;bool available=true;
    static void Check(bool b){if(!b)std::abort();}
    static U B(float f){return std::bit_cast<U>(f);}
    U ReadWord(U a){++reads;return m.at(a);}
    U ReadByte(U a){return ReadWord(a)&255u;}
    void WriteWord(U a,U v){m[a]=v;}
    void WriteByte(U a,U v){m[a]=v&255u;}
    U CallOriginalVaporTeleportRay(U f,U p,U filter,U start,U end,U hit){
      Check(f==0x1111u&&p==0x20008u&&start==0x20050u&&ReadWord(filter)==4u&&ReadByte(filter+13u)==1u&&ReadByte(filter+14u)==1u&&!ReadByte(filter+12u));
      Check(!ReadWord(filter+4u)&&!ReadWord(filter+8u)&&!ReadWord(filter+16u)&&ReadWord(hit+64u)==0xffffffffu&&!ReadByte(hit+68u));
      const std::array<float,4> xs{0,30,-30,0},zs{30,0,0,-30};
      Check(rays<4u&&ReadWord(end)==B(xs[rays])&&!ReadWord(end+4u)&&ReadWord(end+8u)==B(zs[rays]));
      const bool accept=rays++==candidate;
      WriteWord(hit+16u,B(accept?(mode&1u?0.5f:0.75f):0.25f));return accept&&(mode&2u)?0x100u:0x101u;
    }
    void CallOriginalVaporTeleportTransform(U f,U p,U matrix){Check(f==0x2222u&&p==0x20000u&&transforms++==0u);for(U i=0;i<64u;i+=4u)WriteWord(p+32u+i,ReadWord(matrix+i));}
    U CreateOriginalEffect(U q){
      Check(ReadWord(q)==0x1234u&&ReadWord(q+4u)==0x50000u&&ReadWord(q+40u)==0xffffffffu&&ReadWord(q+44u)==B(1));
      Check(ReadByte(q+48u)==1u&&!ReadByte(q+49u)&&!ReadByte(q+50u)&&ReadByte(q+51u)==0xabu);
      Check(ReadWord(q+8u)==B(std::bit_cast<float>(ReadWord(0x20050u))+2.0f)&&ReadWord(q+12u)==B(3)&&ReadWord(q+16u)==B(std::bit_cast<float>(ReadWord(0x20058u))+4.0f));++effects;return 0u;
    }
    U FindOriginalTeleportSound(U id,U flag){Check(id==0x5678u&&!flag);return 0x40000u;}
    void PlayOriginalTeleportSound(U sound,U owner,U flags){Check(sound==0x40000u&&owner==0x20000u&&flags==0xffffffffu);++sounds;}
    void CommitOriginalTeleportSound(U sound){Check(sound==0x40000u);}
    std::optional<OriginalVaporTeleportScratch> AcquireOriginalVaporTeleportScratch(){if(!available)return std::nullopt;++acquired;return OriginalVaporTeleportScratch{0x7000ff10u,0x7000ff20u,0x7000ff30u,0x7000ff70u,0x7000fe10u,0x7000fe20u,0x7000fe40u};}
    void ReleaseOriginalVaporTeleportScratch(OriginalVaporTeleportScratch){++released;}
  };
  const auto check=Ops::Check;constexpr U p=0x20000u;
  for(U candidate=0;candidate<5u;++candidate)for(U mode=0;mode<8u;++mode){
    Ops o;o.candidate=candidate;o.mode=mode;
    o.m={{0x100cu,p},{p,0x30000u},{p+8u,0x31000u},{0x30130u,0x2222u},{0x31004u,0x1111u},{p+1616u,0x1234u},{p+1636u,0x5678u},{p+16u,0u},{p+96u,0x50000u},{0x82e67fb8u,mode&4u?0u:0x60000u},{0x40000u,0x5555u},{p+216u,2u},{p+756u,Ops::B(10)},{p+760u,Ops::B(0)},{p+764u,Ops::B(10)},
      {0x820005a0u,0u},{0x82000428u,Ops::B(1)},{0x82000a44u,Ops::B(0.5f)},{0x820026b8u,Ops::B(30)},{0x82003c38u,0x3f733333u},{0x82e3109cu,0u},{0x82e310a0u,Ops::B(1)},{0x82e310a4u,0u},{0x82e67ee0u,0u},{0x82e67ee4u,0u},{0x82e67ee8u,0u},{0x7000ff63u,0xabu}};
    for(U i=0;i<16u;++i)o.WriteWord(p+32u+4u*i,i%5u==0u?Ops::B(1):0u);
    for(U i=0;i<6u;++i)o.WriteWord(p+128u+4u*i,Ops::B(float(2+i%3u)));
    for(U i=0;i<3u;++i)o.WriteWord(p+1376u+4u*i,0xdeadbeefu);
    o.available=false;check(!TryBuildOriginalContextVapor(0x8214e240u,0x1000u,o)&&!o.reads&&!o.acquired);
    o.available=true;check(!TryBuildOriginalContextVapor(0x824855e9u,0x1000u,o)&&!o.reads&&!o.acquired);
    check(TryBuildOriginalContextVapor(mode&1u?0x8214e240u:0x824855e8u,0x1000u,o));
    check(o.acquired==1u&&o.released==1u&&o.rays==(candidate<4u?candidate+1u:4u)&&o.transforms==U(candidate<4u)&&o.effects==1u&&o.sounds==U(!(mode&4u)));
    const float distance=mode&2u?30.0f:(30.0f*(mode&1u?0.5f:0.75f))*std::bit_cast<float>(0x3f733333u);
    check(o.ReadWord(p+80u)==Ops::B(candidate==1u?distance:candidate==2u?-distance:0.0f));
    check(o.ReadWord(p+88u)==Ops::B(candidate==0u?distance:candidate==3u?-distance:0.0f));
    for(U i=0;i<3u;++i)check(o.ReadWord(p+1376u+4u*i)==(candidate<4u?0u:0xdeadbeefu));
  }
  struct Missing{U ReadWord(U){std::abort();}}missing;
  check(!TryBuildOriginalContextVapor(0x824855e8u,0x1000u,missing));
}
