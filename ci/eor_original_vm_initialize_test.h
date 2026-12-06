#pragma once
#include "eor_original_vm_initialize.h"
#include <cstdlib>
#include <map>
#include <vector>

inline void TestOriginalVmInitialization() {
  using namespace hulk::eor::source_fields;
  using U=std::uint32_t;
  const auto check=[](bool ok){if(!ok)std::abort();};
  struct Ops {
    std::map<U,U> m;std::vector<U> trace;
    U ReadWord(U a){return m.at(a);}
    void WriteWord(U a,U x){m.at(a)=x;}
    void WriteByte(U a,U x){m.at(a)=x&255u;}
    void RegisterInterpreterShutdown(U a){trace.push_back(a);}
    void RemoveVmAssociation(U a,U b,U c){trace.insert(trace.end(),{1u,a,b,c});}
    void AddVmAssociation(U a,U b,U c){trace.insert(trace.end(),{2u,a,b,c});}
  } ops;
  constexpr U vm=0x82e68630u,value=0x82ed2a38u;
  ops.m={{0x82e68628u,0u},{0x82e6b31cu,0x80u},{0x82e6b318u,0u},
    {0x82ed2a30u,0u},{0x82ed2a48u,0x40u},{0x82ed2a44u,0u},{0x82ed2a2cu,0xffffffffu},
    {value,0u},{value+4u,0u},{value+8u,0xffffffffu}};
  for(U offset:{0u,4u,5u,6u,24u,28u,32u,36u,40u,44u,48u,11444u,11448u,11452u,
      11456u,11460u,11464u,11468u,11472u,11476u,11480u,11484u,11488u,11492u})
    ops.m[vm+offset]=0xffffffffu;
  check(AcquireOriginalInitializedVm(ops)==vm);
  check(ops.m.at(vm+11460u)==value && ops.m.at(vm+11468u)==0xbf800000u && ops.m.at(vm+11476u)==0xffffffffu);
  check(ops.m.at(vm+11456u)==0u && ops.m.at(vm+11480u)==0u && ops.m.at(vm+6u)==0u);
  check(ops.m.at(value)==0x82072630u && ops.m.at(value+4u)==1u && ops.m.at(value+8u)==0u);
  check(ops.m.at(0x82ed2a2cu)==0u && ops.m.at(0x82e6b31cu)==0x81u && ops.m.at(0x82ed2a48u)==0x41u);
  check((ops.trace==std::vector<U>{0x82cc0720u,0x82cc02a8u}));
  const auto initialized=ops.m;
  check(AcquireOriginalInitializedVm(ops)==vm && ops.m==initialized && ops.trace.size()==2u);
  ops.trace.clear();ops.m[vm+11456u]=value;
  AssignOriginalVmAssociation(vm+11456u,0x6000u,ops);
  check(ops.m.at(vm+11456u)==0x6000u);
  check((ops.trace==std::vector<U>{1u,value,0u,vm+11456u,2u,0x6000u,0u,vm+11456u}));
  ClearOriginalVmAssociation(vm+11456u,ops);check(ops.m.at(vm+11456u)==0u);
}
