#pragma once
#include "eor_original_vm_value_heap.h"
#include "eor_original_vm_script_heap_test.h"
#include "eor_original_vm_numeric_reference.h"
#include "eor_original_vm_integer_value.h"
#include <algorithm>
#include <cstdlib>
#include <map>
#include <vector>

inline void TestOriginalVmValueHeap(){
  using namespace hulk::eor::source_fields;
  using U=std::uint32_t;
  struct Ops{
    std::vector<unsigned char> bytes=std::vector<unsigned char>(0x400000u);
    std::map<U,U> globals;
    U lock44=0,lock72=0,small=0,foreign=0;
    static void Check(bool b){if(!b)std::abort();}
    U ReadByte(U a){if(a>=0x82000000u)return globals.at(a);Check(a>=0x1000u&&a<bytes.size());return bytes[a];}
    U ReadHalf(U a){return (ReadByte(a)<<8)|ReadByte(a+1u);}
    U ReadWord(U a){return (ReadHalf(a)<<16)|ReadHalf(a+2u);}
    void WriteByte(U a,U v){if(a>=0x82000000u){globals.at(a)=v&255u;return;}Check(a>=0x1000u&&a<bytes.size());bytes[a]=static_cast<unsigned char>(v);}
    void WriteHalf(U a,U v){WriteByte(a,v>>8);WriteByte(a+1u,v);}
    void WriteWord(U a,U v){WriteHalf(a,v>>16);WriteHalf(a+2u,v);}
    void ZeroVmHeapBytes(U a,U n){Check(a>=0x1000u&&a<=bytes.size()&&n<=bytes.size()-a);std::fill_n(bytes.begin()+a,n,0u);}
    void MoveVmArenaBytes(U d,U s,U n){std::vector<U> copy;for(U i=0;i<n;++i)copy.push_back(ReadByte(s+i));for(U i=0;i<n;++i)WriteByte(d+i,copy[i]);}
    U ResolveVmPoolManager(){return 0x2000u;}
    void LockVmHeap(U a,U t){if(a==0x20f4u){Check(t==0u||t==0xffffffffu);++small;}else if(a==0x102cu){Check(!lock44&&(t==0xffffffffu||(t==0u&&lock72)));++lock44;}else{Check(a==0x1048u&&!lock72&&t==0xffffffffu);++lock72;}}
    void UnlockVmHeap(U a){if(a==0x20f4u){Check(small>0u);--small;}else if(a==0x102cu){Check(lock44==1u);--lock44;}else{Check(a==0x1048u&&lock72==1u);--lock72;}}
    void ReleaseVmDescriptorPool(U,U,U){++foreign;}
    void CallVmStringFormatter(U,U,U,U){std::abort();}
    void CallVmOwnedRelease(U,U){std::abort();}
  } ops;
  const auto check=Ops::Check;
  constexpr U h=0x1000u,m=0x2000u,scratch=0x3000u,convert=0x3100u,slot=0x3300u,text=0x4000u,base=0x8000u;
  for(U a:{0x82ed31b8u,0x82ed29f8u,0x82ed29c4u,0x82ed3614u,0x82ed2990u,0x82ed2ea0u,0x82000534u})for(U i=0;i<4u;++i)ops.globals[a+i]=0u;
  ops.globals[0x82ed2ac0u]=1u;
  const char yes[]="true",no[]="false";
  for(U i=0;i<sizeof yes;++i)ops.globals[0x82000654u+i]=static_cast<U>(yes[i]);
  for(U i=0;i<sizeof no;++i)ops.globals[0x820474f4u+i]=static_cast<U>(no[i]);
  ops.WriteWord(0x82000534u,0x826b36a0u);
  InitializeOriginalVmHeapRegion(h,base,0x300040u,1u,ops);
  ops.WriteWord(m+216u,0xffffffffu);ops.WriteWord(m+232u,28u);ops.WriteByte(h,1u);
  OriginalVmHeapArenaBackend<Ops,true,true,true> heap(ops,h);
  OriginalVmValueHeap values(ops,heap,h,scratch);
  const U b=CreateOriginalVmByteValue(values);check(b&&ops.ReadWord(0x82ed29f8u)==1u);
  for(U truth:{0u,1u,255u}){
    ops.WriteByte(b+12u,truth);
    for(bool guarded:{false,true}){
      const U i=guarded?values.ConvertKnownByteGuarded(b,'i'):ConvertOriginalVmByteValue(b,'i',convert,values);
      check(i&&ops.ReadWord(i+12u)==truth&&ops.ReadWord(0x82ed29c4u)==1u);
      DestroyOriginalVmScalarValue(i,false,values);values.ReleaseVmValue(i,16u,16u);
      const U s=guarded?values.ConvertKnownByteGuarded(b,'s'):ConvertOriginalVmByteValue(b,'s',convert,values);
      check(s&&ops.ReadWord(0x82ed3614u)==1u);const U p=ResolveOriginalVmString(ops.ReadWord(s+12u),values);
      const char* expected=truth?yes:no;for(U j=0;j<=(truth?4u:5u);++j)check(ops.ReadByte(p+j)==static_cast<U>(expected[j]));
      DeleteOriginalVmStringValue(s,1u,values);check(!ops.ReadWord(0x82ed3614u)&&!ops.ReadWord(0x82ed29c4u));
    }
  }
  check(!values.ConvertKnownByteGuarded(b,'x'));
  DestroyOriginalVmScalarValue(b,true,values);values.ReleaseVmValue(b,16u,16u);check(!ops.ReadWord(0x82ed29f8u));
  // Numeric objects use the actual recovered 16- and 20-byte pool classes.
  const U integer=CreateOriginalVmIntegerValue(values);check(integer!=0u);
  for(U input:{0u,1u,0xffffffffu,0x80000000u,0x7fffffffu,16777217u,16777219u}){
    ops.WriteWord(integer+12u,input);
    const U boolean=ConvertOriginalVmIntegerValue<true>(integer,'b',convert,values);
    const U floating=ConvertOriginalVmIntegerValue<true>(integer,'f',convert,values);
    const U reference=ConvertOriginalVmIntegerValue<true>(integer,'r',convert,values);
    check(boolean&&floating&&reference&&ops.ReadWord(reference)==0x82001cf8u);
    check(ops.ReadByte(boolean+12u)==(input!=0u)&&ops.ReadWord(reference+12u)==input&&!ops.ReadWord(reference+16u));
    check(ops.ReadWord(floating+12u)==std::bit_cast<U>(static_cast<float>(std::bit_cast<std::int32_t>(input))));
    DestroyOriginalVmScalarValue(boolean,true,values);values.ReleaseVmValue(boolean,16u,16u);
    DestroyOriginalVmFloatValue(floating,values);values.ReleaseVmValue(floating,16u,16u);
    DestroyOriginalVmReferenceValue(reference,ops);values.ReleaseVmValue(reference,20u,20u);
    check(!ops.ReadWord(0x82ed29f8u)&&!ops.ReadWord(0x82ed2990u)&&!ops.ReadWord(0x82ed2ea0u));
  }
  DestroyOriginalVmScalarValue(integer,false,values);values.ReleaseVmValue(integer,16u,16u);
  ops.WriteWord(slot,kOriginalEmptyString);
  for(U j=0;j<4096u;++j)ops.WriteByte(text+j,1u+j%251u);
  for(U n:{1u,7u,125u,126u,160u,4095u,4096u}){
    for(bool guarded:{false,true}){
      if(guarded)check(values.TryAssignString(slot,text,n));else AssignOriginalVmStringStorage(slot,text,n,values);
      const U token=ops.ReadWord(slot),p=ResolveOriginalVmString(token,values);
      check(n<=125u?(token&2u)!=0u:n==4095u?(token&1u)!=0u:(token&3u)==0u);
      for(U j=0;j<n;++j)check(ops.ReadByte(p+j)==ops.ReadByte(text+j));
      check(!ops.ReadByte(p+n));ClearOriginalVmStringStorage(slot,values);check(ops.ReadWord(slot)==kOriginalEmptyString);
    }
  }
  check(values.TryAssignString(slot,text,160u));const U old=ops.ReadWord(slot),p=ResolveOriginalVmString(old,values);
  const U head=ops.ReadWord(h+196u);ops.WriteWord(h+196u,0u); // force descriptor exhaustion
  check(!values.TryAssignString(slot,text,200u)&&ops.ReadWord(slot)==old&&ops.ReadByte(p+159u)==ops.ReadByte(text+159u));
  ops.WriteWord(h+196u,head);
  check(!values.TryAssignString(slot,text,0x10000000u)&&ops.ReadWord(slot)==old&&!ops.foreign);
  check(values.TryAssignString(slot,p+1u,159u));const U q=ResolveOriginalVmString(ops.ReadWord(slot),values);
  for(U j=0;j<159u;++j)check(ops.ReadByte(q+j)==ops.ReadByte(text+j+1u));
  check(values.TryAssignString(slot,0u,0u)&&ops.ReadWord(slot)==kOriginalEmptyString);
  heap.ReclaimHeap(h,1u,1u);
  check(!ops.ReadWord(h+228u)&&!ops.ReadWord(m+220u)&&!ops.ReadWord(m+236u)&&!ops.ReadWord(h+104u));
  // Exhaust physical storage with a live old string; no mocked alloc failure.
  check(values.TryAssignString(slot,text,160u));
  const U saved=ops.ReadWord(slot),saved_ptr=ResolveOriginalVmString(saved,values);
  const U node=ops.ReadWord(h+4u);check(node&&!ops.ReadWord(node+12u));
  const U free_bytes=ops.ReadWord(node+4u)&0x7fffffffu;
  const U filler=heap.AllocateGuarded(h,0u,0u,free_bytes-8u,4u,0u,0u,scratch);
  check(filler&&!ops.ReadWord(h+4u));
  check(!values.TryAssignString(slot,text,7u)&&ops.ReadWord(slot)==saved);
  for(U j=0;j<160u;++j)check(ops.ReadByte(saved_ptr+j)==ops.ReadByte(text+j));
  heap.Release(h,filler);check(values.TryAssignString(slot,text,7u));
  ClearOriginalVmStringStorage(slot,values);heap.ReclaimHeap(h,1u,1u);
  check(!ops.ReadWord(h+228u)&&!ops.ReadWord(m+220u)&&!ops.ReadWord(m+236u)&&!ops.ReadWord(h+104u));
  // Reuse the exact same nested-frame test on the complete recovered
  // arena/pool/value heap, not on a separate result allocator.
  for(U a:{0x82ed2a2cu,0x820005a0u,0x82000500u,0x82000518u,0x82000498u,0x820004b0u,
      0x82000430u,0x82000448u,0x82072630u,0x82072648u,0x82ed2038u+4u*98u,0x82ed2038u+4u*105u})
    for(U i=0;i<4u;++i)ops.globals.try_emplace(a+i,0u);
  hulk::eor::script_heap_test::Run(values,m);
  heap.ReclaimHeap(h,1u,1u);
  check(!ops.ReadWord(h+228u)&&!ops.ReadWord(m+220u)&&!ops.ReadWord(m+236u)&&!ops.ReadWord(h+104u));
  check(!ops.lock44&&!ops.lock72&&!ops.small&&!ops.foreign);
}
