#pragma once
#include "eor_original_vm_resource_descriptor.h"
#include <map>
#include <vector>
#include <cstdlib>

inline void TestOriginalVmResourceDescriptor(){
  using namespace hulk::eor::source_fields;using U=std::uint32_t;
  struct Ops{
    std::map<U,U> m;std::vector<U> calls,wire;std::size_t at=0;U allocation=0;bool assign=true;
    U ReadWord(U a){return m.at(a);} U ReadByte(U a){return m.at(a)&255u;} U ReadHalf(U a){return m.at(a)&65535u;}
    void WriteWord(U a,U v){m[a]=v;} void WriteByte(U a,U v){WriteWord(a,v&255u);} void WriteHalf(U a,U v){WriteWord(a,v&65535u);}
    U AllocateVmValue(U n,U b){calls.insert(calls.end(),{n,b});return allocation;}
    void ReleaseVmValue(U p,U n,U b){calls.insert(calls.end(),{p,n,b});}
    void ReleaseVmStringPool(U,U,U){std::abort();} void ReleaseVmStringHeap(U){std::abort();}
    bool TryAssignString(U p,U text,U n){if(ReadWord(p)!=kOriginalEmptyString)std::abort();calls.insert(calls.end(),{p,text,n});return assign;}
    void AssignVmStringStorage(U p,U text,U n){if(!TryAssignString(p,text,n))std::abort();}
    void CallVmArchiveWrite(U f,U p,U a,U n){if(f!=0x22222222u||p!=0x4000u)std::abort();wire.push_back(n==1u?ReadByte(a):ReadHalf(a));}
    void CallVmArchiveRead(U f,U p,U a,U n){if(f!=0x11111111u||p!=0x4000u)std::abort();if(n==1u)WriteByte(a,wire.at(at++));else WriteHalf(a,wire.at(at++));}
  } ops;
  const auto check=[](bool b){if(!b)std::abort();};
  constexpr U p=0x1000u,text=0x2000u,scratch=0x3000u,archive=0x4000u,category=0x5000u;
  ops.m[category]='x';ops.m[category+1u]=0;ops.m[text]='a';ops.m[text+1u]='b';ops.m[text+2u]=0;
  for(U i=0;i<15u;++i)ops.m[0x82e315dcu+4u*i]=category;
  check(!CreateGuardedVmResourceDescriptor(text,0u,ops)&&ops.calls.empty());
  check(!CreateGuardedVmResourceDescriptor(text,category,ops)&&(ops.calls==std::vector<U>{8,8}));
  ops.allocation=p;ops.assign=false;ops.calls.clear();
  check(!CreateGuardedVmResourceDescriptor(text,category,ops)&&(ops.calls==std::vector<U>{8,8,p,text,2,p,8,8}));
  ops.assign=true;ops.calls.clear();check(CreateOriginalVmResourceDescriptor(text,category,ops)==p&&ops.ReadWord(p+4u)==0u);
  check((ops.calls==std::vector<U>{8,8,p,text,2}));ReleaseOriginalVmResourceDescriptor(p,ops);
  check(CreateGuardedVmResourceDescriptor(0u,category,ops)==p&&ops.ReadWord(p+4u)==0u);ReleaseOriginalVmResourceDescriptor(p,ops);
  ops.m[archive]=0x6000u;ops.m[0x6008u]=0x11111111u;ops.m[0x600cu]=0x22222222u;
  for(U i=0;i<100u;++i){ops.WriteByte(text+i,65u);}ops.WriteByte(text+100u,0u);
  check(WriteOriginalVmArchiveText<false>(archive,text,scratch,ops)==101u&&ops.wire.size()==101u);
  constexpr U dst=0x7000u;
  for(U i=0;i<102u;++i)ops.WriteByte(dst+i,0x7eu);
  check(ReadOriginalVmArchiveText<false>(archive,dst,90u,scratch,ops)==101u&&ops.at==ops.wire.size());
  check(!ops.ReadByte(dst+79u)&&ops.ReadByte(dst+89u)==65u&&ops.ReadByte(dst+90u)==0x7eu);
  ops.at=0;check(ReadOriginalVmArchiveText<false>(archive,0u,0u,scratch,ops)==101u);
  ops.wire.clear();ops.at=0;ops.WriteHalf(text,0x1234u);ops.WriteHalf(text+2u,0xffffu);ops.WriteHalf(text+4u,0u);
  check(WriteOriginalVmArchiveText<true>(archive,text,scratch,ops)==3u&&(ops.wire==std::vector<U>{0x1234u,0xffffu,0u}));
  check(ReadOriginalVmArchiveText<true>(archive,dst,2u,scratch,ops)==3u&&ops.ReadHalf(dst)==0x1234u&&!ops.ReadHalf(dst+2u));
}
