#pragma once
#include "eor_original_vm_resource_reference.h"
#include <cstdlib>
#include <map>
#include <vector>
#include <string_view>

inline void TestOriginalVmResourceReference(){
  using namespace hulk::eor::source_fields;using U=std::uint32_t;
  struct Ops{
    std::map<U,U> m;std::vector<U> calls;std::vector<unsigned char> wire;std::size_t at=0;U allocation=0;
    U ReadWord(U a){return m.at(a);} U ReadByte(U a){return m.at(a)&255u;}
    void WriteWord(U a,U v){m[a]=v;} void WriteByte(U a,U v){WriteWord(a,v&255u);}
    U AllocateVmValue(U n,U b){calls.insert(calls.end(),{n,b});return allocation;}
    void ReleaseVmValue(U p,U n,U b){calls.insert(calls.end(),{p,n,b});}
    void CallVmOwnedRelease(U f,U p){calls.insert(calls.end(),{f,p});}
    U CallVmOwnedClone(U f,U p){calls.insert(calls.end(),{f,p});return 0x9000u;}
    void CallVmValueObserver(U f,U p,U v){calls.insert(calls.end(),{f,p,v,ReadWord(v+20u),ReadWord(v+12u)});}
    void CallVmArchiveWrite(U f,U p,U a,U n){if(f!=0x22222222u||p!=0x4000u||(n!=1u&&n!=4u))std::abort();calls.push_back(n);const U v=ReadWord(a);for(U i=0;i<n;++i)wire.push_back(static_cast<unsigned char>(v>>(8u*(n-1u-i))));}
    void CallVmArchiveRead(U f,U p,U a,U n){if(f!=0x11111111u||p!=0x4000u||(n!=1u&&n!=4u))std::abort();calls.push_back(n);U v=0;for(U i=0;i<n;++i)v=(v<<8u)|wire.at(at++);WriteWord(a,v);}
    void Text(U a,std::string_view s){for(U i=0;i<s.size();++i)WriteByte(a+i,static_cast<unsigned char>(s[i]));WriteByte(a+static_cast<U>(s.size()),0u);}
  } ops;
  const auto check=[](bool b){if(!b)std::abort();};
  constexpr U p=0x1000u,q=0x2000u,scratch=0x3000u,archive=0x4000u,text=0x5000u;
  constexpr std::array<std::string_view,15> names{"resource","action","animation","font","havok","model","movie","navMesh","object","particleEffect","quickData","skeleton","sound","texture","tonemapcurve"};
  constexpr std::array<std::string_view,15> groups{"Unknown","Actions","Animations","Fonts","Havoks","Models","Movies","NavMeshes","Objects","PclEffects","QuickDatas","Skeletons","Sounds","Textures","ToneMapCurves"};
  for(U i=0;i<names.size();++i){const U a=0x6000u+i*64u,b=0x7000u+i*64u;ops.Text(a,names[i]);ops.Text(b,groups[i]);ops.WriteWord(0x82e315dcu+4u*i,a);ops.WriteWord(0x82e315a0u+4u*i,b);ops.WriteWord(p+20u,i);
    check(OriginalVmResourceTypeName(p,ops)==a&&OriginalVmResourceGroupName(p,ops)==b&&FindOriginalVmResourceCategory(a,ops)==i);}
  ops.Text(text,"nAVmESH");check(FindOriginalVmResourceCategory(text,ops)==7u);ops.Text(text,"models");check(FindOriginalVmResourceCategory(text,ops)==15u);
  ops.m[0x82ed2ea0u]=ops.m[0x82ed3130u]=0u;
  check(!CreateOriginalVmResourceReference(ops)&&!ConstructOriginalVmResourceReference(0u,ops));
  ops.allocation=p;check(CreateOriginalVmResourceReference(ops)==p&&ConstructOriginalVmResourceReference(q,ops)==q);
  check(ops.ReadWord(p+12u)==0u&&ops.ReadWord(p+20u)==0u&&ops.ReadWord(0x82ed2ea0u)==2u&&ops.ReadWord(0x82ed3130u)==2u);
  ops.WriteWord(p+12u,0x12345678u);ops.WriteWord(p+20u,13u);ops.WriteWord(archive,0x8000u);ops.WriteWord(0x8008u,0x11111111u);ops.WriteWord(0x800cu,0x22222222u);
  ops.calls.clear();WriteOriginalVmResourceReference(p,archive,scratch,ops);
  check((ops.calls==std::vector<U>{4,1,4})&&(ops.wire==std::vector<unsigned char>{0x12,0x34,0x56,0x78,0,0,0,0,13}));
  ops.calls.clear();ReadOriginalVmResourceReference(q,archive,scratch,ops);check((ops.calls==std::vector<U>{4,1,4})&&ops.at==ops.wire.size()&&ops.ReadWord(q+12u)==0x12345678u&&ops.ReadWord(q+20u)==13u);
  ops.wire={0x89,0xab,0xcd,0xef,'a',0xff,'b',0,0,0,0,7};ops.at=0;ops.calls.clear();ReadOriginalVmResourceReference(q,archive,scratch,ops);
  check((ops.calls==std::vector<U>{4,1,1,1,1,4})&&ops.at==ops.wire.size()&&ops.ReadWord(q+12u)==0x89abcdefu&&ops.ReadWord(q+20u)==7u);
  ops.WriteWord(q+8u,0xa000u);ops.WriteWord(0xa000u,0xb000u);ops.WriteWord(0xa004u,0u);ops.WriteWord(0xb008u,0x33333333u);
  ops.calls.clear();CopyOriginalVmResourceReference(q,p,ops);check((ops.calls==std::vector<U>{0x33333333u,0xa000u,q,13u,0x12345678u}));
  ops.calls.clear();check(DeleteOriginalVmResourceReference(p,0u,ops)==p&&DeleteOriginalVmResourceReference(q,3u,ops)==q);
  check((ops.calls==std::vector<U>{q,24,24})&&!ops.ReadWord(0x82ed2ea0u)&&!ops.ReadWord(0x82ed3130u));
}
