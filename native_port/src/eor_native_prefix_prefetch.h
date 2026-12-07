#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <set>
#include <utility>

namespace hulk::eor::gpu {
// Bounds speculative archive work across ALL deltas of one source epoch.
// No texture set or model hash admitted here is a live Draw ownership proof.
class NativePrefixPrefetchBudget final {
 public:
  static constexpr std::size_t TextureLimit=96,ModelLimit=96;
  bool Begin(uint64_t frame) noexcept {
    if(!frame || frame<frame_)return false;
    if(frame!=frame_) {frame_=frame;textures_.clear();models_.clear();}
    return true;
  }
  bool TryTextureSet(uint16_t mask,const std::array<uint32_t,16>& keys) {
    if(!frame_ || !mask || textures_.size()>=TextureLimit || Full())return false;
    for(unsigned i=0;i<16;++i)
      if(bool(mask&(1u<<i))!=bool(keys[i]))return false;
    return textures_.emplace(mask,keys).second;
  }
  bool TryModel(uint32_t hash) {
    return frame_ && hash && !Full() && models_.insert(hash).second;
  }
  bool Full() const noexcept {return models_.size()>=ModelLimit;}
 private:
  uint64_t frame_=0;
  std::set<std::pair<uint16_t,std::array<uint32_t,16>>> textures_;
  std::set<uint32_t> models_;
};
} // namespace hulk::eor::gpu
