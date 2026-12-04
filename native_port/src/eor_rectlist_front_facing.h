#pragma once
#include <cstdint>
#include <optional>
#include <span>
#include <vector>
#include <set>
#include <map>
namespace hulk::eor::aot {
// Nonpolygonal RECTLIST policy from Xenia 95a5c3ee250f (draw_util.h,
// IsPrimitivePolygonal). This is reference behavior, not silicon proof.
// Specialize only direct reads of the authenticated scalar compiler's
// FrontFacing input. Retain the interface and all original result IDs.
inline std::optional<std::vector<uint32_t>> RectFrontFacingConstantTrue(
    std::span<const uint32_t> words) {
  if(words.size()<5u || words[0]!=0x07230203u || !words[3] || words[3]==UINT32_MAX)return {};
  uint32_t face=0,type=0,first_function=0;bool fragment=false,variable=false,all_ints_32=true;
  std::set<uint32_t> bool_types;
  std::map<uint32_t,uint32_t> pointers;
  for(size_t i=5;i<words.size();) {
    auto n=words[i]>>16,op=words[i]&65535u;
    if(!n || n>words.size()-i)return {};
    const auto w=words.subspan(i,n);
    if(op==15u) {if(fragment || n<5u || w[1]!=4u)return {};fragment=true;}
    else if(op==20u && n==2u)bool_types.insert(w[1]);
    else if(op==21u && (n!=4u || w[2]!=32u))all_ints_32=false;
    else if(op==32u && n==4u && w[2]==1u)pointers.emplace(w[1],w[3]);
    else if(op==71u && n==4u && w[2]==11u && w[3]==17u) {
      if(face || !w[1] || w[1]>=words[3])return {};
      face=w[1];
    } else if(op==54u && !first_function)first_function=static_cast<uint32_t>(i);
    i+=n;
  }
  if(!fragment || !first_function)return {};
  if(!face)return std::vector<uint32_t>(words.begin(),words.end());
  for(size_t i=5;i<first_function;) {
    auto n=words[i]>>16,op=words[i]&65535u;
    if(op==59u && n==4u && words[i+2]==face) {
      const auto p=pointers.find(words[i+1]);
      if(variable || words[i+3]!=1u || p==pointers.end() || !bool_types.contains(p->second))return {};
      variable=true;type=p->second;
    }
    i+=n;
  }
  if(!variable)return {};
  const auto constant=words[3];
  std::vector<uint32_t> out(words.begin(),words.begin()+first_function);
  out[3]=constant+1u;
  out.insert(out.end(),{0x00030029u,type,constant}); // OpConstantTrue
  for(size_t i=first_function;i<words.size();) {
    const auto n=words[i]>>16,op=words[i]&65535u;
    const auto w=words.subspan(i,n);
    if(op==61u && n>=4u && w[3]==face) {
      if(n!=4u || w[1]!=type)return {};
      out.insert(out.end(),{0x00040053u,type,w[2],constant}); // OpCopyObject
    } else {
      // Fail closed on any other possible reference, including aliases.
      // Literal operands equal to this ID are conservatively rejected.
      for(size_t j=1;j<n;++j) {
        // OpExtInst instruction number and OpVectorShuffle selectors are
        // literals, not IDs (SPIR-V core grammar).
        if((op==12u && j==4u) || (op==79u && j>=5u) ||
           (op==251u && all_ints_32 && j>=3u && (j&1u)))continue;
        if(w[j]==face)return {};
      }
      out.insert(out.end(),w.begin(),w.end());
    }
    i+=n;
  }
  return out;
}
} // namespace hulk::eor::aot
