#pragma once
// Native Windows output for the existing, authentic mixed game PCM.
// This is the output boundary, not a replacement for original FMOD/XMA
// event selection or the game-side sound runtime.
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <thread>
#include <mutex>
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
    std::lock_guard lock(lifecycle_);
    if(shutdown_)return false;
    if(voice_ && !failed_.load(std::memory_order_acquire))return true;
    CloseEndpoint();
    failed_.store(false,std::memory_order_release);
    if(OpenEndpoint())return true;
    const bool wait_for_endpoint=missing_default_endpoint_;
    CloseEndpoint();
    failed_.store(true,std::memory_order_release);
    if(wait_for_endpoint) {
      next_reopen_=std::chrono::steady_clock::now()+std::chrono::seconds(1);
      REXAPU_WARN("[HULK/XAUDIO2-OUTPUT] no default endpoint; preserving audio clock while waiting for a real device");
      return true;
    }
    return false;
  }
 private:
  // This runs only on the owner/producer thread, never an XAudio2 callback.
  bool OpenEndpoint() {
    missing_default_endpoint_=false;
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
    const HRESULT mastering_result=engine_->CreateMasteringVoice(&master_);
    missing_default_endpoint_=mastering_result==HRESULT_FROM_WIN32(ERROR_NOT_FOUND) ||
        mastering_result==static_cast<HRESULT>(ERROR_NOT_FOUND);
    if(missing_default_endpoint_ || FAILED(mastering_result) || !master_)return false;
    XAUDIO2_VOICE_DETAILS details{};
    master_->GetVoiceDetails(&details);
    const auto mode=GetOutputChannels();
    mono_=mode==OutputChannels::kMono;
    // Only choose six source channels when the endpoint can accept a
    // surround mix. A plain WAVEFORMATEX cannot describe its speaker order.
    const auto create_source=[&](uint32_t count) {
      WAVEFORMATEXTENSIBLE format{};
      auto& base=format.Format;
      base.wFormatTag=count==6 ? WAVE_FORMAT_EXTENSIBLE:WAVE_FORMAT_IEEE_FLOAT;
      base.nChannels=static_cast<WORD>(count);
      base.nSamplesPerSec=48000;
      base.wBitsPerSample=32;
      base.nBlockAlign=static_cast<WORD>(count*sizeof(float));
      base.nAvgBytesPerSec=base.nSamplesPerSec*base.nBlockAlign;
      if(count==6) {
        base.cbSize=22;
        format.Samples.wValidBitsPerSample=32;
        // Standard 5.1 interleaved order: FL, FR, FC, LFE, BL, BR.
        format.dwChannelMask=0x3fu;
        // KSDATAFORMAT_SUBTYPE_IEEE_FLOAT, without an external GUID dependency.
        format.SubFormat=GUID{0x00000003,0x0000,0x0010,
                             {0x80,0x00,0x00,0xaa,0x00,0x38,0x9b,0x71}};
      }
      IXAudio2SourceVoice* candidate=nullptr;
      if(FAILED(engine_->CreateSourceVoice(&candidate,&base,0,
                XAUDIO2_DEFAULT_FREQ_RATIO,this)))return false;
      if(FAILED(candidate->Start())) {candidate->DestroyVoice();return false;}
      voice_=candidate;
      channels_=count;
      return true;
    };
    const bool surround=mode==OutputChannels::kAuto && details.InputChannels>=6;
    if(surround && !create_source(6)) {
      REXAPU_WARN("[HULK/XAUDIO2-OUTPUT] surround source unavailable; trying stereo");
    }
    if(!voice_ && !create_source(2))return false;
    if(failed_.load(std::memory_order_acquire))return false;
    // Optional game-owned callback. In all other SDK applications the
    // symbol is absent, so native output behaves exactly as before.
    activity_=reinterpret_cast<ActivityCallback>(GetProcAddress(
        GetModuleHandleW(nullptr),"HulkOriginalPcmActivity"));
    InvalidateSilence();
    REXAPU_INFO("[HULK/XAUDIO2-OUTPUT] active: {} channels at 48000 Hz",channels_);
    return true;
  }
 public:
  void SubmitFrame(uint32_t frame_ptr) override {
    // Serialize producer submission and endpoint ownership. XAudio2
    // callbacks never take this mutex; DestroyVoice can wait for them.
    std::lock_guard lock(lifecycle_);
    if(shutdown_)return;
    if(failed_.load(std::memory_order_acquire) || !voice_) {
      // A device loss used to leave the driver permanently silent.
      // Retry on the submitting thread, not from OnCriticalError.
      // While unavailable, keep the original game's callback cadence.
      if(!RecoverEndpoint()) {
        std::this_thread::sleep_for(std::chrono::microseconds(5333));
        semaphore_->Release(1,nullptr);
        return;
      }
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
    const bool muted=REXCVAR_GET(audio_mute) || !(gain>0.f);
    if(muted)
      std::fill_n(slot->pcm.data(),channels_*kSamples,0.f);
    else if(channels_==2) {
      conversion::sequential_6_BE_to_interleaved_2_LE(
          slot->pcm.data(),input,kSamples,GetStereoFold(),gain);
      if(mono_)FoldStereoToMono(slot->pcm.data(),kSamples);
    } else {
      conversion::sequential_6_BE_to_interleaved_6_LE(
          slot->pcm.data(),input,kSamples,GetSurroundMix(),gain);
    }
    bool silent=false;
    if(activity_ && !original_nonzero_) {
      if(muted)InvalidateSilence();
      else {
        silent=std::all_of(slot->pcm.begin(),slot->pcm.begin()+channels_*kSamples,
                           [](float value){return value==0.f;});
        if(!silent) {
          // Any nonzero (including non-finite) sample is NOT silence.
          // Give the original route priority before submitting this PCM.
          original_nonzero_=true;activity_(1u);
        }
      }
    }
    XAUDIO2_BUFFER buffer{};
    buffer.AudioBytes=static_cast<UINT32>(channels_*kSamples*sizeof(float));
    buffer.pAudioData=reinterpret_cast<const BYTE*>(slot->pcm.data());
    buffer.pContext=slot;
    // Storage is stable through OnBufferEnd. No allocation, polling,
    // copying of queued frames, or lock acquisition on the callback.
    if(failed_.load(std::memory_order_acquire) ||
       FAILED(voice_->SubmitSourceBuffer(&buffer))) {
      InvalidateSilence();Fail();
    } else if(silent && activity_ && !original_nonzero_ && silent_frames_<188u) {
      // 188 successfully queued 256-sample blocks are about one second
      // at 48 kHz. No silence is inferred from device initialization.
      if(++silent_frames_==188u)activity_(2u);
    }
  }
  void Shutdown() noexcept {
    std::lock_guard lock(lifecycle_);
    shutdown_=true;
    CloseEndpoint();
  }
 private:
  using ActivityCallback=void(*)(uint32_t);
  void InvalidateSilence() noexcept {
    if(activity_ && silent_frames_)activity_(0u);
    silent_frames_=0;
  }
  void CloseEndpoint() noexcept {
    InvalidateSilence();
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
  bool RecoverEndpoint() {
    using Clock=std::chrono::steady_clock;
    const auto now=Clock::now();
    if(now<next_reopen_)return false;
    // No old callback may still refer to a reused PCM slot. Destroy
    // the old source, unregister the old engine callback and release
    // its COM ownership BEFORE resetting the failure latch.
    next_reopen_=now+std::chrono::seconds(1);
    CloseEndpoint();
    // A stopped or failed voice may never deliver OnBufferEnd.
    // Exchange-based Return releases each outstanding credit once.
    for(auto& slot:slots_)Return(&slot);
    failed_.store(false,std::memory_order_release);
    if(OpenEndpoint()) {
      next_reopen_={};
      REXAPU_INFO("[HULK/XAUDIO2-OUTPUT] recovered default audio endpoint");
      return true;
    }
    CloseEndpoint();
    failed_.store(true,std::memory_order_release);
    return false;
  }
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
    // No slot is reused until the failed endpoint has been destroyed
    // on the submitting thread. Return credits exactly once even if an
    // OnBufferEnd arrives before that teardown completes.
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
  std::mutex lifecycle_;
  std::chrono::steady_clock::time_point next_reopen_{};
  bool shutdown_=false,missing_default_endpoint_=false;
  uint32_t channels_=2;
  bool mono_=false;
  ActivityCallback activity_=nullptr;
  uint32_t silent_frames_=0;
  bool original_nonzero_=false;
};
} // namespace rex::audio::hulk_output
