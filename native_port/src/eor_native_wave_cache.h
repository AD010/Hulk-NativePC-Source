#pragma once
#include <cstdint>
#include <cstddef>
#include <vector>
#include <map>
#include <memory>
#include <utility>
#include <algorithm>
#include <optional>
#include <array>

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

// A completion for a different cue must not immediately evict a long
// uncached waveform or a completed failure. Keep a bounded FIFO of
// distinct completions; the game can abandon cues, so old entries must
// still be evictable. No allocation takes place in this handoff.
class NativeWaveHandoff {
 public:
  using Key=NativeWaveCache::Key;
  using Wave=NativeWaveCache::Wave;
  explicit NativeWaveHandoff(size_t sample_budget=48u<<20) noexcept
      : sample_budget_(sample_budget) {}
  void Store(Key key,Wave wave) noexcept {
    if(const auto old=Find(key);old<count_)Erase(old);
    const auto incoming=Samples(wave);
    // Preserve the pre-existing ability to hand off a single oversized
    // decode. It cannot coexist with other retained completions.
    while(count_ && (count_==entries_.size() || incoming>sample_budget_ ||
                     samples_>sample_budget_-incoming))Erase(0);
    entries_[count_++]={key,std::move(wave)};
    samples_+=incoming;
  }
  bool Ready(Key key) const noexcept {return Find(key)<count_;}
  std::optional<Wave> Take(Key key) noexcept {
    const auto at=Find(key);
    if(at==count_)return {};
    // Erase must account for the original PCM size before moving it.
    std::optional<Wave> result(std::in_place,entries_[at].second);
    Erase(at);
    return result;
  }
  void Clear() noexcept {while(count_)Erase(count_-1u);}
 private:
  static size_t Samples(const Wave& wave) noexcept {return wave?wave->pcm.size():0u;}
  size_t Find(Key key) const noexcept {
    for(size_t i=0;i<count_;++i)if(entries_[i].first==key)return i;
    return count_;
  }
  void Erase(size_t at) noexcept {
    samples_-=Samples(entries_[at].second);
    for(size_t i=at+1u;i<count_;++i)entries_[i-1u]=std::move(entries_[i]);
    entries_[--count_]={};
  }
  std::array<std::pair<Key,Wave>,4> entries_{};
  size_t sample_budget_,count_=0,samples_=0;
};
}
