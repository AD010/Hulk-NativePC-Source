#pragma once
#include <cstddef>
#include <cstdint>
#include <span>

namespace hulk::eor::aot {
// The USA XDK defaults to last-vertex provoking, while the native line
// pipeline has first-vertex provoking. A fragment shader with no Flat
// decoration is independent of this choice. Be conservative: reject
// Flat on any declaration, even an unused one, including group/member
// decorations. This is used only with an already authenticated SPIR-V.
inline bool OriginalLineFragmentInterpolationIndependent(
    std::span<const uint32_t> words) noexcept {
  if(words.size()<5u || words[0]!=0x07230203u || !words[3])return false;
  bool fragment=false;
  for(size_t i=5;i<words.size();) {
    const uint32_t n=words[i]>>16u,op=words[i]&65535u;
    if(!n || n>words.size()-i)return false;
    if(op==15u) {
      if(n<4u || words[i+1]!=4u)return false;
      fragment=true;
    } else if(op==71u) {
      if(n<3u || words[i+2]==14u)return false;
    } else if(op==72u) {
      if(n<4u || words[i+3]==14u)return false;
    }
    i+=n;
  }
  return fragment;
}
} // namespace hulk::eor::aot
