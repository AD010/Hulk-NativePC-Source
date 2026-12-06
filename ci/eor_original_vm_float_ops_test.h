#pragma once
#include "eor_original_vm_float_ops.h"
#include <cstdlib>
#include <map>
#include <string_view>
#include <vector>

inline void TestOriginalVmFloatOps(){
  using namespace hulk::eor::source_fields;
  using U=std::uint32_t;
  struct Ops{
    std::map<U,U> m;std::vector<U> calls;U allocation=0;
    U ReadWord(U a){return m.at(a);} U ReadByte(U a){return m.at(a)&255u;}
    void WriteWord(U a,U v){m[a]=v;}
    U AllocateVmValue(U n,U b){calls.insert(calls.end(),{n,b});return allocation;}
    void CallVmValueObserver(U f,U n,U v){calls.insert(calls.end(),{f,n,v});}
    U CallVmType(U f,U p){calls.insert(calls.end(),{f,p});return m.at(p+20u);}
    void CallVmOwnedRelease(U f,U p){calls.insert(calls.end(),{f,p});}
    U CallVmOwnedClone(U f,U p){calls.insert(calls.end(),{f,p});return 0x9000u;}
  } ops;
  const auto check=[](bool b){if(!b)std::abort();};
  constexpr U p=0x1000u,q=0x1100u,text=0x2000u,scratch=0x3000u,node=0x4000u,vt=0x5000u;
  ops.m[0x82ed2990u]=0u;ops.m[0x82ed2ea0u]=0u;
  check(!CreateOriginalVmFloatValue(ops)&&!CreateOriginalVmReferenceValue(ops));
  check(!ConstructOriginalVmFloatValue(0u,ops)&&!ConstructOriginalVmReferenceValue(0u,ops));
  check((ops.calls==std::vector<U>{16u,16u,20u,20u}));ops.calls.clear();
  ops.allocation=p;check(CreateOriginalVmFloatValue(ops)==p&&ConstructOriginalVmFloatValue(q,ops)==q);
  ops.m[p+8u]=node;ops.m[node]=vt;ops.m[node+4u]=0u;ops.m[vt+8u]=0x12345678u;
  struct Case{std::string_view text;bool ok;U bits;};
  constexpr Case cases[]={{".",true,0u},{"f",true,0u},{"-f",true,0x80000000u},{"-.0",true,0x80000000u},{"+.5F",true,0x3f000000u},{"123",true,0x42f60000u},{"16777217",true,0x4b800000u},{"1.0+2",true,0x40000000u},{"1f-3",true,0xc0400000u},{"1.0,",false,0u},{"1e2",false,0u},{"0x12",false,0u},{"1f2",false,0u},{"1.0a",false,0u},{" 1",false,0u},{"",false,0u}};
  for(const auto& c:cases){
    for(std::size_t i=0;i<c.text.size();++i)ops.m[text+static_cast<U>(i)]=static_cast<unsigned char>(c.text[i]);
    ops.m[text+static_cast<U>(c.text.size())]=0u;ops.m[p+12u]=0xdeadbeefu;ops.calls.clear();
    check(ParseOriginalVmFloatValue(p,text,scratch,ops)==c.ok);
    check(ops.m.at(p+12u)==(c.ok?c.bits:0xdeadbeefu));
    check(ops.calls==(c.ok?std::vector<U>{0x12345678u,node,p}:std::vector<U>{}));
  }
  ops.m[0x82000430u+44u]=0x22222222u;ops.m[p+20u]=0x166u;ops.m[q+20u]=0x266u;
  ops.m[p+12u]=0u;ops.m[q+12u]=0x80000000u;
  check(!OriginalVmFloatTruth(p,ops)&&!OriginalVmFloatTruth(q,ops)&&EqualOriginalVmFloatValue(p,q,ops));
  ops.m[q+12u]=0x7fc12345u;ops.calls.clear();CopyOriginalVmFloatValue(p,q,ops);
  check(OriginalVmFloatTruth(p,ops)&&ops.ReadWord(p+12u)==0x7fc12345u&&(ops.calls==std::vector<U>{0x12345678u,node,p}));
  check(!EqualOriginalVmFloatValue(p,q,ops));
  DestroyOriginalVmFloatValue(p,ops);DestroyOriginalVmFloatValue(q,ops);check(!ops.ReadWord(0x82ed2990u));
  check(CreateOriginalVmReferenceValue(ops)==p&&ConstructOriginalVmReferenceValue(q,ops)==q);
  ops.m[p+8u]=node;ops.m[p+16u]=0x7000u;ops.m[0x7000u]=0x7100u;ops.m[0x7100u]=0x11111111u;
  ops.m[q+12u]=42u;ops.calls.clear();CopyOriginalVmReferenceValue(p,q,ops);
  check(ops.ReadWord(p+12u)==42u&&ops.ReadWord(p+16u)==0x7000u&&(ops.calls==std::vector<U>{0x12345678u,node,p}));
  ops.m[q+16u]=0x8000u;ops.m[0x8000u]=0x8100u;ops.m[0x8100u+36u]=0x22222222u;
  ops.m[0x8100u]=0x33333333u;ops.m[0x9000u]=0x9100u;ops.m[0x9100u]=0x44444444u;
  ops.calls.clear();CopyOriginalVmReferenceValue(p,q,ops);
  check(ops.ReadWord(p+16u)==0x9000u&&ops.ReadWord(q+16u)==0x8000u);
  check((ops.calls==std::vector<U>{0x11111111u,0x7000u,0x22222222u,0x8000u,0x12345678u,node,p}));
  ops.calls.clear();DestroyOriginalVmReferenceValue(p,ops);DestroyOriginalVmReferenceValue(q,ops);
  check(!ops.ReadWord(0x82ed2ea0u)&&(ops.calls==std::vector<U>{0x44444444u,0x9000u,0x33333333u,0x8000u}));
}
