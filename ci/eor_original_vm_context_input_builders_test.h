#pragma once
#include "eor_original_vm_context_input_builders.h"
#include <cstdlib>
#include <map>
#include <vector>
#include <array>

inline void TestOriginalVmContextInputBuilders(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  const auto check=[](bool b){if(!b)std::abort();};
  struct Ops{
    std::map<U,U> m;std::vector<std::array<U,4>> calls;U reads=0u,writes=0u,clock=0x3f800000u;
    U ReadWord(U a){++reads;return m.at(a);}U ReadByte(U a){++reads;return m.at(a)&255u;}
    void WriteByte(U a,U v){++writes;m[a]=(m.at(a)&0xffffff00u)|(v&255u);}
    U CallOriginalInputClock(U f,U p,U a){if(f!=0x1111u||p!=0x7000u||a!=0x23c0u)std::abort();calls.push_back({f,p,a,0u});m[0x1004u]=0x4100u;return clock;}
    U CallOriginalInputWord(U f,U p){if(f!=0x2222u)std::abort();calls.push_back({f,p,0u,0u});return m.at(p+32u);}
    U CallOriginalInputState(U f,U p,U a,U b){if(f!=0x3333u||b)std::abort();calls.push_back({f,p,a,b});return m.at(p+36u);}
    U CallContextMetadata(U f,U p){if(f!=0x4444u||p!=0x2000u)std::abort();calls.push_back({f,p,0u,0u});return 0x6000u;}
  } ops;
  constexpr U frame=0x1000u,owner=0x2000u,obj=0x3000u,attr=0x4000u,alternate=0x4100u,rec=0x3400u,map=0x5000u,device=0x9000u;
  ops.m={{frame+4u,attr},{frame+12u,owner},{owner,0x2100u},{0x2108u,0x4444u},{0x6000u+24u,0x82e4de64u},{owner+920u,0u},{owner+989u,1u},{owner+948u,obj},{obj+272u,0x20u},{obj+276u,0x3100u},{0x311cu,0x3201u},{0x3220u+92u,rec},{rec-4u,1u},{rec+4u,0x10cff07bu},{rec+16u,map},{rec+20u,0u},{map-4u,2u},{0x82e71760u,0x7000u},{0x7000u,0x7100u},{0x7110u,0x1111u},{0x82001db0u,0x3e75c28fu},{0x82e522f8u,15u},{0x82e72678u,0x8000u},{0x8000u+164u+92u*15u,device},{device,0x9100u},{0x9100u+80u,device},{0x9100u+88u,0xa000u},{0xa000u,0xa100u},{0xa008u,0u},{0xa108u,0u},{0xa100u,0xb000u},{0xb000u,0xc000u},{0xb008u,0xb010u},{0xb010u,0xc080u},{0xb018u,0u},{0xc000u,0xd000u},{0xc080u,0xd000u},{0xc020u,0x50000008u},{0xc0a0u,0x10000010u},{0xc024u,1u},{0xc0a4u,0u},{0xd00cu,0x2222u},{0xd010u,0x3333u},{map+4u,0xe000u},{map+8u,0u},{map+12u,1u},{0xe01cu,0xf001u},{0xf00cu,0u},{0xf014u,7u},{map+20u,0xe020u},{map+24u,0u},{map+28u,2u},{0xe03cu,0xf041u},{0xf04cu,2u},{0xf054u,8u},{attr+12u,0x11223344u},{alternate+12u,0x55667788u}};
  // Both mappings required: one nonzero result is insufficient.
  check(!QueryOriginalInputCommand(obj,0x10cff07bu,ops));
  check(ops.calls==std::vector<std::array<U,4>>{{0x2222u,0xc000u,0u,0u},{0x3333u,0xc000u,7u,0u},{0x2222u,0xc000u,0u,0u},{0x2222u,0xc080u,0u,0u},{0x3333u,0xc080u,8u,0u}});
  ops.m[rec+20u]=1u;ops.calls.clear();check(QueryOriginalInputCommand(obj,0x10cff07bu,ops));check(ops.calls.size()==5u); // no early success
  ops.m[rec+20u]=0u;ops.m[0xc0a4u]=2u;check(QueryOriginalInputCommand(obj,0x10cff07bu,ops));
  ops.m[0xf04cu]=3u;check(!QueryOriginalInputCommand(obj,0x10cff07bu,ops));ops.m[0xf04cu]=2u;
  // Boundary handling outside the original's valid-record domain.
  ops.calls.clear();check(!QueryOriginalInputCommand(obj,0xdeadbeefu,ops)&&ops.calls.empty());
  ops.m[0x82e522f8u]=16u;check(!QueryOriginalInputCommand(obj,0x10cff07bu,ops)&&ops.calls.empty());ops.m[0x82e522f8u]=15u;
  ops.m[map-4u]=0xffffffffu;check(!QueryOriginalInputCommand(obj,0x10cff07bu,ops)&&ops.calls.empty());ops.m[map-4u]=2u;
  // Block captures attr before clock callback, jump/attack reload it.
  ops.m[frame+4u]=attr;check(TryBuildOriginalContextInput(0x8213b0d0u,frame,ops)&&ops.m[attr+12u]==0x11223301u&&ops.m[alternate+12u]==0x55667788u);
  ops.m[frame+4u]=attr;ops.m[rec+4u]=0x84055d8au;check(TryBuildOriginalContextInput(0x82120c40u,frame,ops)&&ops.m[attr+12u]==0x11223300u&&ops.m[alternate+12u]==0x55667701u);
  ops.m[frame+4u]=attr;ops.m[rec+4u]=0x514cb953u;ops.clock=0x3e75c28fu;ops.calls.clear();check(TryBuildOriginalContextInput(0x82154e60u,frame,ops)&&ops.calls.size()==1u&&ops.m[attr+12u]==0x11223300u);
  ops.clock=0x3f800000u;ops.m[frame+4u]=attr;ops.m[owner+920u]=1u;ops.calls.clear();check(TryBuildOriginalContextInput(0x82154e60u,frame,ops)&&ops.calls.size()==1u);
  const auto reads=ops.reads,writes=ops.writes;check(!TryBuildOriginalContextInput(0xffffffffu,0u,ops)&&ops.reads==reads&&ops.writes==writes);
  struct Restricted{} restricted;check(!TryBuildOriginalContextInput(0x8213b0d0u,0u,restricted));
}
