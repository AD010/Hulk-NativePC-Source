#pragma once
#include "eor_original_vm_vector_ops.h"
#include <cstdlib>
#include <map>
#include <vector>
#include <string_view>

inline void TestOriginalVmVectorOps(){
  using namespace hulk::eor::source_fields;
  using U=std::uint32_t;
  struct Ops{
    std::map<U,U> m;std::vector<U> calls;U allocation=0;
    U ReadWord(U a){return m.at(a);} U ReadByte(U a){return m.at(a)&255u;}
    void WriteWord(U a,U v){m[a]=v;}
    U AllocateVmValue(U n,U b){calls.insert(calls.end(),{n,b});return allocation;}
    U CallVmType(U f,U p){calls.insert(calls.end(),{f,p});return m.at(p+40u);}
    void CallVmValueObserver(U f,U n,U v){calls.insert(calls.end(),{f,n,v});}
  } ops;
  const auto check=[](bool b){if(!b)std::abort();};
  constexpr U p=0x1000u,q=0x2000u,scratch=0x3000u,text=0x4000u,node=0x5000u,vt=0x6000u;
  ops.m={{0x82ed2e38u,0u},{0x82ed3de4u,0u}};
  const auto input=[&](std::string_view s){for(std::size_t i=0;i<s.size();++i)ops.m[text+static_cast<U>(i)]=static_cast<unsigned char>(s[i]);ops.m[text+static_cast<U>(s.size())]=0u;};
  for(bool four:{false,true}){
    ops.allocation=0;check(!CreateOriginalVmVectorValue(four,ops)&&!ConstructOriginalVmVectorValue(0u,four,ops));
    ops.allocation=p;ops.m[p+12u]=0xdeadbeefu;
    check(CreateOriginalVmVectorValue(four,ops)==p&&ConstructOriginalVmVectorValue(q,four,ops)==q);
    ops.m[p+8u]=node;ops.m[node]=vt;ops.m[node+4u]=0u;ops.m[vt+8u]=0x12345678u;
    input("[1, -2, .5, 4]ignored");ops.calls.clear();
    check(ParseOriginalVmVectorValue(p,text,four,scratch,ops));
    const U off=four?16u:12u;
    check(ops.ReadWord(p+off)==0x3f800000u&&ops.ReadWord(p+off+4u)==0xc0000000u&&ops.ReadWord(p+off+8u)==0x3f000000u);
    if(four)check(ops.ReadWord(p+12u)==0xdeadbeefu&&ops.ReadWord(p+28u)==0x40800000u);
    check((ops.calls==std::vector<U>{0x12345678u,node,p}));
    input("[9,8]");ops.calls.clear();check(!ParseOriginalVmVectorValue(p,text,four,scratch,ops));
    check(ops.calls.empty()&&ops.ReadWord(p+off)==0x3f800000u);
    CopyOriginalVmVectorValue(q,p,four,ops);
    if(four)check(!EqualOriginalVmVector4Value());
    else{
      ops.m[0x82000ed8u+44u]=0x87654321u;ops.m[p+40u]=0x176u;ops.m[q+40u]=0x276u;
      check(OriginalVmVector3Truth(p,ops)&&EqualOriginalVmVector3Value(p,q,ops));
      check((ops.calls==std::vector<U>{0x87654321u,q,0x87654321u,p}));
      ops.m[p+12u]=ops.m[q+12u]=0x7fc00000u;check(!EqualOriginalVmVector3Value(p,q,ops));
      for(U j=12u;j<24u;j+=4u)ops.m[p+j]=0x80000000u;
      check(!OriginalVmVector3Truth(p,ops));
    }
    DestroyOriginalVmVectorValue(p,four,ops);DestroyOriginalVmVectorValue(q,four,ops);
    check(!ops.ReadWord(0x82ed2e38u)&&!ops.ReadWord(0x82ed3de4u));
  }
}
