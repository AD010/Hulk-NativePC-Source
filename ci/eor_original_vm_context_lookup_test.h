#pragma once
#include "eor_original_vm_context_lookup.h"
#include "eor_original_vm_context_arguments.h"
#include <map>
#include <vector>
#include <cstdlib>

inline void TestOriginalVmContextLookup(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  struct Ops{
    std::map<U,U> m;std::vector<U> events;
    U ReadWord(U a){return m.at(a);} U ReadByte(U a){return m.at(a)&255u;}
    void WriteWord(U a,U v){m[a]=v;} void WriteByte(U a,U v){m[a]=v&255u;}
    void ReleaseContextLookupItem(U f,U p){if(f!=0x7777u||p!=0x9000u)std::abort();events.push_back(6u);}
    U CallContextMetadata(U f,U p){if(f!=0x2222u||p!=0x5000u)std::abort();return 0x6000u;}
    U CreateContextAttribute(U f){if(f!=0x1234u)std::abort();events.push_back(1u);return 0x8000u;}
    void BindContextOwnerSlot(U s,U p){if(s!=0x720cu||p!=0x5000u||ReadWord(s))std::abort();events.push_back(2u);WriteWord(s,p);}
    void InvokeContextAttributeBuilder(U f,U p){if(f!=0x5678u||p!=0x7200u||ReadWord(p)!=0x7004u||ReadWord(p+4u)!=0x8000u||ReadWord(p+8u)!=99u||ReadWord(p+12u)!=0x5000u||ReadWord(p+16u))std::abort();events.push_back(3u);WriteWord(0x800cu,42u);WriteWord(0x7000u,1u);WriteWord(0x7004u,0x9000u);}
    void ResetContextOwnerSlot(U p){if(p!=0x720cu&&p!=0x713cu&&p!=0x7138u)std::abort();events.push_back(p==0x720cu?4u:7u);WriteWord(p,0u);}
    U CallContextOwnerLookup(U,U,U){std::abort();}
    U LookupContextAttribute(U ctx,U owner,U id,U list){if(owner!=0x5000u)std::abort();return LookupOriginalContextAttribute(ctx,id,list,0x7118u,0x7180u,0x7200u,*this);}
    U CallVmType(U f,U p){if(f!=0x3333u||p!=0x8000u)std::abort();return 105u;}
    void DeleteContextAttribute(U f,U p,U flag){if(f!=0x4444u||p!=0x8000u||flag!=1u)std::abort();events.push_back(5u);}
    void ClearContextLookup(U list){ClearOriginalContextLookup(list,*this);}
    U TestContextOwnerClass(U owner,U expected){return TestOriginalContextOwnerClass(owner,expected,*this);}
  } ops;
  const auto check=[](bool b){if(!b)std::abort();};
  // Verify ASCII CRC fixture using the original reflected polynomial.
  for(U i=0;i<256u;++i){U v=i;for(U j=0;j<8u;++j)v=(v>>1u)^((v&1u)?0xedb88320u:0u);ops.m[0x82e30c68u+4u*i]=v;}
  constexpr U ctx=0x1000u,record=0x2000u,output=0x3000u,list=0x7000u;
  ops.m.insert({{ctx+48u,0x4000u},{ctx+52u,0u},{ctx+56u,0x4040u},{ctx+60u,0u},{ctx+72u,0x5000u},{ctx+180u,99u},{0x401cu,0xa001u},{0x405cu,0xa100u},{0xa100u,0xb000u},{0xa020u,1u},{0xb024u,2u},{0x5000u,0x5100u},{0x5108u,0x2222u},{0x6018u,0x6040u},{0x6058u,0u},{0x82e51e3cu,0xc000u},{0xc000u,1u},{0xc004u,0xd000u},{0xc01cu,0xc100u},{0xc100u,2u},{0xc104u,0xd100u},{0xc11cu,0u},{0xd000u,0xe000u},{0xd004u,0x5678u},{0xd008u,0xe100u},{0xd00cu,0xe200u},{0xd010u,0u},{0xd100u,0xe000u},{0xd104u,0x5678u},{0xd108u,0xe100u},{0xd10cu,0xe200u},{0xd110u,0u},{0xe100u,122u},{0xe101u,0u},{0xe200u,105u},{0x82ed2038u+4u*105u,0xf000u},{0xf000u,0x1234u},{0x8000u,0x8100u},{0x812cu,0x3333u},{0x8118u,0x4444u},{0x9000u,0x9100u},{0x9100u,0x7777u},{record+4u,1u},{record+12u,1u},{record+20u,0xf24ba49fu}});
  const char name[]="Health-1";for(U i=0;i<sizeof name;++i)ops.m[0xe000u+i]=static_cast<unsigned char>(name[i]);
  const auto id=HashOriginalContextAttributeName(0xe000u,ops);check(id==0x9b7c2e36u);
  check(TestOriginalContextOwnerClass(0x5000u,0x6040u,ops)&&!TestOriginalContextOwnerClass(0x5000u,0x6080u,ops));
  ops.WriteWord(record+16u,id);
  for(U trial=0;trial<3u;++trial){
    ops.events.clear();ops.WriteWord(output,0xdeadbeefu);ops.WriteWord(output+4u,0xabcdef01u);
    ops.WriteWord(0xa020u,trial==0u?1u:3u);ops.WriteWord(0xb024u,trial==2u?3u:2u);
    const bool ok=DecodeOriginalContextArgument(ctx,record,output,list,ops);
    if(trial<2u){check(ok&&ops.ReadWord(output)==42u&&ops.ReadWord(output+4u)==1u);check(ops.events==std::vector<U>{1u,2u,3u,4u,7u,7u,5u,6u});}
    else{check(!ok&&ops.ReadWord(output)==0xdeadbeefu&&ops.ReadWord(output+4u)==0xabcdef01u);check(ops.events==std::vector<U>{7u,7u});}
    check(!ops.ReadWord(0x7138u)&&!ops.ReadWord(0x713cu));
  }
}
