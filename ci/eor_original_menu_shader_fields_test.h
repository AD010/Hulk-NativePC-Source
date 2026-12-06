#pragma once
#include "eor_original_menu_shader_fields.h"
#include <cstdlib>
#include <map>
#include <vector>

inline void TestOriginalMenuShaderFields() {
  using namespace hulk::eor::source_fields;
  using U=std::uint32_t;
  const auto check=[](bool x){if(!x)std::abort();};
  struct Ops {
    std::map<U,U> m;std::vector<U> trace;U result=0;
    U ReadWord(U a){return m.at(a);} U ReadByte(U a){return m.at(a);}
    void WriteWord(U a,U x){m.at(a)=x;trace.insert(trace.end(),{4,a,x});}
    void WriteByte(U a,U x){m.at(a)=x&255u;trace.insert(trace.end(),{1,a,x&255u});}
    U TransitionState(U a,U b,U c){trace.insert(trace.end(),{10,a,b,c});return result;}
    void MarkVmError(U a,U b){trace.insert(trace.end(),{11,a,b});}
  } ops;
  constexpr U vm=0x2000,frame=0x3000,input=0x4000,output=0x7000,target=0x8100;
  ops.m={{vm,frame},{frame,input},{frame+4,output},{input+8,0x5000},{0x5000,0x6000},
    {0x600c,0x1697a118u},{output+12,0x9999u},{input+20,target},{input+16,0x8888},
    {target+124,0x9000},{0x9018,0x1111}};
  const auto read=[&](U a)->std::optional<U>{auto i=ops.m.find(a);if(i==ops.m.end())return {};return i->second;};
  const auto request=ReadOriginalStateRequest(vm,read);
  check(request && request->target==target && request->requested==0x1697a118u && request->output_before==0x9999u);
  check(StateRequestTargetsOwner(*request,target) && !StateRequestTargetsOwner(*request,0x8200u));
  ops.m[input+20]=0;check(!ReadOriginalStateRequest(vm,read));ops.m[input+20]=target;
  ops.m[input+8]=0xfffffff8u;check(!ReadOriginalStateRequest(vm,read));ops.m[input+8]=0x5000;
  ops.m[0x9018]=0x1697a118u;RunOriginalStateDispatchWitness(vm,ops);
  check((ops.trace==std::vector<U>{4,output+12,0x1697a118u}));
  ops.m[0x9018]=0x1111u;ops.result=0x100u;ops.trace.clear();RunOriginalStateDispatchWitness(vm,ops);
  check((ops.trace==std::vector<U>{4,output+12,0x1697a118u,10,target,0x1697a118u,0x8888u,11,vm,0}));
  ops.result=0x101u;ops.trace.clear();RunOriginalStateDispatchWitness(vm,ops);
  check((ops.trace==std::vector<U>{4,output+12,0x1697a118u,10,target,0x1697a118u,0x8888u}));
  ops.m[0x600c]=0xfe;ops.m[OptionsBase+2]=0;SetOriginalOptionByte(vm,2,ops);
  check(ops.m.at(OptionsBase+2)==0xfe);GetOriginalOptionByte(vm,2,ops);check(ops.m.at(output+12)==0xfe);
  constexpr U slot=0x10000+1023*16;ops.m[vm+8]=0x10000;
  ops.m[slot]=1;ops.m[slot+4]=2;ops.m[slot+8]=3;ops.m[slot+12]=4;
  SetOriginalShaderPair(vm,0xffffffffu,0x12345678u,true,ops);
  check(ops.m.at(slot)==0 && ops.m.at(slot+4)==0x12345678u && ops.m.at(slot+8)==3 && ops.m.at(slot+12)==4);
  MarkOriginalShaderWord(vm,0x3ffu,0x123u,ops);check(ops.m.at(slot+8)==0x80000123u);
  GetOriginalShaderPairSecond(vm,0xabcdefffu,output+12,ops);
  check(ops.m.at(output+12)==0x12345678u);
  SetOriginalShaderWord(vm,0xffffffffu,0x76543210u,ops);GetOriginalShaderWord(vm,0x3ffu,output+12,ops);
  check(ops.m.at(output+12)==0x76543210u && ops.m.at(slot+4)==0x12345678u);
  SetOriginalShaderByte(vm,0x3ffu,0x1234u,ops);GetOriginalShaderByte(vm,0xffffffffu,output+12,ops);
  check(ops.m.at(output+12)==0x34u && ops.m.at(slot+12)==4u);
}
