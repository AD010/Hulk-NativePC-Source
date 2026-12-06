#pragma once
#include "eor_original_vm_instance_copy.h"
#include <map>
#include <vector>
#include <cstdlib>

inline void TestOriginalVmInstanceCopy(){
  using namespace hulk::eor::source_fields;using U=std::uint32_t;
  struct Ops{
    std::map<U,U> m;std::vector<U> alloc,released;std::size_t i=0;
    U ReadWord(U p){return m.at(p);} U ReadByte(U p){return m.at(p)&255u;}
    void WriteWord(U p,U v){m[p]=v;} void WriteByte(U p,U v){WriteWord(p,v&255u);}
    U AllocateVmValue(U n,U b){if(n!=b)std::abort();return alloc.at(i++);}
    void ReleaseVmValue(U p,U n,U b){if(n!=b)std::abort();released.push_back(p);}
  } ops;
  const auto check=[](bool b){if(!b)std::abort();};
  constexpr U src=0x1000u,dst=0x1100u;
  ops.m={{0x82ed2de4u,0u},{0x82ed2ea0u,0u},{0x82ed29f8u,0u},{src+16u,0x12345678u},{dst+16u,0xdeadbeefu}};
  InitializeOriginalVmInstanceReference(src,ops);
  ops.alloc={0x2000u,0x2010u,0x2020u};
  for(U v:{17u,0u,42u})check(AppendOriginalVmInstanceNode(src+20u,v,ops));
  const auto snapshot=[&](U p){std::vector<U> v;for(auto n=ops.ReadWord(p+20u);n;n=ops.ReadWord(n+8u))v.push_back(ops.ReadWord(n));return v;};
  const std::vector<U> reverse{42u,0u,17u};
  ops.alloc={dst,0x3000u,0u};ops.i=0;
  check(!ConvertGuardedVmInstanceReference(src,'p',ops)&&snapshot(src)==reverse&&ops.ReadWord(0x82ed2de4u)==1u);
  check((ops.released==std::vector<U>{0x3000u,dst}));
  ops.alloc={dst,0x3000u,0x3010u,0x3020u,0x4000u,0x4100u};ops.i=0;ops.released.clear();
  check(ConvertGuardedVmInstanceReference(src,'p',ops)==dst&&snapshot(dst)==reverse&&ops.ReadWord(dst+16u)==0xdeadbeefu);
  check(ConvertGuardedVmInstanceReference(src,'r',ops)==0x4000u&&ops.ReadWord(0x400cu)==42u);
  check(ConvertGuardedVmInstanceReference(src,'b',ops)==0x4100u&&!ops.ReadByte(0x410cu));
  check(!ConvertGuardedVmInstanceReference(src,'s',ops));
  ops.WriteWord(src+12u,0x5000u);check(!ConvertGuardedVmInstanceReference(src,'p',ops));
  ops.WriteWord(dst+12u,0x6000u);ops.alloc={0x3100u,0u,0x3120u};ops.i=0;std::vector<U> calls;
  CopyOriginalVmInstanceReference(dst,src,ops,[&](U o,U v,U s){calls.insert(calls.end(),{1,o,v,s});},[&](U o,U v,U s){calls.insert(calls.end(),{2,o,v,s});},[&](U p){calls.insert(calls.end(),{3,p});});
  check((snapshot(dst)==std::vector<U>{42,17})&&ops.ReadWord(dst+12u)==0x5000u&&ops.ReadWord(dst+16u)==0xdeadbeefu);
  check((calls==std::vector<U>{1,0x6000,0,dst+12,2,0x5000,0,dst+12,3,dst}));
}
