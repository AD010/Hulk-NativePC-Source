#pragma once
#include <cstdint>
namespace hulk::eor::audio {
// The original mixer always wins once it has produced real audible PCM.
// Native fallback may use only source-verified event voices and only while
// the original XAudio2 route has successfully queued a sustained silence.
// A device/volume/focus transition invalidates eligibility immediately.
// The host output setting is 0..200 percent, unlike per-event and
// per-bus FMOD gains (0..1). Invalid configuration must not be audible.
inline constexpr float NativeHostOutputGain(int32_t percent) noexcept {
  return percent>=0 && percent<=200 ? static_cast<float>(percent)/100.f : 0.f;
}
enum class OriginalPcmActivity : uint32_t { Unavailable=0, Nonzero=1, Silent=2 };
class NativeFmodOutputRoute {
 public:
  constexpr void Observe(OriginalPcmActivity activity) noexcept {
    switch(activity) {
      case OriginalPcmActivity::Unavailable:silent_=false;break;
      case OriginalPcmActivity::Nonzero:original_seen_=true;silent_=false;break;
      case OriginalPcmActivity::Silent:silent_=true;break;
      default:silent_=false;break;
    }
  }
  constexpr bool CanPlayNative() const noexcept {return silent_&&!original_seen_;}
 private:
  bool original_seen_=false,silent_=false;
};
}
