#pragma once
#include "eor_original_vm_context.h"
#include <cstdlib>
#include <map>
#include <vector>

inline void TestOriginalVmContext() {
  using namespace hulk::eor::source_fields;
  using U=std::uint32_t;
  const auto check=[](bool ok){if(!ok)std::abort();};
  struct Ops {
    std::map<U,U> m;
    std::vector<U> released;
    unsigned calls=0,initializations=0,registrations=0;
    U ReadWord(U a){return m.at(a);} U ReadByte(U a){return m.at(a);}
    void WriteWord(U a,U x){m.at(a)=x;} void WriteByte(U a,U x){m.at(a)=x&255u;}
    U AllocateFrameNode(U a,U b){if(a!=12u||b!=12u)std::abort();return 0x9000u;}
    void ReleaseFrameNode(U a,U b,U c){if(b!=12u||c!=12u)std::abort();released.push_back(a);}
    void InitializeInterpreter(U a){if(a!=0x82e68630u)std::abort();++initializations;}
    void RegisterInterpreterShutdown(U a){if(a!=0x82cc02a8u)std::abort();++registrations;}
    U CallVmResultFactory(U,U,U,U){return 0xa200u;}
    void CallVmMethod(U f,U v){if(f!=0xb004u||v!=0x2000u||m.at(v)!=0x1050u)std::abort();++calls;m.at(0x1054u)=0xa300u;}
  } ops;
  constexpr U vm=0x2000u,method=0x5000u,event=0x6000u,owner=0x6100u,list=vm+11444u;
  ops.m={{vm,0x7000u},{list,0x8000u},{vm+11448u,1u},{vm+11460u,0xa000u},
    {vm+32u,1u},{vm+4u*(2093u+1u),0x6200u},{vm+4u*(2093u+2u),0u},{vm+5u,1u},
    {method,0xb004u},{method+4u,0x2222u},{method+8u,122u},{event+20u,owner},{owner+16u,0x40000u},
    {0x8000u,0x7000u},{0x8004u,0x8000u},{0x8008u,0u},{0x9000u,0u},{0x9004u,0u},{0x9008u,0u},
    {0xa004u,1u},{0x1050u,0u},{0x1054u,0u},{0x1058u,0u},{0x1060u,1u},{0x1061u,1u},
    {0x82e68628u,0u},{0x82e6b31cu,0x80u},{0x82e6b318u,0u}};
  check(!OriginalVmMethodCallbackAllowed(0x40000u) && OriginalVmMethodCallbackAllowed(0u));
  check(ExecuteOriginalVmMethodWitness(vm,method,event,0x1000u,ops)==0xa000u);
  check(!ops.calls && ops.m.at(0xa004u)==2u && ops.m.at(vm)==0x7000u);
  check(ops.m.at(vm+11448u)==1u && ops.m.at(vm+32u)==1u && ops.m.at(vm+4u*(2093u+2u))==0u);
  check((ops.released==std::vector<U>{0x9000u}));
  ops.m.at(owner+16u)=0u;
  check(ExecuteOriginalVmMethodWitness(vm,method,event,0x1000u,ops)==0xa300u);
  check(ops.calls==1u && ops.m.at(vm)==0x7000u && ops.m.at(0x8004u)==0x8000u && ops.m.at(0x8008u)==0u);
  PopOriginalVmFrame(vm,ops);check(!ops.m.at(vm) && !ops.m.at(list) && !ops.m.at(vm+11448u));
  check(AcquireOriginalEventInterpreter(ops)==0x82e68630u);
  check(AcquireOriginalEventInterpreter(ops)==0x82e68630u && ops.initializations==1u && ops.registrations==1u);
}
