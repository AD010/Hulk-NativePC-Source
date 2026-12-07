#pragma once
#include "eor_original_vm_instance_queries.h"
#include <map>
#include <array>
#include <vector>
#include <cstdlib>

inline void TestOriginalVmInstanceQueries(){
  using namespace hulk::eor::source_fields;using U=std::uint32_t;
  using Event=std::array<U,6>;
  struct Ops{
    std::map<U,U> m;std::vector<Event> trace;
    U ReadWord(U a){return m.at(a);} U ReadHalf(U a){return ReadWord(a)&65535u;}
    U CallVmType(U method,U object){trace.push_back({1u,method,object,0u,0u,0u});if(object==0x1100u)m[0x1000u]=0x2200u;else m[0x110cu]=m.at(0x100cu);return 0xffff0070u;}
    U CallContextOwnerLookup(U method,U owner,U id){trace.push_back({2u,method,owner,id,0u,0u});return 0x4000u;}
    U CallInstanceTextFallback(U method,U a,U b,U c){trace.push_back({3u,method,a,b,c,0u});return a;}
    U CallInstanceTextFormat(U method,U a,U b,U c,U d){trace.push_back({4u,method,a,b,c,d});return 17u;}
    U CallInstanceTextHook(U method,U p,U output,U arg,U owner){trace.push_back({5u,method,p,output,arg,owner});if(method!=0x825b8b20u)std::abort();return DispatchOriginalVmInstalledInstanceText(p,output,arg,*this);}
  } ops;
  const auto check=[](bool b){if(!b)std::abort();};
  constexpr U a=0x1000u,b=0x1100u,out=0x3000u,context=0x5000u;
  ops.m={{a,0x2000u},{b,0x2100u},{a+12u,0x4000u},{b+12u,0u},{0x202cu,1u},{0x212cu,2u},{0x222cu,3u},{a+20u,0u},{0x82ed2de0u,0u},{context+72u,0x4000u},{0x4000u,0x6000u},{0x6000u+408u,0xabcdef01u}};
  check(EqualOriginalVmInstanceOwner(a,b,ops));
  check(ops.trace==std::vector<Event>{{1u,2u,b,0u,0u,0u},{1u,3u,a,0u,0u,0u}});
  ops.trace.clear();
  check(!LastOriginalVmInstanceIdentifier(a+20u,ops));ops.m[a+20u]=0x7000u;ops.m[0x7000u]=42u;
  check(LastOriginalVmInstanceIdentifier(a+20u,ops)==42u);
  check(!ResolveOriginalVmContextOwner(context,0u,ops)&&!ResolveOriginalVmContextOwner(context,1u,ops));
  check(ResolveOriginalVmContextOwner(context,0xf24ba49fu,ops)==0x4000u&&ops.trace.empty());
  check(ResolveOriginalVmContextOwner(context,0xde32e3deu,ops)==0x4000u);
  check(ops.trace==std::vector<Event>{{2u,0xabcdef01u,0x4000u,0xde32e3deu,0u,0u}});
  ops.trace.clear();
  check(DispatchOriginalVmInstanceText(a,out,32u,ops)==17u);
  check(ops.trace==std::vector<Event>{{4u,0x8273d2a8u,out,32u,0x82072888u,0x4000u}});
  ops.trace.clear();ops.m[0x82ed2de0u]=0x825b8b20u;
  check(DispatchOriginalVmInstanceText(a,out,32u,ops)==17u);
  check(ops.trace==std::vector<Event>{{5u,0x825b8b20u,a,out,32u,0x4000u},{4u,0x8273d2a8u,out,32u,0x82042fd0u,0x8200246du}});
  ops.trace.clear();ops.m[a+12u]=0u;ops.m.erase(0x82ed2de0u);
  check(DispatchOriginalVmInstanceText(a,out,2u,ops)==out);
  check(DispatchOriginalVmInstalledInstanceText(a,out,2u,ops)==out);
  check(ops.trace==std::vector<Event>{{3u,0x82739660u,out,0x82063514u,2u,0u},{3u,0x82739660u,out,0x82063514u,5u,0u}});
}
