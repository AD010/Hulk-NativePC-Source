#pragma once
#include "eor_original_vm_instance_reference.h"
#include <map>
#include <vector>
#include <cstdlib>

inline void TestOriginalVmInstanceReference(){
  using namespace hulk::eor::source_fields;using U=std::uint32_t;
  struct Ops{
    std::map<U,U> m;std::vector<U> calls,allocation;std::size_t next=0;
    U ReadWord(U p){return m.at(p);} U ReadByte(U p){return m.at(p)&255u;}
    void WriteWord(U p,U v){m[p]=v;}
    U AllocateVmValue(U n,U b){calls.insert(calls.end(),{1u,n,b});return allocation.at(next++);}
    void ReleaseVmValue(U p,U n,U b){calls.insert(calls.end(),{2u,p,n,b});}
  } ops;
  const auto check=[](bool b){if(!b)std::abort();};
  constexpr U p=0x1000u,slot=p+20u;
  const char self[]="this";for(U i=0;i<sizeof self;++i)ops.m[0x820728e8u+i]=static_cast<U>(self[i]);
  ops.m[0x82ed2de4u]=ops.m[0x82ed2de8u]=0u;ops.m[p+16u]=0xdeadbeefu;
  check(!CreateGuardedVmInstanceReference(true,ops)&&ops.calls.empty());
  InitializeOriginalVmThisIdentifier(ops);const auto id=ops.ReadWord(0x82ed2de8u);check(id==0xc87b6f93u);
  ops.allocation={0u,p,0u,p,0x2000u,0x2010u,0x2020u,0u};
  check(!CreateGuardedVmInstanceReference(false,ops));
  check(!CreateGuardedVmInstanceReference(true,ops)&&!ops.ReadWord(0x82ed2de4u));
  check(CreateGuardedVmInstanceReference(true,ops)==p&&ops.ReadWord(p)==0x82072898u&&ops.ReadWord(p+16u)==0xdeadbeefu);
  check(!OriginalVmInstanceTruth(p,ops)&&CountOriginalVmInstanceNodes(slot,ops)==1u&&FindOriginalVmInstanceNode(slot,id,ops)==0x2000u);
  check(AppendOriginalVmInstanceNode(slot,13u,ops)&&PrependOriginalVmInstanceNode(slot,17u,ops));
  check(CountOriginalVmInstanceNodes(slot,ops)==3u&&ops.ReadWord(slot)==0x2010u&&ops.ReadWord(0x2014u)==0x2020u&&ops.ReadWord(0x2024u)==0x2000u&&ops.ReadWord(0x2004u)==0x2010u);
  const auto before=ops.m;check(!AppendOriginalVmInstanceNode(slot,42u,ops)&&ops.m==before);
  ops.WriteWord(p+12u,0x3000u);check(OriginalVmInstanceTruth(p,ops));ops.calls.clear();
  const auto unregister=[&](U owner,U arg,U field){check(owner==0x3000u&&!arg&&field==p+12u);check(!ops.ReadWord(slot)&&!ops.ReadWord(0x82ed2de4u));ops.calls.insert(ops.calls.end(),{3u,owner,arg,field});};
  check(DeleteOriginalVmInstanceReference(p,3u,ops,unregister)==p);
  check((ops.calls==std::vector<U>{2,0x2020,12,12,2,0x2000,12,12,2,0x2010,12,12,3,0x3000,0,p+12u,2,p,24,24}));
  check(ops.ReadWord(p)==0x82001288u&&!ops.ReadWord(p+12u)&&!ops.ReadWord(slot)&&!ops.ReadWord(0x82ed2de4u));
}
