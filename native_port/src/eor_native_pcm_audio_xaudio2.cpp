#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include "eor_native_pcm_audio_xaudio2.h"
#include <windows.h>
#include <objbase.h>
#include <xaudio2.h>
#include <algorithm>
#include <array>
#include <limits>
#include <mutex>
#include <vector>

namespace hulk::eor::audio {
namespace {
std::optional<std::size_t> BusIndex(NativePcmBus bus) noexcept {
  const auto i=static_cast<std::size_t>(bus);
  return i<3u?std::optional<std::size_t>{i}:std::nullopt;
}
}
struct NativePcmXAudio2Output::State {
  struct Voice {
    IXAudio2SourceVoice* source=nullptr;
    NativePcmVoiceId id=0;
    NativePcmBus bus=NativePcmBus::Effects;
    float gain=1.0f;
    bool paused=false;
    std::vector<std::int16_t> samples;
    ~Voice() noexcept {
      if(!source)return;
      source->Stop(0);
      source->FlushSourceBuffers();
      source->DestroyVoice();
      source=nullptr;
    }
  };
  mutable std::mutex mutex;
  CO_MTA_USAGE_COOKIE mta{};
  bool mta_owned=false;
  IXAudio2* engine=nullptr;
  IXAudio2MasteringVoice* mastering=nullptr;
  std::vector<std::unique_ptr<Voice>> voices;
  std::array<float,3> bus_gains{1.0f,1.0f,1.0f};
  float master_gain=1.0f;
  bool muted=false;
  NativePcmVoiceId next_id=1;

  ~State() noexcept { Shutdown(); }
  void Shutdown() noexcept {
    voices.clear();
    if(mastering){mastering->DestroyVoice();mastering=nullptr;}
    if(engine){engine->Release();engine=nullptr;}
    if(mta_owned){CoDecrementMTAUsage(mta);mta_owned=false;}
  }
  bool ApplyVoice(Voice& v) noexcept {
    const auto index=BusIndex(v.bus);
    return index&&v.source&&SUCCEEDED(v.source->SetVolume(v.gain*bus_gains[*index]));
  }
  bool ApplyMaster() noexcept {
    return mastering&&SUCCEEDED(mastering->SetVolume(muted?0.0f:master_gain));
  }
};

NativePcmXAudio2Output::NativePcmXAudio2Output():state_(std::make_unique<State>()){}
NativePcmXAudio2Output::~NativePcmXAudio2Output() noexcept=default;

bool NativePcmXAudio2Output::Initialize() noexcept {
  if(!state_)return false;
  std::lock_guard lock(state_->mutex);
  if(state_->engine&&state_->mastering)return true;
  if(!state_->mta_owned){
    if(FAILED(CoIncrementMTAUsage(&state_->mta)))return false;
    state_->mta_owned=true;
  }
  IXAudio2* engine=nullptr;
  if(FAILED(XAudio2Create(&engine,0,XAUDIO2_DEFAULT_PROCESSOR))||!engine){
    state_->Shutdown();return false;
  }
  IXAudio2MasteringVoice* mastering=nullptr;
  if(FAILED(engine->CreateMasteringVoice(&mastering))||!mastering){
    engine->Release();state_->Shutdown();return false;
  }
  state_->engine=engine;
  state_->mastering=mastering;
  if(!state_->ApplyMaster()){state_->Shutdown();return false;}
  return true;
}
bool NativePcmXAudio2Output::Ready() const noexcept {
  if(!state_)return false;
  std::lock_guard lock(state_->mutex);
  return state_->engine&&state_->mastering;
}
std::optional<NativePcmVoiceId> NativePcmXAudio2Output::PlayPcm16(
    NativePcmBus bus,std::span<const std::int16_t> samples,
    std::uint32_t sample_rate,std::uint16_t channels,float gain) noexcept {
  if(!state_||!ValidNativePcm16(samples,sample_rate,channels)||
     !ValidNativePcmGain(gain,1.0f)||!BusIndex(bus))return std::nullopt;
  const auto byte_count=samples.size_bytes();
  if(byte_count>std::numeric_limits<UINT32>::max())return std::nullopt;
  try {
    std::lock_guard lock(state_->mutex);
    if(!state_->engine||!state_->mastering||!state_->next_id)return std::nullopt;
    auto voice=std::make_unique<State::Voice>();
    voice->samples.assign(samples.begin(),samples.end());
    voice->id=state_->next_id;
    voice->bus=bus;
    voice->gain=gain;

    WAVEFORMATEX format{};
    format.wFormatTag=WAVE_FORMAT_PCM;
    format.nChannels=channels;
    format.nSamplesPerSec=sample_rate;
    format.wBitsPerSample=16;
    format.nBlockAlign=static_cast<WORD>(channels*sizeof(std::int16_t));
    format.nAvgBytesPerSec=sample_rate*format.nBlockAlign;
    IXAudio2SourceVoice* source=nullptr;
    if(FAILED(state_->engine->CreateSourceVoice(
        &source,&format,0,XAUDIO2_DEFAULT_FREQ_RATIO,nullptr))||!source)
      return std::nullopt;
    voice->source=source;
    if(!state_->ApplyVoice(*voice))return std::nullopt;

    XAUDIO2_BUFFER buffer{};
    buffer.AudioBytes=static_cast<UINT32>(byte_count);
    buffer.pAudioData=reinterpret_cast<const BYTE*>(voice->samples.data());
    buffer.Flags=XAUDIO2_END_OF_STREAM;
    if(FAILED(source->SubmitSourceBuffer(&buffer))||FAILED(source->Start(0)))
      return std::nullopt;
    const auto id=voice->id;
    state_->voices.push_back(std::move(voice));
    ++state_->next_id;
    return id;
  } catch(...) { return std::nullopt; }
}
bool NativePcmXAudio2Output::PauseVoice(NativePcmVoiceId id,bool paused) noexcept {
  if(!state_||!id)return false;
  std::lock_guard lock(state_->mutex);
  for(auto& v:state_->voices)if(v->id==id){
    if(v->paused==paused)return true;
    const auto hr=paused?v->source->Stop(0):v->source->Start(0);
    if(FAILED(hr))return false;
    v->paused=paused;
    return true;
  }
  return false;
}
bool NativePcmXAudio2Output::StopVoice(NativePcmVoiceId id) noexcept {
  if(!state_||!id)return false;
  std::lock_guard lock(state_->mutex);
  const auto it=std::find_if(state_->voices.begin(),state_->voices.end(),
      [id](const auto& v){return v->id==id;});
  if(it==state_->voices.end())return false;
  state_->voices.erase(it);
  return true;
}
bool NativePcmXAudio2Output::SetVoiceGain(NativePcmVoiceId id,float gain) noexcept {
  if(!state_||!id||!ValidNativePcmGain(gain,1.0f))return false;
  std::lock_guard lock(state_->mutex);
  for(auto& v:state_->voices)if(v->id==id){
    const auto old=v->gain;
    v->gain=gain;
    if(!state_->ApplyVoice(*v)){v->gain=old;return false;}
    return true;
  }
  return false;
}
bool NativePcmXAudio2Output::SetBusVolume(NativePcmBus bus,float gain) noexcept {
  const auto index=BusIndex(bus);
  if(!state_||!index||!ValidNativePcmGain(gain,2.0f))return false;
  std::lock_guard lock(state_->mutex);
  const auto old=state_->bus_gains[*index];
  state_->bus_gains[*index]=gain;
  for(auto& v:state_->voices)if(v->bus==bus&&!state_->ApplyVoice(*v)){
    state_->bus_gains[*index]=old;
    for(auto& restore:state_->voices)if(restore->bus==bus)(void)state_->ApplyVoice(*restore);
    return false;
  }
  return true;
}
bool NativePcmXAudio2Output::SetMasterVolume(float gain) noexcept {
  if(!state_||!ValidNativePcmGain(gain,2.0f))return false;
  std::lock_guard lock(state_->mutex);
  const auto old=state_->master_gain;
  state_->master_gain=gain;
  if(state_->mastering&&!state_->ApplyMaster()){state_->master_gain=old;return false;}
  return true;
}
void NativePcmXAudio2Output::SetMuted(bool muted) noexcept {
  if(!state_)return;
  std::lock_guard lock(state_->mutex);
  const auto old=state_->muted;
  state_->muted=muted;
  if(state_->mastering&&!state_->ApplyMaster())state_->muted=old;
}
void NativePcmXAudio2Output::Update() noexcept {
  if(!state_)return;
  std::lock_guard lock(state_->mutex);
  auto it=state_->voices.begin();
  while(it!=state_->voices.end()){
    XAUDIO2_VOICE_STATE current{};
    (*it)->source->GetState(&current,XAUDIO2_VOICE_NOSAMPLESPLAYED);
    if(current.BuffersQueued==0)it=state_->voices.erase(it);else ++it;
  }
}
void NativePcmXAudio2Output::StopAll() noexcept {
  if(!state_)return;
  std::lock_guard lock(state_->mutex);
  state_->voices.clear();
}
std::size_t NativePcmXAudio2Output::ActiveVoices() const noexcept {
  if(!state_)return 0;
  std::lock_guard lock(state_->mutex);
  return state_->voices.size();
}
} // namespace hulk::eor::audio
