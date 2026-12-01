#pragma once
#include <cstdint>
#include <cstddef>
#include <vector>
#include <map>
#include <memory>
#include <utility>
#include <algorithm>
#include <optional>

namespace hulk::eor::audio {
// Immutable source PCM only: never cache event gain, DSP, pitch, pause,
// cursor or spatial state. All those belong to the individual voice.
struct NativeDecodedWave {
  uint32_t frames=0,rate=0;
  uint16_t channels=0;
  std::vector<int16_t> pcm;
};
class NativeWaveCache {
 public:
  using Key=std::pair<uint32_t,size_t>;
  using Wave=std::shared_ptr<const NativeDecodedWave>;
  explicit NativeWaveCache(size_t bytes=32u<<20,size_t entries=128)
      : limit_(bytes),entries_limit_(entries) {}
  template<class Decode>
  Wave Get(Key key,Decode&& decode) {
    if(auto it=entries_.find(key);it!=entries_.end()) {
      it->second.used=++serial_;
      return it->second.wave;
    }
    auto wave=decode();
    if(!wave || wave->pcm.empty())return {};
    const auto count=wave->pcm.size();
    // Oversized music is playable but does not evict all small effects.
    if(!entries_limit_ || count>limit_/sizeof(int16_t))return wave;
    const size_t bytes=count*sizeof(int16_t);
    while(!entries_.empty() && (bytes>limit_-bytes_ || entries_.size()>=entries_limit_)) {
      const auto victim=std::min_element(entries_.begin(),entries_.end(),
          [](const auto& a,const auto& b){return a.second.used<b.second.used;});
      bytes_-=victim->second.wave->pcm.size()*sizeof(int16_t);
      entries_.erase(victim);
    }
    entries_.emplace(key,Entry{wave,++serial_});
    bytes_+=bytes;
    return wave;
  }
  void Clear() noexcept {entries_.clear();bytes_=0;serial_=0;}
  size_t Bytes() const noexcept {return bytes_;}
  size_t Size() const noexcept {return entries_.size();}
 private:
  struct Entry{Wave wave;uint64_t used;};
  std::map<Key,Entry> entries_;
  size_t limit_,entries_limit_,bytes_=0;
  uint64_t serial_=0;
};

// Keep the most recent completed asynchronous decode until the matching
// cue consumes it. Unlike the LRU this also retains a failed (null) or
// oversized decode. A different cache hit must not erase the handoff.
class NativeWaveHandoff {
 public:
  using Key=NativeWaveCache::Key;
  using Wave=NativeWaveCache::Wave;
  void Store(Key key,Wave wave) noexcept {ready_.emplace(key,std::move(wave));}
  bool Ready(Key key) const noexcept {return ready_ && ready_->first==key;}
  std::optional<Wave> Take(Key key) noexcept {
    if(!Ready(key))return {};
    std::optional<Wave> result(std::in_place,std::move(ready_->second));
    ready_.reset();return result;
  }
  void Clear() noexcept {ready_.reset();}
 private:
  std::optional<std::pair<Key,Wave>> ready_;
};
}
