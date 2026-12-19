#include "../native_port/src/eor_native_audio_xaudio2.h"
#include "../native_port/src/eor_native_audio_route.h"
#include "../native_port/src/eor_native_pcm_audio_xaudio2.h"
#include <array>
#include <cassert>
#include <cstdint>
#include <iostream>
#include <vector>
using namespace hulk::eor::audio;
int main() {
  static_assert(NativeHostOutputGain(-1)==0.f);
  static_assert(NativeHostOutputGain(0)==0.f);
  static_assert(NativeHostOutputGain(50)==0.5f);
  static_assert(NativeHostOutputGain(100)==1.f);
  static_assert(NativeHostOutputGain(150)==1.5f);
  static_assert(NativeHostOutputGain(200)==2.f);
  static_assert(NativeHostOutputGain(201)==0.f);
  NativeFmodOutputRoute route;
  assert(!route.CanPlayNative());
  route.Observe(OriginalPcmActivity::Silent);
  assert(route.CanPlayNative());
  route.Observe(OriginalPcmActivity::Unavailable);
  assert(!route.CanPlayNative());
  route.Observe(OriginalPcmActivity::Silent);
  assert(route.CanPlayNative());
  route.Observe(OriginalPcmActivity::Nonzero);
  assert(!route.CanPlayNative());
  route.Observe(OriginalPcmActivity::Unavailable);
  route.Observe(OriginalPcmActivity::Silent);
  assert(!route.CanPlayNative()); // original PCM ownership is sticky
  NativeFmodOutputRoute invalid;
  invalid.Observe(OriginalPcmActivity::Silent);
  invalid.Observe(static_cast<OriginalPcmActivity>(999));
  assert(!invalid.CanPlayNative());
  constexpr std::array<int16_t,4> stereo{0,1000,-1000,0};
  constexpr std::array<int16_t,3> odd{0,1000,-1000};
  static_assert(ValidPcm16(stereo,48000,2));
  static_assert(ValidNativePcm16(stereo,48000,2));
  static_assert(ValidNativePcm16(stereo,44100,1));
  static_assert(!ValidNativePcm16(stereo,0,2));
  static_assert(!ValidNativePcm16(stereo,48000,3));
  static_assert(!ValidNativePcm16(odd,48000,2));
  static_assert(!ValidNativePcm16(std::span<const int16_t>{},48000,1));
  static_assert(ValidNativePcmGain(1.0f,1.0f));
  static_assert(!ValidNativePcmGain(-0.1f,1.0f));
  static_assert(!ValidNativePcmGain(1.1f,1.0f));
  static_assert(ValidPcm16(stereo,44100,1));
  static_assert(!ValidPcm16(stereo,0,2));
  static_assert(!ValidPcm16(stereo,100000,2));
  static_assert(!ValidPcm16(stereo,48000,3));
  static_assert(!ValidPcm16(odd,48000,2));
  static_assert(!ValidPcm16(std::span<const int16_t>{},48000,1));
  assert(ValidPcm16(stereo,96000,2));
  // Valid longer original dialogue/music is not an artificial one-second
  // clip, while a single decoded allocation remains explicitly bounded.
  std::vector<int16_t> long_sample(2u<<20);
  assert(ValidPcm16(long_sample,48000,2));
  assert(ValidNativePcm16(long_sample,48000,2));
#ifdef _WIN32
  // Link the actual Windows-only mixer implementation and its SDK imports.
  // Hosted CI may have no default audio endpoint; Ready() is not required.
  NativePcmXAudio2Output output;
  assert(!output.Ready());
  assert(output.ActiveVoices()==0u);
  output.StopAll();
#endif
  std::cout << "Native PCM16 audio buffer contract PASS\n";
}
