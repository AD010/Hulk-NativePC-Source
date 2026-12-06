#pragma once
#include "eor_original_vm_reference_ops.h"
#include <cstdlib>
#include <map>
#include <vector>
#include <string_view>

inline void TestOriginalVmReferenceOps(){
  using namespace hulk::eor::source_fields;
  using U=std::uint32_t;
  struct Ops{
    std::map<U,U> m;std::vector<U> calls;
    U ReadWord(U a){return m.at(a);} U ReadByte(U a){return m.at(a)&255u;}
    void WriteWord(U a,U v){m[a]=v;}
    void CallVmValueObserver(U f,U n,U v){calls.insert(calls.end(),{f,n,v});}
    U CallVmType(U f,U p){calls.insert(calls.end(),{f,p});return m.at(p+40u);}
  } ops;
  const auto check=[](bool b){if(!b)std::abort();};
  constexpr U p=0x1000u,q=0x2000u,scratch=0x3000u,text=0x4000u,node=0x5000u,vt=0x6000u;
  const auto input=[&](std::string_view s){for(std::size_t i=0;i<s.size();++i)ops.m[text+static_cast<U>(i)]=static_cast<unsigned char>(s[i]);ops.m[text+static_cast<U>(s.size())]=0u;ops.m[text+static_cast<U>(s.size())+1u]=0u;};
  input("foo-bar");const U hash=HashOriginalVmIdentifier(text,ops);
  input("FOO_BAR");check(HashOriginalVmIdentifier(text,ops)==hash&&OriginalVmIdentifierLength(text,ops)==7u);
  input("1foo");const U leading=HashOriginalVmIdentifier(text,ops);check(OriginalVmIdentifierLength(text,ops)==0u);
  input("1FOO");check(HashOriginalVmIdentifier(text,ops)==leading);
  input("");check(!HashOriginalVmIdentifier(text,ops));
  ops.m[p]=ops.m[q]=0x82001cf8u;ops.m[p+8u]=node;ops.m[p+16u]=0xdeadbeefu;
  ops.m[node]=vt;ops.m[node+4u]=0u;ops.m[vt+8u]=0x12345678u;
  struct Case{std::string_view text;bool ok;U expected;};
  const Case cases[]={{"'foo-bar'",true,hash},{"'1FOO'",true,leading},{"''",true,0u},{"NOTHING",true,0u},{"nothing!",false,0u},{"nothing0",false,0u},{"0xFFFFFFFF",true,0xffffffffu},{"-1",true,0xffffffffu},{"4294967296",true,0u},{"'foo",false,0u},{"'foo'!",false,0u},{"foo",false,0u},{"0x1!",false,0u},{"",false,0u}};
  for(const auto& c:cases){input(c.text);ops.m[p+12u]=0xabcdef01u;ops.calls.clear();check(ParseOriginalVmReferenceValue(p,text,scratch,ops)==c.ok);
    check(ops.ReadWord(p+12u)==(c.ok?c.expected:0xabcdef01u)&&ops.ReadWord(p+16u)==0xdeadbeefu);
    check(ops.calls==(c.ok?std::vector<U>{0x12345678u,node,p}:std::vector<U>{}));}
  ops.m[0x82001cf8u+44u]=0x87654321u;ops.m[p+40u]=0x172u;ops.m[q+40u]=0x272u;ops.m[q+12u]=ops.m[p+12u];ops.calls.clear();
  check(OriginalVmReferenceTruth(p,ops)&&EqualOriginalVmReferenceValue(p,q,ops));
  check((ops.calls==std::vector<U>{0x87654321u,q,0x87654321u,p}));ops.m[p+12u]=0u;
  check(!OriginalVmReferenceTruth(p,ops)&&!EqualOriginalVmReferenceValue(p,q,ops));
}
