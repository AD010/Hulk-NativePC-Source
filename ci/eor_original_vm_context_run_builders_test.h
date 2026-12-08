#pragma once
#include "eor_original_vm_context_run_builders.h"
#include <cstdlib>
#include <map>

inline void TestOriginalVmContextRun(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  struct Ops{
    std::map<U,U> m;U acquired=0,released=0,retained=0,unretained=0,queries=0,reads=0;
    bool available=true;
    static void Check(bool b){if(!b)std::abort();}
    U ReadWord(U a){++reads;return m.at(a);}
    U ReadByte(U a){return ReadWord(a)&255u;}
    void WriteWord(U a,U v){m[a]=v;}
    void WriteByte(U a,U v){m[a]=v&255u;}
    U CallOriginalInputWord(U f,U p){Check(f==0x1111u&&(p==0x6600u||p==0x6700u));return 0x60000001u;}
    void CallOriginalInputAxes(U f,U p,U mode,U x,U y,U z){
      Check(f==0x2222u&&!mode&&(p==0x6600u||p==0x6700u));++queries;
      // First binding is inside the open epsilon interval, second equals
      // the positive boundary or has a nonzero movement value.
      WriteWord(x,p==0x6600u?0u:m.at(0x6708u));WriteWord(y,0u);WriteWord(z,0u);
      m[0x1004u]=0x2100u;
    }
    void RetainOriginalMovementDescriptor(U p){Check(p==0xa400u&&retained==unretained);++retained;}
    void ReleaseOriginalMovementDescriptor(U p){Check(p==0xa400u&&retained==unretained+1u);++unretained;}
    double CallOriginalMovementSin(double x){return std::sin(x);}
    double CallOriginalMovementCos(double x){return std::cos(x);}
    std::optional<OriginalRunScratch> AcquireOriginalRunScratch(){if(!available)return std::nullopt;++acquired;return OriginalRunScratch{0x7000ffe0u,0x7000ff20u,0x7000fe80u};}
    void ReleaseOriginalRunScratch(OriginalRunScratch s){Check(s.result==0x7000ffe0u&&s.axes==0x7000ff20u&&s.raw==0x7000fe80u);++released;}
  } o;
  const auto check=Ops::Check;
  o.m={{0x1004u,0x2000u},{0x100cu,0x3000u},{0x200cu,0xffu},{0x210cu,0x55u},
    {0x3000u+920u,1u},{0x3000u+948u,0x4000u},{0x3000u+1152u,0xbf800000u},
    {0x82e67ee0u,0x3f800000u},{0x82e67ee4u,0u},{0x82e67ee8u,0u},
    {0x820005a0u,0u},{0x82000428u,0x3f800000u},{0x820005d0u,0xbf800000u},
    {0x82002454u,0x3c23d70au},{0x82068e1cu,0xb4000000u},{0x820470ccu,0x34000000u},
    {0x82e522f8u,0u},{0x82e72678u,0x5000u},{0x50a4u,0x6000u},
    {0x6000u,0x6100u},{0x6150u,0x6000u},{0x6158u,0x6200u},
    {0x6200u,0x6300u},{0x6208u,0x6210u},{0x6210u,0x6400u},{0x6218u,0u},
    {0x6308u,1u},{0x6408u,1u},{0x6300u,0x6500u},{0x6400u,0x6510u},
    {0x6500u,0x6600u},{0x6508u,0u},{0x6510u,0x6700u},{0x6518u,0u},
    {0x6600u,0x6800u},{0x6700u,0x6800u},{0x680cu,0x1111u},{0x6818u,0x2222u},
    {0x6708u,0x34000000u},{0x4010u,0xa000u},{0xa000u,0u},{0x4014u,0x100u},
    {0x4018u,0xa400u},{0x401cu,0xffffffffu},{0x4020u,0xa100u},{0xa100u,0xa201u},
    {0xa200u,0xa500u},{0xa500u,0xa600u},{0xa50cu,0u},{0xa41cu,0xc001u},{0xc118u,0u},
    {0x82e67a78u,0u},{0x82e67a7cu,0u}};
  constexpr char name[]="sharedqdlib::InputAxisData";
  for(U i=0;i<sizeof name;++i){o.m[0x8200fb54u+i]=static_cast<U>(name[i]);o.m[0xa600u+i]=static_cast<U>(name[i]);}
  check(TryBuildOriginalContextRun(0x82132320u,0x1000u,o)&&o.ReadByte(0x200cu)==1u&&!o.queries);
  o.m[0x3000u+920u]=0u;
  // The epsilon equality stops iteration and preserves the bit pattern;
  // the squared-vector predicate remains false for this tiny magnitude.
  check(TryBuildOriginalContextRun(0x82114f90u,0x1000u,o)&&o.ReadByte(0x210cu)==0u&&o.ReadWord(0x7000ffe0u)==0x34000000u&&o.queries==2u);
  o.m[0x1004u]=0x2000u;o.m[0x6708u]=0x3e800000u;
  check(TryBuildOriginalContextRun(0x82209c30u,0x1000u,o)&&o.ReadByte(0x200cu)==0u&&o.ReadByte(0x210cu)==1u&&o.queries==4u);
  check(o.retained==2u&&o.unretained==2u);
  o.m[0xa600u]='x';o.m[0x1004u]=0x2000u;
  check(TryBuildOriginalContextRun(0x822099d0u,0x1000u,o)&&o.ReadByte(0x210cu)==0u&&o.retained==2u&&o.queries==6u);
  check(o.acquired==4u&&o.released==4u);
  o.available=false;const auto reads=o.reads;
  check(!TryBuildOriginalContextRun(0x8217bb00u,0x1000u,o)&&!TryBuildOriginalContextRun(0x82209c34u,0x1000u,o)&&o.reads==reads&&o.acquired==4u);
  struct Missing{U ReadWord(U){std::abort();}} missing;
  check(!TryBuildOriginalContextRun(0x82209a98u,0x1000u,missing));
}
