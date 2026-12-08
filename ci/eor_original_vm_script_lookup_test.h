#pragma once
#include "eor_original_vm_context_xray_builders.h"
#include <cstdlib>
#include <map>
#include <vector>

inline void TestOriginalVmScriptLookup(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  const auto check=[](bool b){if(!b)std::abort();};
  struct Ops{
    std::map<U,U> m;std::vector<U> slots;U metadata_calls=0,dispatch_calls=0,destroys=0;
    U ReadWord(U a){return m.at(a);}U ReadHalf(U a){return m.at(a)&65535u;}
    U ReadByte(U a){return (m.at(a&~3u)>>((3u-(a&3u))*8u))&255u;}
    void WriteWord(U a,U v){m[a]=v;}
    U CallOriginalScriptMetadata(U f,U p){if(f!=0x1111u||p!=0x2000u)std::abort();++metadata_calls;return 0x6000u;}
    U GetOriginalScriptMessageManager(){return 0x7100u;}
    U ExecuteOriginalScriptMessage(U p,U h,U r){if(p!=0x7100u||h!=0x900cu||r!=0x8030u||m.at(r+20u)!=0x2000u||m.at(r+12u)!=2u)std::abort();++dispatch_calls;m.at(r+36u)=0x2000u;return 0x7200u;}
    void CallOriginalScriptValueDestroy(U f,U p){if(f!=0x2222u||p!=0x7200u||m.at(p+4u)!=0u)std::abort();++destroys;}
    void ResetContextOwnerSlot(U p){slots.push_back(p);m.at(p)=0u;}
  } ops;
  constexpr U o=0x2000u,req=0x3000u,cfg=0x4000u,linked=0x5000u,id=0x12345678u,q=0x76543210u,qualified=~(id^q),counter=0x82ed29c4u;
  ops.m={{o+124u,cfg},{o,0x2100u},{0x2108u,0x1111u},{req,id},{cfg+24u,q},{cfg+8u,linked},{0x6000u+40u,0x7000u},{o+16u,0u},{counter,17u},{0x7200u,0x7300u},{0x7204u,1u},{0x7300u,0x2222u}};
  const auto table=[&](U t,U key,U node,U payload){
    const U count=3u,buckets=node+0x100u;ops.m[t+8u]=buckets;ops.m[t+12u]=count;
    for(U i=0;i<count;++i)ops.m[buckets+4u*i]=0u;
    ops.m[buckets+4u*(key%count)]=node;ops.m[node]=key^1u;ops.m[node+12u]=node+0x20u;
    ops.m[node+0x20u]=key;ops.m[node+0x24u]=1u;ops.m[node+0x2cu]=node+0x40u;
    ops.m[node+0x40u]=key;ops.m[node+0x44u]=0u;ops.m[node+0x48u]=payload;ops.m[node+0x4cu]=0u;
  };
  table(cfg+68u,qualified,0xa000u,0x9000u);table(linked+36u,id,0xb000u,0x9100u);table(0x7000u,id,0xc000u,0x9200u);
  check(ResolveOriginalScriptMessageHandler(o,req,ops)==0x900cu&&ops.metadata_calls==0u);
  for(U a=0x8000u;a<0x8058u;a+=4u)ops.m[a]=0xdeadbeefu;
  // Real reconstructed lookup is selected by metadata capability; no
  // ResolveOriginalScriptMessage callback is defined in this backend.
  check(BuildOriginalScriptMessage(id,7u,o,9u,0x8000u,ops)&&ops.dispatch_calls==1u&&ops.destroys==1u&&ops.metadata_calls==0u);
  check(ops.slots==std::vector<U>{0x8054u,0x8050u}&&ops.m.at(counter)==17u&&!ops.m.at(0x8054u));
  ops.m[cfg+24u]=0u;check(ResolveOriginalScriptMessageHandler(o,req,ops)==0x910cu);
  table(cfg+68u,id,0xa000u,0x9000u);check(ResolveOriginalScriptMessageHandler(o,req,ops)==0x900cu);
  ops.m[cfg+80u]=0u;ops.m[linked+48u]=0u;check(ResolveOriginalScriptMessageHandler(o,req,ops)==0x920cu&&ops.metadata_calls==1u);
  ops.m[0x700cu]=0u;check(!ResolveOriginalScriptMessageHandler(o,req,ops)&&ops.metadata_calls==2u);
  check(!BuildOriginalScriptMessage(id,7u,o,9u,0x8000u,ops)&&ops.dispatch_calls==1u&&ops.destroys==1u&&ops.metadata_calls==3u&&ops.m.at(counter)==17u);
  ops.m[o+16u]=0x20000000u;check(!BuildOriginalScriptMessage(id,7u,o,9u,0x8000u,ops)&&ops.metadata_calls==3u);
}
