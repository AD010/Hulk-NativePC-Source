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
  static constexpr std::size_t TextureLimit=96,ModelLimit=96,ShaderLimit=16;
  bool Begin(uint64_t frame) noexcept {
    if(!frame || frame<frame_)return false;
    if(frame!=frame_) {frame_=frame;textures_.clear();models_.clear();shaders_.clear();}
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
  // Separate cap for speculative GPU shader creation. A failure still
  // consumes an attempt, preventing repeated driver calls in one epoch.
  bool TryShader(uint32_t stage,const std::array<uint8_t,32>& digest) {
    return frame_ && (stage==1u || stage==2u) && shaders_.size()<ShaderLimit &&
        shaders_.emplace(stage,digest).second;
  }
  bool ShadersFull() const noexcept {return shaders_.size()>=ShaderLimit;}
  bool Full() const noexcept {return models_.size()>=ModelLimit;}
 private:
  uint64_t frame_=0;
  std::set<std::pair<uint16_t,std::array<uint32_t,16>>> textures_;
  std::set<uint32_t> models_;
  std::set<std::pair<uint32_t,std::array<uint8_t,32>>> shaders_;
};
} // namespace hulk::eor::gpu
