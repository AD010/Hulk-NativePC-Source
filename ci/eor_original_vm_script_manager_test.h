#pragma once
#include "eor_original_vm_context_xray_builders.h"
#include "eor_original_vm_result_factory_test.h"
#include <cstdlib>
#include <map>
#include <vector>

inline void TestOriginalVmScriptManager(){
  TestOriginalVmResultFactories();
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  const auto check=[](bool v){if(!v)std::abort();};
  struct Ops{
    std::map<U,U> m,bytes,live;std::vector<U> exits,slots,invocations;
    U next=0x10000u,factories=0u,destroyed=0u,metadata=0u;
    U ReadWord(U a){return m.at(a);}U ReadHalf(U a){return m.at(a)&65535u;}
    U ReadByte(U a){if(bytes.contains(a))return bytes.at(a);return (m.at(a&~3u)>>((3u-(a&3u))*8u))&255u;}
    void WriteWord(U a,U v){m[a]=v;}void WriteByte(U a,U v){bytes[a]=v&255u;}
    U AllocateVmValue(U n,U bucket){if(n!=12u||bucket!=12u)std::abort();const auto p=next;next+=16u;live[p]=n;return p;}
    void ReleaseVmValue(U p,U n,U bucket){if(n!=12u||bucket!=12u||live.at(p)!=n)std::abort();live.erase(p);for(U i=0;i<n;i+=4u)m.erase(p+i);}
    U CreateOriginalScriptResult(U f){if(f!=0x2222u)std::abort();++factories;return 0x7000u;}
    void RegisterOriginalScriptExit(U f){exits.push_back(f);}
    void ResetContextOwnerSlot(U p){slots.push_back(p);m[p]=0u;}
    U CallOriginalScriptMetadata(U f,U p){if(f!=0x1111u||p!=0x2000u)std::abort();++metadata;return 0x3000u;}
    void CallOriginalScriptValueDestroy(U f,U p){if(f!=0x7777u||p!=0x7000u||m.at(p+4u)!=0u)std::abort();++destroyed;}
    void InvokeOriginalScriptHandler(U f,U p){
      constexpr U mgr=0x82e68630u; if(p!=mgr)std::abort();invocations.push_back(f);
      const auto frame=m.at(mgr),depth=m.at(mgr+11448u),od=m.at(mgr+32u),tail=m.at(mgr+11444u);
      if(m.at(m.at(tail+4u))!=frame||m.at(m.at(tail+4u)+8u)!=0u)std::abort();
      if(f==0x4444u){
        if(frame!=0x9000u||depth!=1u||od!=1u||m.at(frame)!=0x8030u||m.at(mgr+4u*(od+2093u))!=0x2000u||m.at(frame+8u)!=0xabcdefu)std::abort();
        const auto result=ExecuteOriginalScriptHandler(mgr,0x6000u,0x6100u,0x9100u,*this);
        if(result!=0x7000u||m.at(mgr)!=frame||m.at(mgr+11448u)!=1u||m.at(mgr+32u)!=1u||live.size()!=1u||m.at(tail+4u)!=tail||m.at(tail+8u)!=0u)std::abort();
        ReleaseOriginalScriptMessageValue(result,*this);WriteByte(mgr+5u,1u);
      }else if(f==0x5555u){
        if(frame!=0x9100u||depth!=2u||od!=2u||m.at(mgr+4u*(od+2093u))!=0x2100u||live.size()!=2u)std::abort();
        // Handler pushes an additional owner scope. Original dispatch
        // must clear it and the nested owner before returning.
        WriteWord(mgr+32u,3u);WriteWord(mgr+4u*(3u+2093u),0x2200u);
      }else std::abort();
    }
  } ops;
  constexpr U mgr=0x82e68630u,z=0x82ed2a38u,id=0x12345678u;
  ops.m={{0x82e68628u,0u},{0x82e6b31cu,0u},{0x82ed2a30u,0u},{0x82ed2a48u,0u},{0x82ed2a2cu,7u},{0x82ed29c4u,17u},{0x820005d0u,0xbf800000u},{0x820005a0u,0u},{0x2000u+16u,0u},{0x2000u+124u,0u},{0x2000u,0x2300u},{0x2308u,0x1111u},{0x3000u+40u,0x4000u},{0x4008u,0x4100u},{0x400cu,1u},{0x4100u,0x4200u},{0x4200u,id},{0x4204u,0u},{0x4208u,0x5000u},{0x500cu,0x4444u},{0x5010u,0xabcdefu},{0x6000u,0x5555u},{0x6004u,0x99u},{0x6100u+20u,0x2100u},{0x2100u+16u,0u},{0x82ed2038u+4u*105u,0x7300u},{0x7300u,0x2222u},{0x7000u,0x7400u},{0x7004u,1u},{0x7400u,0x7777u},{mgr+4u*2093u,0u},{mgr+200u,0xdeadbeefu},{0x900cu,0xcafeu},{0x910cu,0xbeefu}};
  ops.bytes[0x5014u]=122u;ops.bytes[0x6008u]=105u;
  for(U a=0x8000u;a<0x8058u;a+=4u)ops.m[a]=0xdeadbeefu;
  check(BuildOriginalScriptMessageWithManager(id,7u,0x2000u,9u,0x8000u,0x9000u,ops));
  check(ops.exits==std::vector<U>{0x82cc0720u,0x82cc02a8u}&&ops.invocations==std::vector<U>{0x4444u,0x5555u});
  check(ops.metadata==1u&&ops.factories==1u&&ops.destroyed==1u&&ops.live.empty());
  check(!ops.m.at(mgr)&&!ops.m.at(mgr+11444u)&&!ops.m.at(mgr+11448u)&&!ops.m.at(mgr+32u)&&!ops.bytes.at(mgr+5u));
  for(U i=1u;i<=3u;++i)check(!ops.m.at(mgr+4u*(i+2093u)));
  check(ops.m.at(mgr+11460u)==z&&ops.m.at(z)==0x82072630u&&ops.m.at(z+4u)==1u&&ops.m.at(0x82ed2a2cu)==8u);
  check(ops.m.at(0x82ed29c4u)==17u&&ops.m.at(0x900cu)==0xcafeu&&ops.m.at(0x910cu)==0xbeefu&&ops.m.at(mgr+200u)==0xdeadbeefu);
  check(AcquireOriginalScriptManager(ops)==mgr&&ops.exits.size()==2u);
  // Separate dispatch inhibit from send inhibit. The original still
  // constructs and releases its result when invocation is inhibited.
  ops.m.at(0x2000u+16u)=0x40000u;
  check(BuildOriginalScriptMessageWithManager(id,7u,0x2000u,9u,0x8000u,0x9000u,ops)&&ops.invocations.size()==2u&&ops.m.at(z+4u)==1u&&ops.live.empty());
  ops.m.at(0x2000u+16u)=0x20000000u;
  check(!BuildOriginalScriptMessageWithManager(id,7u,0x2000u,9u,0x8000u,0x9000u,ops)&&ops.metadata==2u);
}
