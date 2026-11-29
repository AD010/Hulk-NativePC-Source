#pragma once
// Native Windows output for the existing, authentic mixed game PCM.
// This is the output boundary, not a replacement for original FMOD/XMA
// event selection or the game-side sound runtime.
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <thread>
#include <cstring>
#include <cstdint>
#include <rex/audio/audio_driver.h>
#include <rex/audio/conversion.h>
#include <rex/audio/downmix.h>
#include <rex/audio/flags.h>
#include <rex/thread.h>
#include <rex/logging.h>
#include <windows.h>
#include <xaudio2.h>
#include <objbase.h>
#if defined(_MSC_VER)
#pragma comment(lib,"xaudio2.lib")
#pragma comment(lib,"ole32.lib")
#endif

namespace rex::audio::hulk_output {
class XAudioOutput final : public AudioDriver, private IXAudio2VoiceCallback,
                           private IXAudio2EngineCallback {
 public:
  XAudioOutput(memory::Memory* memory,rex::thread::Semaphore* semaphore)
      : AudioDriver(memory),semaphore_(semaphore) {}
  ~XAudioOutput() override { Shutdown(); }
  bool Initialize() {
    // Windows 10/11 system XAudio2 2.9. The output voice belongs to this
    // driver alone, not to the experimental shadow event mixer.
    // The caller may already use STA. Balance the temporary thread COM
    // reference on this thread; retain the process MTA until Shutdown,
    // which can run on a different game thread.
    const HRESULT com=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    if(FAILED(com) && com!=RPC_E_CHANGED_MODE)return false;
    struct ScopedCom {bool owned;~ScopedCom(){if(owned)CoUninitialize();}} scope{SUCCEEDED(com)};
    if(FAILED(CoIncrementMTAUsage(&mta_)))return false;
    mta_owned_=true;
    if(FAILED(XAudio2Create(&engine_,0,XAUDIO2_DEFAULT_PROCESSOR)))return false;
    if(FAILED(engine_->RegisterForCallbacks(this)))return false;
    callbacks_registered_=true;
    if(FAILED(engine_->CreateMasteringVoice(&master_)))return false;
    XAUDIO2_VOICE_DETAILS details{};
    master_->GetVoiceDetails(&details);
    const auto mode=GetOutputChannels();
    mono_=mode==OutputChannels::kMono;
    channels_=mode==OutputChannels::kAuto && details.InputChannels>2 ? 6u:2u;
    WAVEFORMATEX format{};
    format.wFormatTag=WAVE_FORMAT_IEEE_FLOAT;
    format.nChannels=static_cast<WORD>(channels_);
    format.nSamplesPerSec=48000;
    format.wBitsPerSample=32;
    format.nBlockAlign=static_cast<WORD>(channels_*sizeof(float));
    format.nAvgBytesPerSec=format.nSamplesPerSec*format.nBlockAlign;
    if(FAILED(engine_->CreateSourceVoice(&voice_,&format,0,
              XAUDIO2_DEFAULT_FREQ_RATIO,this)))return false;
    if(FAILED(voice_->Start()))return false;
    REXAPU_INFO("[HULK/XAUDIO2-OUTPUT] active: {} channels at 48000 Hz",channels_);
    return true;
  }
  void SubmitFrame(uint32_t frame_ptr) override {
    if(failed_.load(std::memory_order_acquire) || !voice_) {
      // Preserve game callback pacing on a failed endpoint instead of
      // hanging the audio worker or spinning on immediate credits.
      std::this_thread::sleep_for(std::chrono::microseconds(5333));
      semaphore_->Release(1,nullptr);
      return;
    }
    Slot* slot=nullptr;
    for(auto& entry:slots_) {
      bool expected=false;
      if(entry.busy.compare_exchange_strong(expected,true,std::memory_order_acq_rel)) {
        slot=&entry;break;
      }
    }
    // The parent AudioSystem admits at most 64 frames, one credit per
    // completion. A full pool means a caller violated that contract.
    if(!slot) {
      std::this_thread::sleep_for(std::chrono::microseconds(5333));
      semaphore_->Release(1,nullptr);
      return;
    }
    const auto* input=memory_->TranslateVirtual<float*>(frame_ptr);
    const auto gain=GetOutputGain();
    if(REXCVAR_GET(audio_mute))
      std::fill_n(slot->pcm.data(),channels_*kSamples,0.f);
    else if(channels_==2) {
      conversion::sequential_6_BE_to_interleaved_2_LE(
          slot->pcm.data(),input,kSamples,GetStereoFold(),gain);
      if(mono_)FoldStereoToMono(slot->pcm.data(),kSamples);
    } else {
      conversion::sequential_6_BE_to_interleaved_6_LE(
          slot->pcm.data(),input,kSamples,GetSurroundMix(),gain);
    }
    XAUDIO2_BUFFER buffer{};
    buffer.AudioBytes=static_cast<UINT32>(channels_*kSamples*sizeof(float));
    buffer.pAudioData=reinterpret_cast<const BYTE*>(slot->pcm.data());
    buffer.pContext=slot;
    // Storage is stable through OnBufferEnd. No allocation, polling,
    // copying of queued frames, or lock acquisition on the callback.
    if(failed_.load(std::memory_order_acquire) ||
       FAILED(voice_->SubmitSourceBuffer(&buffer))) {
      Fail();
    }
  }
  void Shutdown() noexcept {
    // DestroyVoice waits for processing callbacks before the queue
    // storage or parent semaphore can be released.
    if(voice_) {voice_->DestroyVoice();voice_=nullptr;}
    if(master_) {master_->DestroyVoice();master_=nullptr;}
    if(engine_) {
      if(callbacks_registered_)engine_->UnregisterForCallbacks(this);
      callbacks_registered_=false;
      engine_->Release();engine_=nullptr;
    }
    if(mta_owned_){CoDecrementMTAUsage(mta_);mta_owned_=false;}
  }
 private:
  static constexpr size_t kSamples=256;
  struct Slot {
    std::atomic<bool> busy{false};
    std::array<float,kSamples*6> pcm{};
  };
  void Return(Slot* slot) noexcept {
    if(slot && slot->busy.exchange(false,std::memory_order_acq_rel))
      semaphore_->Release(1,nullptr);
  }
  void Fail() noexcept {
    // Once failed no slot is reused by this driver. Return the outstanding
    // credits exactly once even if an OnBufferEnd arrives afterwards.
    failed_.store(true,std::memory_order_release);
    for(auto& slot:slots_)Return(&slot);
  }
  void STDMETHODCALLTYPE OnVoiceProcessingPassStart(UINT32) noexcept override {}
  void STDMETHODCALLTYPE OnVoiceProcessingPassEnd() noexcept override {}
  void STDMETHODCALLTYPE OnStreamEnd() noexcept override {}
  void STDMETHODCALLTYPE OnBufferStart(void*) noexcept override {}
  void STDMETHODCALLTYPE OnBufferEnd(void* context) noexcept override {
    Return(static_cast<Slot*>(context));
  }
  void STDMETHODCALLTYPE OnLoopEnd(void*) noexcept override {}
  void STDMETHODCALLTYPE OnVoiceError(void*,HRESULT) noexcept override {Fail();}
  void STDMETHODCALLTYPE OnProcessingPassStart() noexcept override {}
  void STDMETHODCALLTYPE OnProcessingPassEnd() noexcept override {}
  void STDMETHODCALLTYPE OnCriticalError(HRESULT) noexcept override {Fail();}
  rex::thread::Semaphore* semaphore_;
  CO_MTA_USAGE_COOKIE mta_{};
  bool mta_owned_=false,callbacks_registered_=false;
  IXAudio2* engine_=nullptr;
  IXAudio2MasteringVoice* master_=nullptr;
  IXAudio2SourceVoice* voice_=nullptr;
  std::array<Slot,64> slots_{};
  std::atomic<bool> failed_{false};
  uint32_t channels_=2;
  bool mono_=false;
};
} // namespace rex::audio::hulk_output
