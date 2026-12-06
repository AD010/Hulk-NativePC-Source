#pragma once
#include "eor_original_vm_string_storage.h"
#include "eor_original_vm_value_conversion.h"
#include <cstdlib>
#include <map>
#include <vector>

inline void TestOriginalVmStringStorage() {
  using namespace hulk::eor::source_fields;
  using U=std::uint32_t;
  struct Ops {
    std::map<U,U> m;
    std::vector<U> trace;
    static void Check(bool ok){if(!ok)std::abort();}
    U ReadByte(U a){return m.at(a);}
    U ReadHalf(U a){return (ReadByte(a)<<8)|ReadByte(a+1u);}
    U ReadWord(U a){return (ReadHalf(a)<<16)|ReadHalf(a+2u);}
    void WriteByte(U a,U v){m.at(a)=v&255u;}
    void WriteHalf(U a,U v){WriteByte(a,v>>8);WriteByte(a+1u,v);}
    void WriteWord(U a,U v){WriteHalf(a,v>>16);WriteHalf(a+2u,v);}
    U AllocateVmStringPool(U n,U bucket){trace.insert(trace.end(),{1,n,bucket});return 0x4000u;}
    U AllocateVmStringHeap(U a,U b,U n){trace.insert(trace.end(),{2,a,b,n});return 0x5001u;}
    void ReleaseVmStringPool(U p,U n,U bucket){trace.insert(trace.end(),{3,p,n,bucket});}
    void ReleaseVmStringHeap(U p){trace.insert(trace.end(),{4,p});}
    void CopyVmStringBytes(U d,U s,U n){for(U i=0;i<n;++i)WriteByte(d+i,ReadByte(s+i));}
    U AllocateVmValue(U a,U b){Check(a==16u&&b==16u);return 0x2000u;}
    void CallVmStringFormatter(U method,U src,U buffer,U limit){Check(method==0x826b36a0u);FormatOriginalVmByteValue(src,buffer,limit,*this);}
    void AssignVmStringStorage(U slot,U text,U n){AssignOriginalVmStringStorage(slot,text,n,*this);}
  } ops;
  const auto check=Ops::Check;
  for(U start:{0x1000u,0x2000u,0x3000u,0x4000u,0x5000u,0x6000u})
    for(U i=0;i<512u;++i)ops.m[start+i]=0xaau;
  for(U i=0;i<4u;++i){ops.m[0x82ed3614u+i]=0u;ops.m[0x82000534u+i]=0u;}
  const char yes[]="true",no[]="false";
  for(U i=0;i<sizeof(yes);++i)ops.m[0x82000654u+i]=static_cast<U>(yes[i]);
  for(U i=0;i<sizeof(no);++i)ops.m[0x820474f4u+i]=static_cast<U>(no[i]);
  constexpr U slot=0x200cu,src=0x1000u,scratch=0x3000u;
  ops.WriteWord(src,0x82000500u);ops.WriteWord(0x82000534u,0x826b36a0u);
  for(U truth:{0u,255u}){
    ops.WriteByte(src+12u,truth);ops.trace.clear();
    check(ConvertOriginalVmByteValue(src,0x73u,scratch,ops)==0x2000u);
    check(ops.ReadWord(slot)==0x4002u && ops.ReadHalf(0x4000u)==8u);
    const char* expected=truth?yes:no;
    const U size=truth?5u:6u;
    for(U i=0;i<size;++i)check(ops.ReadByte(0x4002u+i)==static_cast<U>(expected[i]));
    for(U i=size;i<255u;++i)check(ops.ReadByte(scratch+8u+i)==0u);
    check((ops.trace==std::vector<U>{1,8,8}));
    ClearOriginalVmStringStorage(slot,ops);
    check(ops.ReadWord(slot)==kOriginalEmptyString);
    check((ops.trace==std::vector<U>{1,8,8,3,0x4000u,8,8}));
  }
  ops.trace.clear();AssignOriginalVmStringStorage(slot,0x6000u,125u,ops);
  check(ops.ReadWord(slot)==0x4002u && ops.ReadHalf(0x4000u)==128u);
  AssignOriginalVmStringStorage(slot,0x6000u,126u,ops);
  check(ops.ReadWord(slot)==0x5001u && ops.ReadByte(0x5000u+126u)==0u);
  ClearOriginalVmStringStorage(slot,ops);
  check((ops.trace==std::vector<U>{1,128,22,3,0x4000u,128,22,2,0,0,127,4,0x5001u}));
  check(ResolveOriginalVmString(0x5001u,ops)==0x5000u);
  ops.WriteWord(0x6000u,0x5000u);
  check(ResolveOriginalVmString(0x6000u,ops)==0x5000u);
  check(ResolveOriginalVmString(0x4002u,ops)==0x4002u);
  check(ResolveOriginalVmString(0x4003u,ops)==0x4003u);
  ops.WriteByte(0x3000u,0xaau);ops.WriteByte(0x3001u,0xaau);
  FormatOriginalVmByteValue(src,0x3000u,0u,ops);check(ops.ReadByte(0x3000u)==0xaau);
  FormatOriginalVmByteValue(src,0x3000u,1u,ops);check(ops.ReadByte(0x3000u)=='t'&&ops.ReadByte(0x3001u)==0xaau);
}
