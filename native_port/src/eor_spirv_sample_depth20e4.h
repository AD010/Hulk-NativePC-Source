#pragma once
#include "eor_spirv_fragment_depth20e4.h"
namespace hulk::eor::aot {
// Export clip Z,W without pre-dividing before clipping. Perspective
// interpolation of both followed by Z/W at the sample cancels the common
// perspective denominator. Location 15 is reserved only for this variant.
// Only standalone Position output stores are admitted; no geometry stage.
inline std::optional<std::vector<uint32_t>> LowerVertexSampleDepth20e4(std::span<const uint32_t> words) {
  using Words=std::vector<uint32_t>;
  if(words.size()<5 || words[0]!=0x07230203u || !words[3] || words[3]>0x3fffffu)return {};
  std::map<uint32_t,std::pair<uint32_t,Words>> types;
  std::map<uint32_t,uint32_t> outputs,locations;
  std::set<uint32_t> occupied,unsupported_outputs;
  uint32_t position=0;size_t entry=0,first_type=0,first_fn=0;
  for(size_t i=5;i<words.size();) {
    const auto n=words[i]>>16u,op=words[i]&65535u;
    if(!n || n>words.size()-i)return {};
    const auto w=words.subspan(i,n);
    if(op==15u) {
      if(entry || n<5u || w[1]!=0u || w[3]!=0x6e69616du || w[4]!=0u)return {};
      entry=i;
    }
    if(op==71u && n>=3u) {
      if(w[2]==30u && (n!=4u || !locations.emplace(w[1],w[3]).second))return {};
      if(w[2]!=0u && w[2]!=11u && w[2]!=13u && w[2]!=14u && w[2]!=30u)unsupported_outputs.insert(w[1]);
      if(w[2]==11u && n==4u && w[3]==0u){if(position)return {};position=w[1];}
    }
    if((op==72u && n>=4u && (w[3]==11u || w[3]==30u || w[3]==31u)) || op==73u || op==74u || op==75u || op==332u)return {};
    if(op>=19u && op<=39u) {
      if(!first_type)first_type=i;
      if(n>=2u && op!=39u)types.emplace(w[1],std::pair{op,Words(w.begin()+2,w.end())});
    }
    if(op==54u && !first_fn)first_fn=i;
    if(op==59u && n>=4u && !first_fn && w[3]==3u)outputs.emplace(w[2],w[1]);
    i+=n;
  }
  if(!entry || !first_type || !first_fn || !position || !outputs.contains(position))return {};
  const auto ep=words.subspan(entry,words[entry]>>16u);
  for(const auto& [var,pointer]:outputs)if(var!=position) {
    const auto loc=locations.find(var);const auto ptr=types.find(pointer);
    if(unsupported_outputs.contains(var) || loc==locations.end() || loc->second>=15u || !occupied.insert(loc->second).second ||
       ptr==types.end() || ptr->second.first!=32u || ptr->second.second.size()!=2u || ptr->second.second[0]!=3u ||
       std::find(ep.begin()+5,ep.end(),var)==ep.end())return {};
    uint32_t scalar=ptr->second.second[1];
    if(const auto v=types.find(scalar);v!=types.end() && v->second.first==23u) {
      if(v->second.second.size()!=2u || v->second.second[1]<2u || v->second.second[1]>4u)return {};
      scalar=v->second.second[0];
    }
    const auto st=types.find(scalar);
    if(st==types.end() || (st->second!=std::pair{22u,Words{32u}} && st->second!=std::pair{21u,Words{32u,0u}} && st->second!=std::pair{21u,Words{32u,1u}}))return {};
  }
  if(std::find(ep.begin()+5,ep.end(),position)==ep.end())return {};
  const auto ptr=types.find(outputs.at(position));
  if(ptr==types.end() || ptr->second.first!=32u || ptr->second.second.size()!=2u || ptr->second.second[0]!=3u)return {};
  const auto vec=types.find(ptr->second.second[1]);
  if(vec==types.end() || vec->second.first!=23u || vec->second.second.size()!=2u || vec->second.second[1]!=4u)return {};
  const auto fp=vec->second.second[0];
  const auto scalar=types.find(fp);
  if(scalar==types.end() || scalar->second!=std::pair{22u,Words{32u}})return {};
  uint32_t bound=words[3];
  const auto emit=[](Words& out,uint32_t op,std::initializer_list<uint32_t> args){out.push_back((uint32_t(args.size()+1u)<<16u)|op);out.insert(out.end(),args.begin(),args.end());};
  Words decl,out(words.begin(),words.begin()+5);
  const auto type=[&](uint32_t op,Words args){
    for(const auto& [key,t]:types)if(t==std::pair{op,args})return key;
    const auto r=bound++;decl.push_back((uint32_t(args.size()+2u)<<16u)|op);decl.push_back(r);decl.insert(decl.end(),args.begin(),args.end());return r;
  };
  const auto zw_type=type(23u,{fp,2u});const auto zw_ptr=type(32u,{3u,zw_type});const auto zw=bound++;
  emit(decl,59u,{zw_ptr,zw,3u});
  unsigned stores=0;
  for(size_t i=5;i<words.size();) {
    const auto n=words[i]>>16u,op=words[i]&65535u;const auto w=words.subspan(i,n);
    if(i==first_type)emit(out,71u,{zw,30u,15u});
    if(i==first_fn)out.insert(out.end(),decl.begin(),decl.end());
    if(i==entry) {out.push_back(((n+1u)<<16u)|15u);out.insert(out.end(),w.begin()+1,w.end());out.push_back(zw);i+=n;continue;}
    out.insert(out.end(),w.begin(),w.end());
    if(i>=first_fn) {
      if(op==62u && n>=3u && w[1]==position) {
        const auto r=bound++;emit(out,79u,{zw_type,r,w[2],w[2],2u,3u});emit(out,62u,{zw,r});++stores;
      } else if(std::find(w.begin()+1,w.end(),position)!=w.end())return {};
    }
    i+=n;
  }
  if(!stores)return {};
  out[3]=bound;return out;
}
} // namespace hulk::eor::aot
