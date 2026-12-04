#pragma once
#include "eor_spirv_clip_position.h"
#include <map>
#include <set>
#include <span>
namespace hulk::eor::aot {
// Restricted first native rectangle path. The generated GS carries only
// Position. Unconsumed direct Location outputs of the VS may be discarded;
// any other builtin, block interface or fragment input is still unsupported.
// This is a negative interface gate, not proof of the original Draw.
inline bool PositionOnlyRectStageInterface(std::span<const uint32_t> words,
    uint32_t model) {
  if((model!=0u && model!=4u) || words.size()<5u ||
     words[0]!=0x07230203u || !words[3])return false;
  std::map<uint32_t,uint32_t> storage,builtins,locations;
  std::set<uint32_t> entry;
  bool found=false;
  for(size_t i=5;i<words.size();) {
    const auto n=words[i]>>16u,op=words[i]&65535u;
    if(!n || n>words.size()-i)return false;
    const auto w=words.subspan(i,n);i+=n;
    if(op==15u) {
      if(found || n<5u || w[1]!=model || !w[2] || w[2]>=words[3] ||
         w[3]!=0x6e69616du || w[4]!=0u)return false;
      found=true;
      for(size_t j=5;j<n;++j)
        if(!w[j] || w[j]>=words[3] || !entry.insert(w[j]).second)return false;
    } else if(op==59u) {
      if(n<4u || !w[2] || w[2]>=words[3] ||
         !storage.emplace(w[2],w[3]).second)return false;
    } else if(op==71u) {
      if(n<3u)return false;
      if(w[2]==11u || w[2]==30u) {
        if(n!=4u)return false;
        auto& map=w[2]==11u?builtins:locations;
        if(!map.emplace(w[1],w[3]).second)return false;
      }
    } else if(op==72u) {
      if(n<4u || w[3]==11u || w[3]==30u)return false;
    } else if(op==73u || op==74u || op==75u || op==332u) {
      // Group and ID decorations require a different reflection contract.
      return false;
    }
  }
  if(!found)return false;
  for(auto ident:entry)if(!storage.contains(ident))return false;
  unsigned position=0;
  for(const auto& [ident,kind]:storage) {
    if(model==4u && kind==1u)return false;
    if(model!=0u || kind!=3u)continue;
    if(!entry.contains(ident))return false;
    if(const auto b=builtins.find(ident);b!=builtins.end()) {
      if(b->second!=0u || locations.contains(ident) || ++position!=1u)return false;
    } else if(!locations.contains(ident))return false;
  }
  return model==4u || position==1u;
}
inline bool SupportsPositionOnlyRectShaders(std::span<const uint32_t> vs,
    std::span<const uint32_t> ps) {
  return PositionOnlyRectStageInterface(vs,0u) &&
         PositionOnlyRectStageInterface(ps,4u) &&
         ScalarPreservesClipXYW(vs,true,true);
}
} // namespace hulk::eor::aot
