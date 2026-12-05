#pragma once
#include <cstddef>
#include <cstdint>
#include <map>
#include <span>
#include <vector>

namespace hulk::eor::gpu::live {
// The scalar bank represents NORMAL/TANGENT as uint4 followed by asfloat.
// A live declaration still supplies the source format and semantic; a
// uint4 interface alone does not establish a floating-point bit carrier.
inline uint32_t ScalarNormalTangentFloatBitcastMask(std::span<const uint32_t> words,
    uint32_t* declared_uint4_mask=nullptr) {
  if(declared_uint4_mask)*declared_uint4_mask=0;
  if(words.size()<5 || words[0]!=0x07230203u)return 0;
  struct Type {uint32_t op,a,b;};
  std::map<uint32_t,Type> types;
  std::map<uint32_t,uint32_t> locations,inputs;
  struct Load {uint32_t type,id;};
  std::map<uint32_t,std::vector<Load>> loads;
  std::map<uint32_t,std::vector<uint32_t>> casts;
  for(size_t i=5;i<words.size();) {
    const auto n=words[i]>>16u,op=words[i]&65535u;
    if(!n || n>words.size()-i)return 0;
    const auto* w=words.data()+i;
    if(op==71u && n==4u && w[2]==30u)locations.emplace(w[1],w[3]);
    else if((op==21u || op==23u || op==32u) && n==4u)types.emplace(w[1],Type{op,w[2],w[3]});
    else if(op==22u && n==3u)types.emplace(w[1],Type{op,w[2],0});
    else if(op==59u && n>=4u && w[3]==1u)inputs.emplace(w[2],w[1]);
    else if(op==61u && n>=4u)loads[w[3]].push_back({w[1],w[2]});
    else if(op==124u && n==4u)casts[w[3]].push_back(w[1]);
    i+=n;
  }
  const auto vector4=[&](uint32_t id,bool integer) {
    const auto v=types.find(id);
    if(v==types.end() || v->second.op!=23u || v->second.b!=4u)return false;
    const auto s=types.find(v->second.a);
    return s!=types.end() && s->second.a==32u &&
        (integer ? s->second.op==21u && s->second.b==0u : s->second.op==22u);
  };
  uint32_t mask=0,declared=0,seen=0,duplicates=0;
  for(const auto& [id,pointer]:inputs) {
    const auto l=locations.find(id);
    if(l==locations.end() || (l->second!=1u && l->second!=2u))continue;
    const uint32_t bit=1u<<l->second;
    duplicates|=seen&bit;seen|=bit;
    const auto ptr=types.find(pointer);
    if(ptr==types.end() || ptr->second.op!=32u || ptr->second.a!=1u || !vector4(ptr->second.b,true))continue;
    declared|=bit;
    const auto reads=loads.find(id);
    if(reads==loads.end() || reads->second.empty())continue;
    bool valid=true;
    for(const auto& read:reads->second) {
      const auto c=casts.find(read.id);
      if(read.type!=ptr->second.b || c==casts.end() || c->second.size()!=1u || !vector4(c->second.front(),false)) {
        valid=false;break;
      }
    }
    if(valid)mask|=bit;
  }
  if(declared_uint4_mask)*declared_uint4_mask=declared&~duplicates;
  return mask&~duplicates;
}
} // namespace hulk::eor::gpu::live
