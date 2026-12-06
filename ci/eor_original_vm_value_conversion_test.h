#pragma once
#include "eor_original_vm_value_conversion.h"
#include <cstdlib>
#include <map>
#include <stdexcept>
#include <vector>

inline void TestOriginalVmValueConversion() {
  using namespace hulk::eor::source_fields;
  using U=std::uint32_t;
  struct Ops {
    std::map<U,U> m;std::vector<U> trace;U allocation=0;
    U ReadWord(U a){return m.at(a);}
    U ReadByte(U a){return (m.at(a&~3u)>>((3u-(a&3u))*8u))&255u;}
    void WriteWord(U a,U v){trace.insert(trace.end(),{1,a,v});m.at(a)=v;}
    void WriteByte(U a,U v){auto& w=m.at(a&~3u);const U sh=(3u-(a&3u))*8u;w=(w&~(255u<<sh))|((v&255u)<<sh);trace.insert(trace.end(),{2,a,v&255u});}
    U AllocateVmValue(U a,U b){trace.insert(trace.end(),{3,a,b});return allocation;}
    void CallVmStringFormatter(U method,U src,U buffer,U limit){trace.insert(trace.end(),{4,method,src,buffer,limit});m.at(buffer)=0x818200aau;}
    void AssignVmStringStorage(U p,U text,U length){trace.insert(trace.end(),{5,p,text,length});m.at(p)=0x76543211u;}
  } ops;
  const auto check=[](bool ok){if(!ok)std::abort();};
  constexpr U src=0x1000u,dst=0x2000u,scratch=0x3000u,vt=0x4000u;
  ops.m={{src,vt},{src+12u,0xffabcdefu},{dst,0u},{dst+4u,0u},{dst+8u,0u},{dst+12u,0u},{scratch,0u},{scratch+4u,0u},{scratch+8u,0xffffffffu},{vt+52u,0x1234u},{0x82ed29c4u,0xffffffffu},{0x82ed3614u,0xffffffffu}};
  check(ConvertOriginalVmByteValue(src,0xffu,scratch,ops)==0u && ops.trace.empty());
  bool fault=false;
  try{(void)ConvertOriginalVmByteValue(src,0x69u,scratch,ops);}catch(const std::out_of_range&){fault=true;}
  check(fault && (ops.trace==std::vector<U>{3,16,16,1,12,255}));
  ops.trace.clear();ops.allocation=dst;
  check(ConvertOriginalVmByteValue(src,0x12340069u,scratch,ops)==dst);
  check(ops.m.at(dst+12u)==255u && ops.m.at(0x82ed29c4u)==0u);
  ops.trace.clear();ops.allocation=0;
  check(ConvertOriginalVmByteValue(src,0x73u,scratch,ops)==0u);
  check((ops.trace==std::vector<U>{1,scratch,scratch+8u,1,scratch+4u,256,2,scratch+8u,0,4,0x1234u,src,scratch+8u,255,3,16,16}));
  ops.trace.clear();ops.allocation=dst;
  check(ConvertOriginalVmByteValue(src,0x73u,scratch,ops)==dst);
  check(ops.m.at(dst)==0x820272b8u && ops.m.at(dst+12u)==0x76543211u && ops.m.at(0x82ed3614u)==0u);
  check((ops.trace==std::vector<U>{1,scratch,scratch+8u,1,scratch+4u,256,2,scratch+8u,0,4,0x1234u,src,scratch+8u,255,3,16,16,1,dst+8u,0,1,dst,0x820725a8u,1,dst+4u,1,1,dst,0x820272b8u,1,dst+12u,0x82ed2df2u,5,dst+12u,scratch+8u,2,1,0x82ed3614u,0}));
  ops.trace.clear();check(AssignOriginalVmString(dst+12u,0u,ops)==dst+12u);
  check((ops.trace==std::vector<U>{5,dst+12u,0,0}));
}
