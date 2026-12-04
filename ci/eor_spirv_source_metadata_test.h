#pragma once
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <iterator>

// Pinned Diligent SPIRVShaderResources rejects parsed_ir.sources.empty().
// For these engine-generated modules require a real non-HLSL source
// record in the debug/source section, not a word-pattern inside operands.
template<class Words>
inline void VerifyEngineSpirvSourceMetadata(const Words& words) {
  const auto size=std::size(words);
  assert(size>=5u && words[0]==0x07230203u);
  unsigned sources=0;
  bool annotations_or_types=false;
  for(std::size_t i=5;i<size;) {
    const std::uint32_t count=words[i]>>16u,op=words[i]&65535u;
    assert(count && count<=size-i);
    if(!count || count>size-i)return;
    if(op==3u) {
      assert(!annotations_or_types && count==3u);
      assert(words[i+1]==2u && words[i+2]==450u);
      ++sources;
    }
    if(op==71u || op==72u || (op>=19u && op<=39u))annotations_or_types=true;
    i+=count;
  }
  assert(sources==1u);
}
