#pragma once
#include "eor_original_vm_context_vapor_builders.h"
#include "eor_original_vm_context_vapor_teleport_particle.h"
#include <cstdlib>
#include <map>

inline void TestOriginalVmContextVaporTeleportParticle(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  struct Ops{
    std::map<U,U> bytes;U creates=0,finds=0,plays=0,commits=0,reads=0,acquired=0,released=0;
    U sound=0;bool available=true;
    static void Check(bool b){if(!b)std::abort();}
    U ReadWord(U a){++reads;U v=0;for(U i=0;i<4;++i)v=(v<<8)|bytes.at(a+i);return v;}
    void WriteWord(U a,U v){for(U i=0;i<4;++i)WriteByte(a+i,v>>(24-8*i));}
    void WriteByte(U a,U v){bytes[a]=v&255u;}
    U CreateOriginalEffect(U p){
      Check(p==0x4000u&&ReadWord(p)==0x1234u&&ReadWord(p+4u)==((ReadWord(0x2010u)&0x40000000u)?0u:0x6000u));
      Check(ReadWord(p+8u)==0x40000000u&&ReadWord(p+12u)==0x40a00000u&&ReadWord(p+16u)==0xc0a00000u);
      Check(ReadWord(p+20u)==0u&&ReadWord(p+24u)==0x3f800000u&&!ReadWord(p+28u)&&!ReadWord(p+32u)&&!ReadWord(p+36u)&&ReadWord(p+40u)==0xffffffffu&&ReadWord(p+44u)==0x3f800000u);
      Check(bytes.at(p+48u)==1u&&!bytes.at(p+49u)&&!bytes.at(p+50u)&&bytes.at(p+51u)==0xabu);++creates;return 0u;
    }
    U FindOriginalTeleportSound(U id,U flag){Check(id==0x4567u&&!flag);++finds;return sound;}
    void PlayOriginalTeleportSound(U s,U owner,U flags){Check(s==sound&&s==0x8000u&&owner==0x2000u&&flags==0xffffffffu);++plays;}
    void CommitOriginalTeleportSound(U s){Check(s==sound&&plays==commits+1u);++commits;}
    std::optional<OriginalEffectScratch> AcquireOriginalEffectScratch(){if(!available)return std::nullopt;++acquired;return OriginalEffectScratch{0x3000u,0x3100u,0x4000u};}
    void ReleaseOriginalEffectScratch(OriginalEffectScratch s){Check(s.request==0x4000u);++released;}
  } o;
  const auto check=Ops::Check;
  o.WriteWord(0x100cu,0x2000u);o.WriteWord(0x2000u+1612u,0x1234u);o.WriteWord(0x2000u+1632u,0x4567u);
  o.WriteWord(0x2010u,0u);o.WriteWord(0x2060u,0x6000u);o.WriteWord(0x820005a0u,0u);o.WriteWord(0x82000428u,0x3f800000u);o.WriteWord(0x82000a44u,0x3f000000u);
  o.WriteWord(0x82e3109cu,0u);o.WriteWord(0x82e310a0u,0x3f800000u);o.WriteWord(0x82e310a4u,0u);
  for(U i=0;i<6;++i)o.WriteWord(0x2080u+i*4u,std::bit_cast<U>(static_cast<float>((i%3==0)?(i==0?0:4):(i%3==1?(i==1?2:8):(i==2?-8:-2)))));
  o.WriteWord(0x8000u,0xfeedfaceu);o.WriteByte(0x4033u,0xabu);o.WriteWord(0x82e67fb8u,0u);
  check(TryBuildOriginalContextVapor(0x82115e10u,0x1000u,o)&&o.creates==1u&&!o.finds);
  o.WriteWord(0x82e67fb8u,0x9000u);o.WriteWord(0x2010u,0x40000000u);
  check(TryBuildOriginalContextVapor(0x824855f8u,0x1000u,o)&&o.creates==2u&&o.finds==1u&&!o.plays);
  o.sound=0x8000u;check(TryBuildOriginalContextVapor(0x82115e10u,0x1000u,o)&&o.creates==3u&&o.finds==2u&&o.plays==1u&&o.commits==1u);
  o.WriteWord(0x2000u+1632u,0u);check(TryBuildOriginalContextVapor(0x824855f8u,0x1000u,o)&&o.creates==4u&&o.finds==2u);
  check(o.acquired==4u&&o.released==4u);o.available=false;const auto reads=o.reads;
  check(!TryBuildOriginalContextVapor(0x824855f8u,0x1000u,o)&&!TryBuildOriginalContextVapor(0x824855fcu,0x1000u,o)&&o.reads==reads&&o.acquired==4u);
  struct Missing{U ReadWord(U){std::abort();}}missing;
  check(!TryBuildOriginalContextVapor(0x824855f8u,0x1000u,missing));
}
