#pragma once
#include "eor_original_vm_context_arguments.h"
#include <array>
#include <map>
#include <cstdlib>

inline void TestOriginalVmContextArguments(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  struct Ops{
    std::map<U,U> m;U allocated=0u,bound=0u;
    U ReadWord(U a){U v=0u;for(U i=0;i<4u;++i)v=(v<<8u)|ReadByte(a+i);return v;}
    U ReadByte(U a){return m.at(a);}
    void WriteByte(U a,U v){m[a]=v&255u;}
    void WriteWord(U a,U v){for(U i=0;i<4u;++i)WriteByte(a+i,v>>((3u-i)*8u));}
    U CallContextOwnerLookup(U,U,U){std::abort();}
    U LookupContextAttribute(U,U,U,U){std::abort();}
    U CallVmType(U,U){std::abort();}
    void DeleteContextAttribute(U,U,U){std::abort();}
    void ClearContextLookup(U){std::abort();}
    U TestContextOwnerClass(U,U){std::abort();}
    U AllocateVmValue(U n,U bucket){if(n!=bucket||(n!=16u&&n!=24u))std::abort();++allocated;return allocated==3u?0u:0x8000u+32u*allocated;}
    U ConstructContextInstance(U p,U owner){if(owner!=0x4000u)std::abort();++bound;return p;}
  } ops;
  const auto check=[](bool b){if(!b)std::abort();};
  constexpr U ctx=0x1000u,input=0x2000u,data=0x3000u,out=0x5000u,decoded=0x6000u,scratch=0x7000u;
  ops.WriteWord(ctx+72u,0x4000u);ops.WriteWord(ctx+152u,decoded);
  ops.WriteWord(input,data);ops.WriteWord(data-4u,8u);
  ops.WriteWord(decoded,0x11223344u);ops.WriteWord(decoded+4u,0xffffffffu);
  for(U a:{0x82ed29f8u,0x82ed2990u,0x82ed29c4u})ops.WriteWord(a,0xffffffffu);
  const std::array<U,8> types{1u,2u,3u,0u,4u,5u,6u,7u};
  const std::array<U,8> values{9u,0x3f800000u,123u,0xf24ba49fu,77u,88u,99u,111u};
  for(U i=0;i<types.size();++i){const auto r=data+24u*i;ops.WriteWord(r+4u,0u);ops.WriteWord(r+12u,types[i]);ops.WriteWord(r+16u,values[i]);}
  ops.WriteWord(0x8020u+12u,0xaabbccddu);
  BuildOriginalContextArguments(ctx,input,out,scratch,ops);
  check(ops.ReadWord(out)==7u&&ops.allocated==7u&&ops.bound==1u);
  for(U i=1;i<=7u;++i)check(ops.ReadWord(out+4u*i)==(i==3u?0u:0x8000u+32u*i));
  check(ops.ReadWord(0x8020u)==0x82000500u&&ops.ReadWord(0x8020u+12u)==0x01bbccddu);
  check(ops.ReadWord(0x8040u)==0x82000430u&&ops.ReadWord(0x8040u+12u)==0x3f800000u);
  check(ops.ReadWord(0x80a0u)==0x82000498u&&ops.ReadWord(0x80a0u+12u)==77u);
  check(ops.ReadWord(0x80c0u+12u)==88u&&ops.ReadWord(0x80e0u+12u)==99u);
  check(!ops.ReadWord(0x82ed29f8u)&&!ops.ReadWord(0x82ed2990u)&&ops.ReadWord(0x82ed29c4u)==2u);
  ops.WriteWord(input,0u);BuildOriginalContextArguments(ctx,input,out,scratch,ops);check(!ops.ReadWord(out)&&ops.allocated==7u);
  ops.WriteWord(input,data);ops.WriteWord(data-4u,0xffffffffu);BuildOriginalContextArguments(ctx,input,out,scratch,ops);check(!ops.ReadWord(out)&&ops.allocated==7u);
}
