#pragma once
#include "eor_original_vm_association_mutation.h"
#include <cstdlib>
#include <map>
#include <vector>

inline void TestOriginalVmAssociationMutation() {
  using namespace hulk::eor::source_fields;
  using U=std::uint32_t;
  const auto check=[](bool ok){if(!ok)std::abort();};
  struct Ops {
    std::map<U,U> m;std::vector<U> trace;U alloc=0,insert=0;
    U ReadWord(U a){return m.at(a);} U ReadByte(U a){return m.at(a);}
    void WriteWord(U a,U v){m.at(a)=v;}
    void EraseAssociationTree(U a,U b){trace.insert(trace.end(),{2u,a,b});m.at(a)=m.at(a+4u)=m.at(b+16u);}
    void DestroyAssociationTable(U a,U b){trace.insert(trace.end(),{3u,a,b});}
    U AllocateAssociationTable(U a,U b){trace.insert(trace.end(),{4u,a,b});return 0x3000u+0x100u*alloc++;}
    U InsertAssociationTree(U a,U b,U c,U d){trace.insert(trace.end(),{5u,a,b,c,d});const U p=0x9000u+0x40u*insert++;m.at(a)=m.at(a+4u)=p;m.at(p+20u)=b;m.at(p+24u)=c;return p;}
  } ops;
  constexpr U owner=0x2000u,key=0x2100u,table=0x3000u,peer=0x3100u,scratch=0x1050u;
  ops.m={{owner+4u,0u},{key+4u,0u}};
  for(U a:{table,peer})for(U off:{0u,4u,8u,12u,16u})ops.m[a+off]=0u;
  for(U i=0;i<4u;++i)for(U off:{0u,4u,16u,20u,24u})ops.m[0x9000u+0x40u*i+off]=0u;
  for(U i=0;i<8u;++i)ops.m[scratch+4u*i]=0u;
  AddOriginalVmAssociation(owner,2u,key,scratch,ops);
  check(ops.m.at(owner+4u)==table && ops.m.at(key+4u)==peer);
  check(ops.m.at(0x9014u)==2u && ops.m.at(0x9018u)==key);
  check(ops.m.at(0x9094u)==1u && ops.m.at(0x9098u)==owner);
  check((ops.trace==std::vector<U>{4,20,20,5,table,2,key,1,5,table+8,key,0x9000,1,
      4,20,20,5,peer,1,owner,1,5,peer+8,owner,0x9080,1}));
  ops.trace.clear();RemoveOriginalVmAssociation(owner,3u,key,scratch,ops);check(ops.trace.empty());
  RemoveOriginalVmAssociation(owner,2u,key,scratch,ops);
  check(!ops.m.at(owner+4u) && !ops.m.at(key+4u));
  check((ops.trace==std::vector<U>{2,table,0x9000,2,table+8,0x9040,
      2,peer,0x9080,2,peer+8,0x90c0,3,peer,1,3,table,1}));
}
