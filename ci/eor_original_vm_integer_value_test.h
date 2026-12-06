#pragma once
#include "eor_original_vm_integer_value.h"
#include <cstdlib>
#include <map>
#include <vector>
#include <string_view>

inline void TestOriginalVmIntegerValue(){
  using namespace hulk::eor::source_fields;
  using U=std::uint32_t;
  struct Ops{
    std::map<U,U> m;std::vector<U> calls;U allocated=0;
    U ReadWord(U p){return m.at(p);} U ReadByte(U p){return m.at(p)&255u;}
    void WriteWord(U p,U v){m[p]=v;} void WriteByte(U p,U v){m[p]=v&255u;}
    U AllocateVmValue(U n,U b){calls.insert(calls.end(),{n,b});return allocated;}
    U CallVmType(U f,U p){calls.insert(calls.end(),{f,p});return m.at(p+16u);}
    void CallVmValueObserver(U f,U n,U v){calls.insert(calls.end(),{f,n,v});}
  } ops;
  const auto check=[](bool b){if(!b)std::abort();};
  constexpr U p=0x1000u,q=0x1100u,text=0x2000u,scratch=0x3000u,node=0x4000u,vt=0x5000u;
  ops.m[0x82ed29c4u]=0u;
  check(!CreateOriginalVmIntegerValue(ops)&&!ConstructOriginalVmIntegerValue(0u,ops));
  check((ops.calls==std::vector<U>{16u,16u}));ops.calls.clear();
  ops.allocated=p;check(CreateOriginalVmIntegerValue(ops)==p&&ConstructOriginalVmIntegerValue(q,ops)==q);
  check(ops.m.at(0x82ed29c4u)==2u&&ops.m.at(p+4u)==1u&&ops.m.at(p+12u)==0u&&!OriginalVmIntegerTruth(p,ops));
  ops.m[p+8u]=node;ops.m[node]=vt;ops.m[node+4u]=0u;ops.m[vt+8u]=0x12345678u;
  struct Case{std::string_view text;bool ok;U result;};
  constexpr Case cases[]={{"0",true,0u},{"-2147483648",true,0x80000000u},{"4294967296",true,0u},{"-4294967297",true,0xffffffffu},{"0XFFFFFFFF",true,0xffffffffu},{"0x100000000",true,0u},{"+17",true,17u},{"09",true,9u},{"0x",false,0u},{"0xffG",false,0u},{"12_",false,0u},{"12!",false,0u},{" 12",false,0u},{"12 ",false,0u},{"-0x1",false,0u},{"",false,0u},{"0xFF,",false,0u}};
  for(const auto& c:cases){
    for(std::size_t i=0;i<c.text.size();++i)ops.m[text+static_cast<U>(i)]=static_cast<unsigned char>(c.text[i]);
    ops.m[text+static_cast<U>(c.text.size())]=0u;ops.m[text+static_cast<U>(c.text.size())+1u]=0u;
    ops.m[p+12u]=0xdeadbeefu;ops.calls.clear();
    check(ParseOriginalVmIntegerValue(p,text,scratch,ops)==c.ok);
    check(ops.m.at(p+12u)==(c.ok?c.result:0xdeadbeefu));
    check(ops.calls==(c.ok?std::vector<U>{0x12345678u,node,p}:std::vector<U>{}));
  }
  ops.m[q+12u]=0xffffffffu;ops.calls.clear();CopyOriginalVmIntegerValue(p,q,ops);
  check(OriginalVmIntegerTruth(p,ops)&&ops.m.at(p+12u)==0xffffffffu&&(ops.calls==std::vector<U>{0x12345678u,node,p}));
  ops.m[0x82000498u+44u]=0x87654321u;ops.m[p+16u]=0x169u;ops.m[q+16u]=0x269u;ops.calls.clear();
  check(EqualOriginalVmIntegerValue(p,q,ops)&&(ops.calls==std::vector<U>{0x87654321u,q,0x87654321u,p}));
  ops.m[q+16u]=0x73u;check(!EqualOriginalVmIntegerValue(p,q,ops));
  ops.m[q+16u]=0x69u;ops.m[q+12u]=0u;check(!EqualOriginalVmIntegerValue(p,q,ops));
  DestroyOriginalVmScalarValue(p,false,ops);DestroyOriginalVmScalarValue(q,false,ops);check(!ops.m.at(0x82ed29c4u));
}
