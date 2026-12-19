#include "../native_port/src/eor_native_pcm_audio_xaudio2.h"
#include <array>
#include <cassert>
#include <cstdint>
#include <iostream>
#include <limits>
#include <span>
#include <vector>

using namespace hulk::eor::audio;

int main() {
  constexpr std::array<std::int16_t,4> stereo{0,1000,-1000,0};
  constexpr std::array<std::int16_t,3> odd{0,1000,-1000};
  static_assert(ValidNativePcm16(stereo,48000,2));
  static_assert(ValidNativePcm16(stereo,44100,1));
  static_assert(ValidNativePcm16(stereo,96000,2));
  static_assert(!ValidNativePcm16(stereo,0,2));
  static_assert(!ValidNativePcm16(stereo,100000,2));
  static_assert(!ValidNativePcm16(stereo,48000,3));
  static_assert(!ValidNativePcm16(odd,48000,2));
  static_assert(!ValidNativePcm16(std::span<const std::int16_t>{},48000,1));
  static_assert(ValidNativePcmGain(1.0f,1.0f));
  static_assert(ValidNativePcmGain(2.0f,2.0f));
  static_assert(!ValidNativePcmGain(-0.1f,1.0f));
  static_assert(!ValidNativePcmGain(1.1f,1.0f));
  static_assert(!ValidNativePcmGain(std::numeric_limits<float>::infinity(),2.0f));
  static_assert(!ValidNativePcmGain(std::numeric_limits<float>::quiet_NaN(),2.0f));

  // Long cues remain valid; the bound prevents unbounded single-voice copies.
  std::vector<std::int16_t> long_sample(2u<<20);
  assert(ValidNativePcm16(long_sample,48000,2));
  std::vector<std::int16_t> oversized(kMaxNativePcm16Samples+1u);
  assert(!ValidNativePcm16(oversized,48000,1));

#ifdef _WIN32
  // Object/lifecycle contract only: no default audio endpoint is required.
  NativePcmXAudio2Output output;
  assert(!output.Ready());
  assert(output.ActiveVoices()==0u);
  output.StopAll();
#endif
  std::cout << "Native PCM16 XAudio2 contract PASS\n";
}
