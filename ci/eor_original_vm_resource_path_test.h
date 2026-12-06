#pragma once
#include "eor_original_vm_resource_path.h"
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

inline void TestOriginalVmResourcePath(){
  using namespace hulk::eor::source_fields;using U=std::uint32_t;
  struct Ops{
    std::map<U,U> m;std::vector<U> trace;
    U ReadWord(U a){return m.at(a);} U ReadByte(U a){return m.at(a)&255u;}
    void WriteWord(U a,U v){m[a]=v;trace.insert(trace.end(),{a,v});}
    void CallVmValueObserver(U f,U p,U v){trace.insert(trace.end(),{f,p,v,ReadWord(v+12u)});}
  } ops;
  const auto check=[](bool b){if(!b)std::abort();};
  constexpr U p=0x1000u,text=0x4000u;
  ops.m={{p+8u,0x5000u},{p+12u,123u},{p+16u,0xdeadbeefu},{p+20u,5u},{0x5000u,0x6000u},{0x5004u,0u},{0x6008u,0x12345678u},{0x82e30c60u,0x8200246du},{0x8200246du,0u}};
  struct Case{std::string input,output;};
  const Case cases[]={{"",""},{".",""},{"..","."},{"C:/art/foo-bar.model","foo-bar"},{"a/b:c.ext","b:c"},{"x:y:z","z"},{"folder.v1/file","folder"},{"folder/file.","file"},{".hidden",""},{"folder/",""},{"1foo.ext","1foo"},{std::string(258,'a')+".x",std::string(258,'a')},{std::string(259,'a')+".x",std::string(259,'a')}};
  for(const auto& c:cases){
    for(U i=0;i<c.input.size();++i)ops.m[text+i]=static_cast<unsigned char>(c.input[i]);
    ops.m[text+static_cast<U>(c.input.size())]=0u;
    const auto result=NormalizeOriginalVmResourcePath(text,ops);
    check(result.length==c.output.size());
    for(U i=0;i<result.length;++i)check(result.bytes[i]==static_cast<unsigned char>(c.output[i]));
    check(!result.bytes[result.length]);
    const auto hash=HashOriginalVmResourcePath(result);ops.trace.clear();
    SetOriginalVmReferencePath(p,text,ops);
    std::vector<U> expected{p+12u,0u};
    if(!c.input.empty()&&c.input!=".")expected.insert(expected.end(),{p+12u,hash});
    expected.insert(expected.end(),{0x12345678u,0x5000u,p,hash});
    check(ops.trace==expected&&ops.ReadWord(p+12u)==hash&&ops.ReadWord(p+16u)==0xdeadbeefu&&ops.ReadWord(p+20u)==5u);
    if(c.output=="foo-bar")check(hash==0x126de0dau);
  }
  ops.trace.clear();SetOriginalVmReferencePath(p,0u,ops);
  check((ops.trace==std::vector<U>{p+12u,0u,0x12345678u,0x5000u,p,0u}));
}
