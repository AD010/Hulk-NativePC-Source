#pragma once
#include "eor_original_vm_resource_expression.h"
#include <map>
#include <vector>
#include <cstdlib>
#include <string_view>

inline void TestOriginalVmResourceExpression(){
  using namespace hulk::eor::source_fields;using U=std::uint32_t;
  struct Ops{
    std::map<U,U> m;std::vector<U> calls;bool fail_descriptor=false,fail_value=false,fail_assign=false;
    U ReadWord(U a){return m.at(a);} U ReadByte(U a){return m.at(a)&255u;} U ReadHalf(U a){return m.at(a)&65535u;}
    void WriteWord(U a,U v){m[a]=v;} void WriteByte(U a,U v){WriteWord(a,v&255u);}
    U AllocateVmValue(U n,U b){calls.insert(calls.end(),{1u,n,b});return n==8u?(fail_descriptor?0u:0x2000u):(fail_value?0u:0x3000u);}
    void ReleaseVmValue(U p,U n,U b){calls.insert(calls.end(),{2u,p,n,b});}
    bool TryAssignString(U p,U text,U n){calls.insert(calls.end(),{3u,p,n});if(fail_assign)return false;if(n){WriteWord(p,0x6002u);WriteWord(0x6000u,32u);for(U i=0;i<n;++i)WriteByte(0x6002u+i,ReadByte(text+i));WriteByte(0x6002u+n,0u);}return true;}
    void ReleaseVmStringPool(U p,U n,U b){calls.insert(calls.end(),{4u,p,n,b});}
    void ReleaseVmStringHeap(U){std::abort();}
    void CallVmValueObserver(U,U,U){std::abort();}
    void Text(U p,std::string_view s){for(U i=0;i<s.size();++i)WriteByte(p+i,static_cast<unsigned char>(s[i]));WriteByte(p+static_cast<U>(s.size()),0u);}
  } ops;
  const auto check=[](bool ok){if(!ok)std::abort();};
  constexpr U cursor=0x1000u,text=0x4000u,scratch=0x5000u;
  ops.Text(0x7000u,"model");for(U i=0;i<15u;++i)ops.WriteWord(0x82e315dcu+4u*i,0x7000u);
  ops.WriteWord(0x82ed2ea0u,0u);ops.WriteWord(0x82ed3130u,0u);
  ops.WriteWord(0x82e30c60u,0x8200246du);ops.WriteByte(0x8200246du,0u);
  const auto input=[&](std::string_view s){ops.Text(text,s);ops.WriteWord(cursor,text);ops.calls.clear();};
  input("\t'foo-bar.model' As MODEL;");
  OriginalVmResourceExpression r{};check(ScanOriginalVmResourceExpression(text,r,ops)&&r.path_length==13u&&r.category_length==5u&&ops.ReadByte(r.end)==';');
  check(!ParseGuardedVmResourceExpression(cursor,scratch,2u,ops,ops)&&ops.ReadWord(cursor)==text&&ops.calls.empty());
  ops.fail_descriptor=true;check(!ParseGuardedVmResourceExpression(cursor,scratch,128u,ops,ops)&&ops.ReadWord(cursor)==text&&(ops.calls==std::vector<U>{1,8,8}));
  ops.fail_descriptor=false;ops.fail_assign=true;ops.calls.clear();
  check(!ParseGuardedVmResourceExpression(cursor,scratch,128u,ops,ops)&&ops.ReadWord(cursor)==text&&(ops.calls==std::vector<U>{1,8,8,3,0x2000,13,2,0x2000,8,8}));
  ops.fail_assign=false;ops.fail_value=true;ops.calls.clear();
  const std::vector<U> lifecycle{1,8,8,3,0x2000,13,1,24,24,4,0x6000,32,32,2,0x2000,8,8};
  check(!ParseGuardedVmResourceExpression(cursor,scratch,128u,ops,ops)&&ops.ReadWord(cursor)==text&&ops.calls==lifecycle);
  check(!ops.ReadWord(0x82ed2ea0u)&&!ops.ReadWord(0x82ed3130u));
  // Original external-list path consumes the descriptor even when the
  // value factory failed. Test the transfer boundary separately.
  ops.calls.clear();U retained=0u;
  check(!ParseGuardedVmResourceExpressionWithTransfer(cursor,scratch,128u,ops,ops,[&](U d){retained=d;return true;})&&retained==0x2000u&&ops.ReadWord(cursor)==text);
  check((ops.calls==std::vector<U>{1,8,8,3,0x2000,13,1,24,24})&&!ops.ReadWord(0x82ed2ea0u)&&!ops.ReadWord(0x82ed3130u));
  ReleaseOriginalVmResourceDescriptor(retained,ops);check(ops.calls==lifecycle);
  ops.fail_value=false;ops.calls.clear();
  check(!ParseGuardedVmResourceExpressionWithTransfer(cursor,scratch,128u,ops,ops,[](U){return false;})&&ops.ReadWord(cursor)==text);
  check(!ops.ReadWord(0x82ed2ea0u)&&!ops.ReadWord(0x82ed3130u));
  auto rollback=lifecycle;rollback.insert(rollback.end(),{2,0x3000,24,24});check(ops.calls==rollback);
  ops.calls.clear();
  check(ParseGuardedVmResourceExpression(cursor,scratch,128u,ops,ops)==0x3000u&&ops.ReadWord(cursor)==r.end&&ops.calls==lifecycle);
  check(ops.ReadWord(0x300cu)==0x126de0dau&&ops.ReadWord(0x3014u)==0u&&ops.ReadWord(0x82ed2ea0u)==1u&&ops.ReadWord(0x82ed3130u)==1u);
  input("NOTHING as model trailing");check(ParseGuardedVmResourceExpression(cursor,scratch,128u,ops,ops)==0x3000u&&!ops.ReadWord(0x300cu)&&ops.ReadByte(ops.ReadWord(cursor))==' ');
  for(auto bad:{"'foo' asx model","'foo as model","nothingx as model","'foo' as 123","'foo' as unknown"}){
    input(bad);check(!ParseGuardedVmResourceExpression(cursor,scratch,128u,ops,ops)&&ops.ReadWord(cursor)==text&&ops.calls.empty());
  }
}
