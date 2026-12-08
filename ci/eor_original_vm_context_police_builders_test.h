#pragma once
#include "eor_original_vm_context_police_builders.h"
#include <bit>
#include <cmath>
#include <cstdlib>
#include <map>
#include <vector>

inline void TestOriginalVmContextPoliceTurn(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  struct Ops{
    std::map<U,U> m;std::vector<U> methods;U reads=0u,angles=0u,yaw=0u,turns=0u;
    U ReadWord(U a){++reads;return m.at(a);}
    double CallPoliceAtan2(float a,float b){++angles;return std::atan2(static_cast<double>(a),static_cast<double>(b));}
    U CallPoliceFacingVector(U method,U owner,U slot){
      if(owner!=0x2000u||slot!=methods.size())std::abort();
      methods.push_back(method);m[owner]=slot?0x3300u:0x3200u;return slot?0x4010u:0x4000u;
    }
    void CallPoliceTurn(U method,U owner,U x,U y,U z){
      if(method!=0x3333u||owner!=0x2000u||x||z)std::abort();
      yaw=y;++turns;
    }
  };
  const auto check=[](bool b){if(!b)std::abort();};
  for(U method:{0x8218ca40u,0x82464318u}){
    Ops o;
    o.m={{0x100cu,0x2000u},{0x2000u,0x3100u},{0x2000u+440u,0x5000u},
         {0x3100u+504u,0x1111u},{0x3200u+504u,0x2222u},{0x3300u+424u,0x3333u},
         {0x2000u+80u,0u},{0x2000u+88u,0u},{0x5000u+80u,0x3f800000u},
         {0x5000u+84u,0x42c80000u},{0x5000u+88u,0u},{0x4008u,0x3f800000u},{0x4010u,0u},
         {0x82002408u,0x40c90fdbu},{0x820005a0u,0u},{0x8200244cu,0xc0490fdbu},
         {0x82068c74u,0x40490fdbu},{0x82042df8u,0x40490fdbu}};
    check(!TryBuildOriginalContextPoliceTurn(method+4u,0x1000u,o)&&o.reads==0u);
    check(TryBuildOriginalContextPoliceTurn(method,0x1000u,o));
    check(o.methods==std::vector<U>{0x1111u,0x2222u}&&o.angles==2u&&o.turns==1u&&o.yaw==0x3fc90fdbu);
    o.m[0x2000u+440u]=0u;const auto prior=o.reads;
    check(TryBuildOriginalContextPoliceTurn(method,0x1000u,o)&&o.reads==prior+2u&&o.turns==1u&&o.angles==2u);
    // Positive and negative inputs are range reduced before subtraction.
    check(OriginalPoliceAngleDifference(0.0f,std::bit_cast<float>(0xc0490fdbu),o)==std::bit_cast<float>(0x40490fdbu));
  }
  struct Missing{U reads=0u;U ReadWord(U){++reads;return 0u;}}missing;
  check(!TryBuildOriginalContextPoliceTurn(0x82464318u,0x1000u,missing)&&!missing.reads);
}
