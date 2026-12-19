#pragma once
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>

namespace hulk::eor::audio {
enum class NativePcmBus : std::uint8_t { Music=0, Effects=1, Dialogue=2 };
using NativePcmVoiceId=std::uint64_t;
inline constexpr std::size_t kMaxNativePcm16Samples=24u<<20u;

inline constexpr bool ValidNativePcm16(std::span<const std::int16_t> samples,
    std::uint32_t sample_rate,std::uint16_t channels) noexcept {
  return (channels==1u||channels==2u) && sample_rate>=4000u &&
      sample_rate<=96000u && !samples.empty() &&
      samples.size()<=kMaxNativePcm16Samples && samples.size()%channels==0u;
}
inline constexpr bool ValidNativePcmGain(float gain,float maximum) noexcept {
  return gain>=0.0f && gain<=maximum;
}

// Native Windows system-XAudio2 output for decoded PCM16. No game archive,
// FEV/FSB3, XMA, XDK or guest-memory dependency is part of this interface.
class NativePcmXAudio2Output final {
 public:
  NativePcmXAudio2Output();
  ~NativePcmXAudio2Output() noexcept;
  NativePcmXAudio2Output(const NativePcmXAudio2Output&)=delete;
  NativePcmXAudio2Output& operator=(const NativePcmXAudio2Output&)=delete;

  bool Initialize() noexcept;
  bool Ready() const noexcept;
  std::optional<NativePcmVoiceId> PlayPcm16(NativePcmBus bus,
      std::span<const std::int16_t> samples,std::uint32_t sample_rate,
      std::uint16_t channels,float gain=1.0f) noexcept;
  bool PauseVoice(NativePcmVoiceId voice,bool paused) noexcept;
  bool StopVoice(NativePcmVoiceId voice) noexcept;
  bool SetVoiceGain(NativePcmVoiceId voice,float gain) noexcept;
  bool SetBusVolume(NativePcmBus bus,float gain) noexcept;
  bool SetMasterVolume(float gain) noexcept;
  void SetMuted(bool muted) noexcept;
  void Update() noexcept;
  void StopAll() noexcept;
  std::size_t ActiveVoices() const noexcept;
 private:
  struct State;
  std::unique_ptr<State> state_;
};
} // namespace hulk::eor::audio
