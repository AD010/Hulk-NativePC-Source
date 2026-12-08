#pragma once
#include "eor_original_vm_script_heap.h"
#include "eor_original_vm_script_manager.h"
#include <cstdlib>

// Reusable fixture for the exact recovered pool and for the complete arena
// backend. Caller provides exclusive initialized pools, writable test memory
// (including fixture globals) and no other outstanding 12/16-byte objects.
namespace hulk::eor::script_heap_test {
using U=std::uint32_t;
inline void Check(bool b){if(!b)std::abort();}
constexpr U mgr=0x5000u,outer=0x3400u,inner=0x3440u,leaf=0x3480u;
constexpr U h0=0x3500u,h1=0x3520u,h2=0x3540u,r0=0x3580u,r1=0x35c0u,r2=0x3600u;
constexpr U z=0x3700u,o0=0x3800u,o1=0x3840u,o2=0x3880u,d0=0x3900u,d1=0x3920u;
constexpr U cb=0x82ed29f8u,ci=0x82ed29c4u,cf=0x82ed2990u,cz=0x82ed2a2cu;
template<class A> U Live(A& a,U pool,U size){const auto p=a.ReadWord(pool+4u*size);return p?a.ReadWord(p+20u):0u;}
struct Services {
  U pool,called=0u,foreign=0u;
  template<class A> U CreateOriginalScriptResult(U method,A& a){
    Check(method==0x1234u);++foreign;
    const auto p=a.AllocateVmValue(16u,16u);Check(p!=0u);
    a.WriteWord(p,0x3960u);a.WriteWord(p+4u,1u);return p;
  }
  template<class A> void CallOriginalScriptValueDestroy(U method,U p,A& a){
    Check(method==0x5678u&&!a.ReadWord(p+4u));++foreign;a.ReleaseVmValue(p,16u,16u);
  }
  template<class A> void InvokeOriginalScriptHandler(U method,U manager,A& a){
    using namespace source_fields;
    Check(manager==mgr);++called;
    const U frame=a.ReadWord(mgr),depth=a.ReadWord(mgr+11448u);
    const U tail=a.ReadWord(mgr+11444u),head=a.ReadWord(tail+4u);
    Check(a.ReadWord(head)==frame&&!a.ReadWord(head+8u)&&Live(a,pool,12u)==depth);
    const auto result=a.ReadWord(frame+4u);
    if(method==1u){
      Check(frame==outer&&depth==1u&&Live(a,pool,16u)==1u&&a.ReadWord(result)==0x82000500u);
      const auto p=ExecuteOriginalScriptHandler(mgr,h1,r1,inner,a);
      Check(a.ReadWord(p+12u)==0x12345678u&&a.ReadWord(mgr)==outer&&a.ReadWord(mgr+32u)==1u&&Live(a,pool,12u)==1u&&Live(a,pool,16u)==2u);
      ReleaseOriginalScriptResultNative(p,a);a.WriteByte(result+12u,1u);
    }else if(method==2u){
      Check(frame==inner&&depth==2u&&Live(a,pool,16u)==2u&&a.ReadWord(result)==0x82000498u);
      const auto p=ExecuteOriginalScriptHandler(mgr,h2,r2,leaf,a);
      Check(p==z&&a.ReadWord(z+4u)==2u&&a.ReadWord(mgr)==inner&&a.ReadWord(mgr+32u)==2u);
      ReleaseOriginalScriptResultNative(p,a);Check(a.ReadWord(z+4u)==1u);a.WriteWord(result+12u,0x12345678u);
    }else{
      Check(method==3u&&frame==leaf&&depth==3u&&result==z&&a.ReadWord(z+4u)==2u&&Live(a,pool,16u)==2u);
    }
  }
};
template<class Values> void Run(Values& values,U pool){
  using namespace source_fields;
  Services services{pool};OriginalVmScriptHeapOps ops(values,services);
  for(U p:{cb,ci,cf,cz,0x820005a0u})ops.WriteWord(p,0u);
  ops.WriteWord(0x82000500u,0x8212e2a0u);ops.WriteWord(0x82000518u,0x821605b0u);
  ops.WriteWord(0x82000498u,0x82116f40u);ops.WriteWord(0x820004b0u,0x8218c470u);
  ops.WriteWord(0x82000430u,0x8212f330u);ops.WriteWord(0x82000448u,0x821573b0u);
  ops.WriteWord(0x82072630u,0x826b3b40u);ops.WriteWord(0x82072648u,0x826b3d38u);
  ops.WriteWord(0x82ed2038u+4u*98u,d0);ops.WriteWord(0x82ed2038u+4u*105u,d1);
  ops.WriteWord(d0,0x826b37e0u);ops.WriteWord(d1,0x826b33a0u);
  ops.WriteWord(h0,1u);ops.WriteWord(h1,2u);ops.WriteWord(h2,3u);
  ops.WriteByte(h0+8u,98u);ops.WriteByte(h1+8u,105u);ops.WriteByte(h2+8u,122u);
  ops.WriteWord(r0+20u,o0);ops.WriteWord(r1+20u,o1);ops.WriteWord(r2+20u,o2);
  ops.WriteWord(o1+16u,0u);ops.WriteWord(o2+16u,0u);
  for(U a:{mgr,mgr+32u,mgr+11444u,mgr+11448u,mgr+4u*2093u})ops.WriteWord(a,0u);
  ops.WriteByte(mgr+5u,0u);InitializeOriginalScriptVoid(z,ops);ops.WriteWord(mgr+11460u,z);
  for(U i=0;i<32u;++i){
    ops.WriteWord(o0+16u,i&1u?0x40000u:0u);
    for(U f:{outer,inner,leaf})ops.WriteWord(f+12u,0xaabbccddu);
    const auto p=ExecuteOriginalScriptHandler(mgr,h0,r0,outer,ops);
    Check(ops.ReadByte(p+12u)==((i&1u)?0u:1u)&&Live(ops,pool,16u)==1u&&!Live(ops,pool,12u));
    Check(!ops.ReadWord(mgr)&&!ops.ReadWord(mgr+32u)&&!ops.ReadWord(mgr+11448u)&&!ops.ReadWord(mgr+11444u));
    for(U j=1;j<=3u;++j)Check(!ops.ReadWord(mgr+4u*(2093u+j)));
    for(U f:{outer,inner,leaf})Check(ops.ReadWord(f+12u)==0xaabbccddu);
    ReleaseOriginalScriptResultNative(p,ops);
    Check(!Live(ops,pool,16u)&&!ops.ReadWord(cb)&&!ops.ReadWord(ci)&&ops.ReadWord(cz)==1u);
  }
  Check(services.called==48u&&!services.foreign);
  const auto f=CreateOriginalScriptResultNative(0x826b2e90u,ops);
  const auto v=CreateOriginalScriptResultNative(0x826b3c78u,ops);
  Check(f&&v&&f!=v&&ops.ReadWord(cf)==1u&&ops.ReadWord(cz)==2u&&Live(ops,pool,12u)==1u&&Live(ops,pool,16u)==1u);
  ReleaseOriginalScriptResultNative(f,ops);ReleaseOriginalScriptResultNative(v,ops);
  ops.WriteWord(0x3960u,0x5678u);
  const auto foreign=CreateOriginalScriptResultNative(0x1234u,ops);Check(Live(ops,pool,16u)==1u);
  ReleaseOriginalScriptResultNative(foreign,ops);Check(services.foreign==2u);
  Check(!Live(ops,pool,12u)&&!Live(ops,pool,16u)&&!ops.ReadWord(cf)&&ops.ReadWord(z+4u)==1u);
  ops.WriteWord(mgr+11460u,0u);Check(DeleteKnownOriginalScriptResult(0x826b3d38u,z,0u,ops));
  Check(!ops.ReadWord(cz));
}
} // namespace hulk::eor::script_heap_test
