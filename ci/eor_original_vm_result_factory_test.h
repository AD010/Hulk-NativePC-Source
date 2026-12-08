#pragma once
#include "eor_original_vm_result_factory.h"
#include <array>
#include <cstdlib>
#include <map>

inline void TestOriginalVmResultFactories(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  const auto check=[](bool v){if(!v)std::abort();};
  struct Ops{
    std::map<U,U> m;U next=0x10000u,live=0u,size=0u,allocs=0u,releases=0u,fallback=0u;
    U ReadWord(U a){U v=0;for(U i=0;i<4;++i)v=(v<<8)|m[a+i];return v;}
    void WriteWord(U a,U v){for(U i=0;i<4;++i)m[a+i]=(v>>(24u-8u*i))&255u;}
    void WriteByte(U a,U v){m[a]=v&255u;}
    U AllocateVmValue(U n,U b){if(n!=b||live)std::abort();++allocs;if(!next)return 0u;size=n;return live=next;}
    void ReleaseVmValue(U p,U n,U b){if(p!=live||n!=size||n!=b)std::abort();live=0u;++releases;}
    U CreateOriginalScriptResult(U f){if(f!=0x1234u)std::abort();++fallback;return 0x123u;}
    void CallOriginalScriptValueDestroy(U f,U p){if(f!=0x5678u||p!=0x123u)std::abort();++fallback;}
  } ops;
  constexpr std::array<U,4> factories{0x826b37e0u,0x826b2e90u,0x826b33a0u,0x826b3c78u};
  constexpr std::array<U,4> vt{0x82000500u,0x82000430u,0x82000498u,0x82072630u};
  constexpr std::array<U,4> count{0x82ed29f8u,0x82ed2990u,0x82ed29c4u,0x82ed2a2cu};
  constexpr std::array<U,4> wrappers{0x8212e2a0u,0x8212f330u,0x82116f40u,0x826b3b40u};
  constexpr std::array<U,4> deleting{0x821605b0u,0x821573b0u,0x8218c470u,0x826b3d38u};
  constexpr U p=0x10000u;
  for(unsigned k=0;k<factories.size();++k){
    ops.WriteWord(count[k],0xffffffffu);ops.WriteWord(p+12u,0xdeadbeefu);
    ops.WriteWord(vt[k],wrappers[k]);ops.WriteWord(vt[k]+24u,deleting[k]);
    ops.next=0u;check(!CreateOriginalScriptResultNative(factories[k],ops));check(ops.ReadWord(count[k])==0xffffffffu);
    ops.next=p;check(CreateOriginalScriptResultNative(factories[k],ops)==p);
    check(ops.ReadWord(p)==vt[k]&&ops.ReadWord(p+4u)==1u&&!ops.ReadWord(p+8u)&&!ops.ReadWord(count[k]));
    check(ops.size==(k==3u?12u:16u));
    check(ops.ReadWord(p+12u)==(k==0u?0x00adbeefu:k==3u?0xdeadbeefu:0u));
    ops.WriteWord(p+4u,2u);ReleaseOriginalScriptResultNative(p,ops);check(ops.live==p&&ops.ReadWord(p+4u)==1u);
    ReleaseOriginalScriptResultNative(p,ops);check(!ops.live&&ops.ReadWord(p)==0x82001288u&&ops.ReadWord(count[k])==0xffffffffu);
    check(CreateOriginalScriptResultNative(factories[k],ops)==p);
    check(DeleteKnownOriginalScriptResult(deleting[k],p,2u,ops)&&ops.live==p&&ops.ReadWord(p)==0x82001288u);
    ops.ReleaseVmValue(p,ops.size,ops.size);
    DestroyOriginalScriptResultNative(wrappers[k],0u,ops);
  }
  check(ops.allocs==12u&&ops.releases==8u&&!ops.fallback);
  check(CreateOriginalScriptResultNative(0x1234u,ops)==0x123u);
  DestroyOriginalScriptResultNative(0x5678u,0x123u,ops);check(ops.fallback==2u);
}
