#if defined(_WIN32) && !defined(NOMINMAX)
#define NOMINMAX
#endif
#include "eor_native_audio_xaudio2.h"
#include "eor_native_wave_cache.h"
#include "eor_native_wave_job.h"
#include "eor_event_voice_group.h"
#include "eor_fmod_doppler.h"
#include "eor_live_dsp_stream.h"
#include "eor_reverb_route.h"
#include "eor_fev_seek_pcm.h"
#include "eor_fsb4_pcm.h"
#include "eor_fsb3_ima.h"
#include "eor_fmod_project.h"
#include "eor_fmod_live_cues.h"
#include "eor_archive.h"
#ifdef _WIN32
#include <xaudio2.h>
#include <xaudio2fx.h>
#include <x3daudio.h>
#include <objbase.h>
#include "eor_fsb3_mpeg_win.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <fstream>
#include <mutex>
#include <utility>
#include <vector>

namespace hulk::eor::audio {
namespace {
unsigned BusIndex(Bus bus) noexcept {return static_cast<unsigned>(bus);}
XAUDIO2_FILTER_PARAMETERS NativeFilter(VoiceFilter filter,float frequency,float one_over_q) noexcept {
  if(filter==VoiceFilter::Bypass)return {LowPassFilter,1.f,1.f};
  return {filter==VoiceFilter::HighPass?HighPassFilter:LowPassFilter,frequency,one_over_q};
}
bool ValidGain(float gain) noexcept {
  return std::isfinite(gain) && gain>=0.f && gain<=1.f;
}
}
// One callback object per streamed voice. The three PCM slots never move;
// the producer refills a slot only after XAudio2 releases it via OnBufferEnd.
class NativeLiveDspVoice final : public IXAudio2VoiceCallback {
 public:
  LiveDspStream stream;
  bool Prime(IXAudio2SourceVoice* source,uint16_t channels) noexcept {
    // A voice owns its submitted PCM slots until the host releases them.
    // Reject a second Prime rather than repopulating queued slot storage.
    if(!source || source_ || (channels!=1u && channels!=2u) ||
       disabled_.load() || finished_.load() || stream.AtEnd())return false;
    source_=source;channels_=channels;
    for(auto& slot:slots_){
      if(stream.AtEnd())break;
      if(!Submit(slot)){Disable();return false;}
    }
    return true;
  }
  void Disable() noexcept {disabled_.store(true);}
  bool Finished() const noexcept {return finished_.load();}
  void STDMETHODCALLTYPE OnVoiceProcessingPassStart(UINT32) noexcept override {}
  void STDMETHODCALLTYPE OnVoiceProcessingPassEnd() noexcept override {}
  void STDMETHODCALLTYPE OnStreamEnd() noexcept override {}
  void STDMETHODCALLTYPE OnBufferStart(void*) noexcept override {}
  void STDMETHODCALLTYPE OnLoopEnd(void*) noexcept override {}
  void STDMETHODCALLTYPE OnVoiceError(void*,HRESULT) noexcept override {finished_.store(true);}
  void STDMETHODCALLTYPE OnBufferEnd(void* context) noexcept override {
    if(disabled_.load()||finished_.load())return;
    for(auto& slot:slots_)if(context==&slot){
      if(slot.last){finished_.store(true);return;}
      if(!stream.AtEnd()&&!Submit(slot))finished_.store(true);
      return;
    }
    finished_.store(true);
  }
 private:
  struct Slot {std::array<int16_t,2048> pcm{};bool last=false;};
  bool Submit(Slot& slot) noexcept {
    if(disabled_.load()||!source_)return false;
    const size_t count=stream.Fill(std::span<int16_t>(slot.pcm).first(1024u*channels_));
    if(!count)return false;
    slot.last=stream.AtEnd();
    XAUDIO2_BUFFER buffer{};
    buffer.Flags=slot.last?XAUDIO2_END_OF_STREAM:0;
    buffer.AudioBytes=static_cast<UINT32>(count*sizeof(int16_t));
    buffer.pAudioData=reinterpret_cast<const BYTE*>(slot.pcm.data());
    buffer.pContext=&slot;
    return SUCCEEDED(source_->SubmitSourceBuffer(&buffer));
  }
  std::array<Slot,3> slots_{};
  IXAudio2SourceVoice* source_=nullptr;
  uint16_t channels_=0;
  std::atomic<bool> disabled_{false},finished_{false};
};
struct NativeXAudio2Mixer::State {
  struct Voice {
    IXAudio2SourceVoice* source=nullptr;
    VoiceId id=0;
    PendingVoiceClock clock;
    std::vector<int16_t> samples;
    std::unique_ptr<NativeLiveDspVoice> live_dsp;
    unsigned bus=0;
    uint16_t channels=0;
    float gain=1.f,base_ratio=1.f,automation_gain=1.f,automation_ratio=1.f,max_ratio=4.f;
    std::vector<FevVoiceBlock> automation;
    std::optional<SpatialVoiceState> spatial;
    std::optional<float> pan,spatial_level,reverb_send;
    NativeRoomRoutes room_routes;
    NativeRoomMatrixProgress<std::array<float,128>> room_matrix_progress;
    std::array<float,128> flat_matrix{};
    uint32_t output_channels=0,sample_rate=0;
    bool looping=false;
    uint32_t first_frame=0;
    FevPlaybackClock automation_clock;
    bool moving_seek=false;
    size_t applied_block=0;
    ~Voice() noexcept {
      if(live_dsp)live_dsp->Disable();
      if(source) {
        source->Stop(0);
        source->FlushSourceBuffers();
        source->DestroyVoice();
      }
    }
  };
  IXAudio2* engine=nullptr;
  IXAudio2MasteringVoice* master=nullptr;
  IXAudio2SubmixVoice* reverb=nullptr;
  std::optional<OriginalFmodReverbRoom> reverb_room;
  struct RoomBus {uint32_t owner=0;IXAudio2SubmixVoice* voice=nullptr;OriginalFmodReverbRoom room{};uint64_t last_used=0;};
  std::array<RoomBus,32> room_buses{};
  CO_MTA_USAGE_COOKIE mta{};
  bool mta_owned=false;
  X3DAUDIO_HANDLE spatial_handle{};
  uint32_t speaker_mask=0;
  bool spatial_ready=false;
  std::vector<std::unique_ptr<Voice>> voices;
  std::array<float,3> bus_volumes{1.f,1.f,1.f};
  bool muted=false;
  NativeWaveCache wave_cache;
  const hulk::eor::Index* wave_index=nullptr;
  std::filesystem::path wave_project, wave_archive;
  struct WaveSource {
    hulk::eor::Index index;
    std::filesystem::path project,wave;
  };
  using WaveKey=NativeWaveCache::Key;
  using Wave=NativeWaveCache::Wave;
  std::shared_ptr<const WaveSource> wave_owner;
  NativeWaveDecodeJob<WaveSource,WaveKey,Wave> wave_job;
  NativeWaveHandoff prepared_wave;
  static Wave DecodeWave(const hulk::eor::Index& index,
      const std::filesystem::path& project,const std::filesystem::path& wave,
      uint32_t hash,size_t offset) {
    const auto sample=fmod::ReadProjectWaveform(index,project,wave,hash,offset);
    if(!sample)return {};
    const Fsb3Sample source{sample->name,sample->frames,sample->mode,sample->rate,
        sample->channels,sample->payload};
    auto pcm=DecodeOriginalFsb3Sample(source);
    if(!pcm || !ValidPcm16(*pcm,source.rate,source.channels))return {};
    return std::make_shared<const NativeDecodedWave>(NativeDecodedWave{
        source.frames,source.rate,source.channels,std::move(*pcm)});
  }
  bool PrepareWave(WaveKey key) {
    std::lock_guard lock(mutex);
    if(!wave_owner)return false;
    if(prepared_wave.Ready(key))return true;
    if(auto result=wave_job.Poll();result && result->owner==wave_owner) {
      auto ready=wave_cache.Get(result->key,[&]{return result->wave;});
      // A different cue may be polled first. Keep even an oversized or
      // failed completion for its own admission, instead of losing it.
      prepared_wave.Store(result->key,std::move(ready));
      if(prepared_wave.Ready(key))return true;
    }
    if(wave_cache.Get(key,[]()->Wave{return {};}))return true;
    (void)wave_job.Request(wave_owner,key,[](const WaveSource& owner,WaveKey k){
      return DecodeWave(owner.index,owner.project,owner.wave,k.first,k.second);
    });
    return false;
  }
  Wave ReadWave(const hulk::eor::Index& index,
      const std::filesystem::path& project,const std::filesystem::path& wave,
      uint32_t hash,size_t offset) {
    std::lock_guard lock(mutex);
    const bool cached=wave_index==&index && wave_project==project && wave_archive==wave;
    const WaveKey key{hash,offset};
    if(cached)if(auto ready=prepared_wave.Take(key))return std::move(*ready);
    const auto decode=[&](){return DecodeWave(index,project,wave,hash,offset);};
    // Explicit standalone API remains synchronous. Live FMOD admission
    // always calls PrepareProjectWaveform before invoking this route.
    return cached?wave_cache.Get(key,decode):decode();
  }
  VoiceId last_voice_id=0;
  // FMOD event callbacks can originate from different host worker threads.
  // Protect live voice and bus state; recursive lock permits PlayPcm16()
  // to prune completed voices through Update() without a second unsafe path.
  mutable std::recursive_mutex mutex;
  ~State() noexcept {
    voices.clear();
    ClearRoomBuses();
    if(reverb)reverb->DestroyVoice();
    if(master)master->DestroyVoice();
    if(engine)engine->Release();
    // Keep the process MTA alive through the last XAudio2 resource release.
    // The cookie can be released on a different normal shutdown thread.
    if(mta_owned)CoDecrementMTAUsage(mta);
  }
  static bool ConfigureRoom(IXAudio2SubmixVoice* target,const OriginalFmodReverbRoom& room) noexcept {
    if(!target||!ValidOriginalFmodReverbRoom(room))return false;
    XAUDIO2FX_REVERB_I3DL2_PARAMETERS preset{100.f,room.room,room.room_hf,room.rolloff,
        room.decay,room.decay_hf,room.reflections,room.reflections_delay,room.reverb,
        room.reverb_delay,room.diffusion,room.density,room.hf_reference};
    XAUDIO2FX_REVERB_PARAMETERS params{};
    ReverbConvertI3DL2ToNative(&preset,&params);
    return SUCCEEDED(target->SetEffectParameters(0,&params,sizeof(params)));
  }
  void ClearRoomBuses() noexcept {
    // Caller has already destroyed every source voice.
    for(auto& bus:room_buses){if(bus.voice)bus.voice->DestroyVoice();bus={};}
  }
  void TouchRoomBuses(const Voice& voice) noexcept {
    if(!voice.room_routes.count)return;
    const auto now=GetTickCount64();
    for(size_t i=0;i<voice.room_routes.count;++i)
      for(auto& bus:room_buses)
        if(bus.voice&&bus.owner==voice.room_routes.routes[i].owner)bus.last_used=now;
  }
  bool RoomReferenced(uint32_t owner) const noexcept {
    for(const auto& voice:voices)
      for(size_t i=0;i<voice->room_routes.count;++i)if(voice->room_routes.routes[i].owner==owner)return true;
    return false;
  }
  IXAudio2SubmixVoice* EnsureRoomBus(uint32_t owner,const OriginalFmodReverbRoom& room) noexcept {
    if(!owner||!ValidOriginalFmodReverbRoom(room))return nullptr;
    const auto now=GetTickCount64();
    RoomBus* available=nullptr;
    for(auto& bus:room_buses){
      if(bus.owner==owner&&bus.voice){
        if(!(bus.room==room)&&!ConfigureRoom(bus.voice,room))return nullptr;
        bus.room=room;bus.last_used=now;return bus.voice;
      }
      if(!bus.voice&&!available)available=&bus;
    }
    // Keep a disconnected room alive for its tail. Never evict a room
    // referenced by a current source, including paused/delayed voices.
    if(!available)for(auto& bus:room_buses)
      if(now-bus.last_used>=25000u&&!RoomReferenced(bus.owner)){available=&bus;break;}
    if(!available)return nullptr;
    XAUDIO2_VOICE_DETAILS details{};master->GetVoiceDetails(&details);
    if(details.InputSampleRate<20000u||details.InputSampleRate>48000u)return nullptr;
    IUnknown* apo=nullptr;
    if(FAILED(XAudio2CreateReverb(&apo))||!apo)return nullptr;
    XAUDIO2_EFFECT_DESCRIPTOR effect{apo,TRUE,1};
    XAUDIO2_EFFECT_CHAIN chain{1,&effect};
    IXAudio2SubmixVoice* target=nullptr;
    const auto hr=engine->CreateSubmixVoice(&target,1,details.InputSampleRate,0,0,nullptr,&chain);
    apo->Release();
    if(FAILED(hr)||!target)return nullptr;
    if(!ConfigureRoom(target,room)||FAILED(target->SetVolume(muted?0.f:1.f))){
      target->DestroyVoice();return nullptr;
    }
    if(available->voice)available->voice->DestroyVoice();
    *available={owner,target,room,now};
    return target;
  }
  bool ApplyRoomRoutes(Voice& voice,const NativeRoomRoutes& wanted) noexcept {
    if(!voice.source||voice.reverb_send||!wanted.Valid(ValidOriginalFmodReverbRoom)||
       !voice.output_channels||voice.output_channels>64)return false;
    std::array<XAUDIO2_SEND_DESCRIPTOR,9> routes{};
    routes[0]={0,master};
    for(size_t i=0;i<wanted.count;++i){
      const auto& route=wanted.routes[i];
      auto* target=EnsureRoomBus(route.owner,route.room);
      if(!target)return false;
      routes[i+1]={0,target};
    }
    return ApplyNativeRoomRouteMatrices(voice.room_routes,wanted,voice.room_matrix_progress,
        [&]{
          std::array<float,128> dry{};
          voice.source->GetOutputMatrix(master,voice.channels,voice.output_channels,dry.data());
          return dry;
        },
        [&]{
          // Keep the disconnected room's tail alive even for paused voices.
          TouchRoomBuses(voice);
          XAUDIO2_VOICE_SENDS sends{static_cast<UINT32>(wanted.count+1),routes.data()};
          return SUCCEEDED(voice.source->SetOutputVoices(&sends));
        },
        [&](const std::array<float,128>& dry){
          return SUCCEEDED(voice.source->SetOutputMatrix(master,voice.channels,voice.output_channels,dry.data()));
        },
        [&](size_t i,float gain){
          const auto matrix=NativeWetMatrix(voice.channels,gain);
          return matrix && SUCCEEDED(voice.source->SetOutputMatrix(routes[i+1].pOutputVoice,voice.channels,1,matrix->data()));
        });
  }
  bool ApplyReverbRoom(const OriginalFmodReverbRoom& room) noexcept {
    if(!ValidOriginalFmodReverbRoom(room))return false;
    if(!reverb){reverb_room=room;return true;}
    XAUDIO2FX_REVERB_I3DL2_PARAMETERS preset{100.f,room.room,room.room_hf,room.rolloff,
        room.decay,room.decay_hf,room.reflections,room.reflections_delay,room.reverb,
        room.reverb_delay,room.diffusion,room.density,room.hf_reference};
    XAUDIO2FX_REVERB_PARAMETERS params{};
    ReverbConvertI3DL2ToNative(&preset,&params);
    if(FAILED(reverb->SetEffectParameters(0,&params,sizeof(params))))return false;
    reverb_room=room;return true;
  }
  bool EnsureReverb() noexcept {
    if(reverb)return true;
    XAUDIO2_VOICE_DETAILS details{};master->GetVoiceDetails(&details);
    // The native APO supports the normal Windows device rate range.
    if(details.InputSampleRate<20000u||details.InputSampleRate>48000u)return false;
    IUnknown* apo=nullptr;
    if(FAILED(XAudio2CreateReverb(&apo))||!apo)return false;
    XAUDIO2_EFFECT_DESCRIPTOR effect{apo,TRUE,1};
    XAUDIO2_EFFECT_CHAIN chain{1,&effect};
    const auto hr=engine->CreateSubmixVoice(&reverb,1,details.InputSampleRate,0,0,nullptr,&chain);
    apo->Release();
    if(FAILED(hr)||!reverb){reverb=nullptr;return false;}
    // Use the most recent validated room or the explicit generic fallback.
    if(!ApplyReverbRoom(reverb_room.value_or(OriginalFmodReverbRoom{}))||
       FAILED(reverb->SetVolume(muted?0.f:1.f))){
      reverb->DestroyVoice();reverb=nullptr;return false;
    }
    return true;
  }
  bool ApplyReverbSend(Voice& voice,float gain) noexcept {
    if(!voice.reverb_send||!reverb||!voice.source)return false;
    const auto matrix=NativeWetMatrix(voice.channels,gain);
    if(!matrix||FAILED(voice.source->SetOutputMatrix(reverb,voice.channels,1,matrix->data())))return false;
    voice.reverb_send=gain;return true;
  }
  bool CreateSource(Voice& voice,const WAVEFORMATEX& wave) noexcept {
    if(voice.reverb_send&&!EnsureReverb())return false;
    XAUDIO2_SEND_DESCRIPTOR routes[2]={{0,master},{0,reverb}};
    XAUDIO2_VOICE_SENDS sends{2,routes};
    if(FAILED(engine->CreateSourceVoice(&voice.source,&wave,XAUDIO2_VOICE_USEFILTER,
        voice.max_ratio,voice.live_dsp.get(),voice.reverb_send?&sends:nullptr))||!voice.source)return false;
    if(voice.reverb_send)return ApplyReverbSend(voice,*voice.reverb_send);
    if(voice.room_routes.count){
      const auto wanted=voice.room_routes;
      voice.room_routes={};
      XAUDIO2_VOICE_DETAILS details{};master->GetVoiceDetails(&details);
      voice.output_channels=details.InputChannels;
      if(!ApplyRoomRoutes(voice,wanted))return false;
    }
    return true;
  }
  static std::optional<float> EffectivePitch(const Voice& voice,float base,float automation,
      std::optional<float> level) noexcept {
    return ComposeSpatialPitch(base,automation,voice.spatial?voice.spatial->doppler_factor:1.f,
        voice.spatial?(voice.spatial->doppler_from_source?1.f:level.value_or(1.f)):0.f,voice.max_ratio);
  }
  bool UpdateMatrix(Voice& voice,std::optional<float> pan,std::optional<float> level,
      std::optional<float> automation_override={}) noexcept {
    if(!voice.source||!voice.output_channels||voice.output_channels>64u)return false;
    auto flat=voice.flat_matrix;
    const auto count=size_t(voice.channels)*voice.output_channels;
    if(pan && !RouteFevPanToHostSpeakers(*pan,voice.channels,
        voice.output_channels,speaker_mask,std::span<float>(flat).first(count)))return false;
    auto matrix=flat;
    if(voice.spatial){
      if(!spatial_ready||!ValidSpatialState(*voice.spatial))return false;
      const auto& s=*voice.spatial;
      const auto vector=[](SpatialVector v){return X3DAUDIO_VECTOR{v.x,v.y,v.z};};
      X3DAUDIO_LISTENER listener{};
      listener.Position=vector(s.listener.position);listener.OrientFront=vector(s.listener.front);
      listener.OrientTop=vector(s.listener.up);
      X3DAUDIO_EMITTER emitter{};
      emitter.Position=vector(s.emitter.position);emitter.OrientFront=vector(s.emitter.front);
      emitter.OrientTop=vector(s.emitter.up);emitter.ChannelCount=voice.channels;
      emitter.CurveDistanceScaler=s.distance_scale;emitter.ChannelRadius=s.channel_radius;
      float azimuths[2]={1.5f*X3DAUDIO_PI,.5f*X3DAUDIO_PI};
      if(voice.channels==2u)emitter.pChannelAzimuths=azimuths;
      // The FMOD shadow already calculated its distance gain. Use a flat
      // X3DAudio curve for direction, then apply that gain only to the 3D leg.
      X3DAUDIO_DISTANCE_CURVE_POINT unity_points[2]={{0.f,1.f},{1.f,1.f}};
      X3DAUDIO_DISTANCE_CURVE unity_curve{unity_points,2};
      if(s.distance_gain>=0.f)emitter.pVolumeCurve=&unity_curve;
      std::array<float,128> spatial{};
      X3DAUDIO_DSP_SETTINGS settings{};
      settings.SrcChannelCount=voice.channels;settings.DstChannelCount=voice.output_channels;
      settings.pMatrixCoefficients=spatial.data();
      X3DAudioCalculate(spatial_handle,&listener,&emitter,X3DAUDIO_CALCULATE_MATRIX,&settings);
      if(s.distance_gain>=0.f)for(size_t i=0;i<count;++i)spatial[i]*=s.distance_gain;
      if(!BlendSpatialMatrix(std::span<const float>(flat).first(count),
          std::span<const float>(spatial).first(count),level.value_or(1.f),
          std::span<float>(matrix).first(count)))return false;
    }else if(level)return false;
    const auto ratio=EffectivePitch(voice,voice.base_ratio,automation_override.value_or(voice.automation_ratio),level);
    if(!ratio)return false;
    float previous_ratio=1.f;voice.source->GetFrequencyRatio(&previous_ratio);
    if(FAILED(voice.source->SetFrequencyRatio(*ratio)))return false;
    if(FAILED(voice.source->SetOutputMatrix(master,voice.channels,voice.output_channels,matrix.data(),XAUDIO2_COMMIT_NOW))){
      (void)voice.source->SetFrequencyRatio(previous_ratio);return false;
    }
    // This successfully applied spatial mix supersedes any dry matrix
    // saved before a failed room topology change. Wet retries remain dirty.
    voice.room_matrix_progress.pending_dry.reset();
    voice.pan=pan;voice.spatial_level=level;return true;
  }
  bool UpdatePan(Voice& voice,float pan) noexcept {
    return UpdateMatrix(voice,pan,voice.spatial_level);
  }
  bool ApplyFevBlock(Voice& voice,size_t index) noexcept {
    const auto& controls=voice.automation[index].controls;
    if(controls.pan||controls.pan3d_level||voice.spatial){
      if(!UpdateMatrix(voice,controls.pan?controls.pan:voice.pan,controls.pan3d_level,controls.ratio))return false;
    }else{
      const auto ratio=EffectivePitch(voice,voice.base_ratio,controls.ratio,voice.spatial_level);
      if(!ratio||FAILED(voice.source->SetFrequencyRatio(*ratio)))return false;
    }
    voice.automation_gain=controls.gain;
    voice.automation_ratio=controls.ratio;
    if(!UpdateVolume(voice))return false;
    voice.applied_block=index;
    return true;
  }
  bool UpdateVolume(Voice& voice) noexcept {
    return voice.source && SUCCEEDED(voice.source->SetVolume(muted?0.f:
          voice.gain*voice.automation_gain*bus_volumes[voice.bus],XAUDIO2_COMMIT_NOW));
  }
};
NativeXAudio2Mixer::NativeXAudio2Mixer() {
  const auto hr=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
  if(FAILED(hr) && hr!=RPC_E_CHANGED_MODE)return;
  // A thread's COM reference must be balanced on that same thread.
  // Hold a separate process MTA cookie across the mixer lifetime, as
  // with the existing Windows PCM output. This also handles STA callers.
  struct ScopedThreadCom {
    bool owned;
    ~ScopedThreadCom() noexcept {if(owned)CoUninitialize();}
  } thread_com{SUCCEEDED(hr)};
  auto next=std::make_unique<State>();
  if(FAILED(CoIncrementMTAUsage(&next->mta)))return;
  next->mta_owned=true;
  if(FAILED(XAudio2Create(&next->engine,0,XAUDIO2_DEFAULT_PROCESSOR)) ||
     !next->engine ||
     FAILED(next->engine->CreateMasteringVoice(&next->master)) ||
     !next->master)
    return;
  DWORD channel_mask=0;
  if(SUCCEEDED(next->master->GetChannelMask(&channel_mask))&&channel_mask) {
    next->speaker_mask=static_cast<uint32_t>(channel_mask);
    next->spatial_ready=SUCCEEDED(X3DAudioInitialize(channel_mask,X3DAUDIO_SPEED_OF_SOUND,next->spatial_handle));
  }
  state_=std::move(next);
}
NativeXAudio2Mixer::~NativeXAudio2Mixer() noexcept =default;
bool NativeXAudio2Mixer::Ready() const noexcept {
  return state_ && state_->engine && state_->master;
}
void NativeXAudio2Mixer::Update() noexcept {
  if(!Ready())return;
  std::lock_guard lock(state_->mutex);
  auto& v=state_->voices;
  // Refresh room references before pruning completed source voices.
  for(const auto& voice:v)if(voice)state_->TouchRoomBuses(*voice);
  v.erase(std::remove_if(v.begin(),v.end(),[](const auto& voice) {
    if(!voice || !voice->source)return true;
    if(voice->live_dsp)return voice->live_dsp->Finished();
    XAUDIO2_VOICE_STATE status{};
    voice->source->GetState(&status,XAUDIO2_VOICE_NOSAMPLESPLAYED);
    return status.BuffersQueued==0;
  }),v.end());
}
bool NativeXAudio2Mixer::PlayPcm16(Bus bus,std::span<const int16_t> samples,
    uint32_t sample_rate,uint16_t channels,float gain,VoiceId* started,VoiceOptions options) {
  if(started)*started=0;
  const auto bus_id=BusIndex(bus);
  if(!Ready() || bus_id>=3u || !ValidGain(gain) ||
     !ValidPcm16(samples,sample_rate,channels) ||
     !ValidVoiceOptions(options,static_cast<uint32_t>(samples.size()/channels)) ||
     !ValidStaticDsp(options.static_dsp,sample_rate))return false;
  std::lock_guard lock(state_->mutex);
  Update();
  // Bound simultaneous live voices and copy only the source PCM retained by
  // its XAudio2 voice. Caller may release decoded FMOD bank memory at once.
  if(state_->voices.size()>=kMaxNativeAudioVoices || state_->last_voice_id==UINT64_MAX)return false;
  // One bounded original PCM sample can be long-form dialogue or music.
  // Cap TOTAL live voice memory as well; dozens of large simultaneous
  // events must not exhaust RAM or make the game's 3D world stutter.
  constexpr size_t kMaxLiveVoiceSamples=48u<<20; // 96 MiB PCM16
  size_t retained=0;
  for(const auto& active:state_->voices)
    retained+=active->samples.size();
  if(retained>kMaxLiveVoiceSamples ||
     samples.size()>kMaxLiveVoiceSamples-retained)return false;
  std::unique_ptr<State::Voice> voice;
  try {
    // No allocation may fail after playback has started. Keep source
    // sample ownership and the voice registry ready before touching XAudio2.
    if(state_->voices.capacity()<kMaxNativeAudioVoices)state_->voices.reserve(kMaxNativeAudioVoices);
    voice=std::make_unique<State::Voice>();
    voice->bus=bus_id;
    voice->channels=channels;
    voice->sample_rate=sample_rate;
    voice->looping=options.loop_count!=0;
    voice->spatial=options.spatial;
    voice->reverb_send=options.reverb_send;
    voice->room_routes=options.room_routes;
    voice->gain=gain;
    voice->base_ratio=options.frequency_ratio;
    voice->first_frame=options.start_frame;
    voice->moving_seek=HasMovingFevOffset(options.fev_voice_blocks);
    voice->automation_clock.origin=voice->moving_seek?0u:options.start_frame;
    if(!options.fev_voice_blocks.empty())
      voice->automation.assign(options.fev_voice_blocks.begin(),options.fev_voice_blocks.end());
    voice->clock={options.delay_ms,options.delay_ms!=0,options.start_paused};
    voice->samples.assign(samples.begin(),samples.end());
    if(options.static_dsp.count && !ApplyStaticDsp(voice->samples,sample_rate,channels,options.static_dsp))return false;
    if(options.live_fev_dsp){
      voice->live_dsp=std::make_unique<NativeLiveDspVoice>();
      if(!voice->live_dsp->stream.Initialize(voice->samples,sample_rate,channels,options.start_frame,
          options.dsp_blocks.front().chain))return false;
    }else if(!options.dsp_blocks.empty() &&
       !ApplyScheduledDsp(voice->samples,sample_rate,channels,options.dsp_blocks))return false;
  } catch (...) {return false;}
  WAVEFORMATEX wave{};
  wave.wFormatTag=WAVE_FORMAT_PCM;
  wave.nChannels=channels;
  wave.nSamplesPerSec=sample_rate;
  wave.wBitsPerSample=16;
  wave.nBlockAlign=static_cast<WORD>(channels*sizeof(int16_t));
  wave.nAvgBytesPerSec=wave.nSamplesPerSec*wave.nBlockAlign;
  const auto required=RequiredFevVoiceRatio(options.fev_voice_blocks,options.frequency_ratio);
  if(!required)return false;
  voice->max_ratio=(options.reserve_live_pitch||options.spatial)?kMaxFevVoiceRatio:*required;
  if(!state_->CreateSource(*voice,wave))return false;
  XAUDIO2_VOICE_DETAILS details{};state_->master->GetVoiceDetails(&details);
  voice->output_channels=details.InputChannels;
  if(!voice->output_channels||voice->output_channels>64u)return false;
  voice->source->GetOutputMatrix(state_->master,channels,voice->output_channels,voice->flat_matrix.data());
  XAUDIO2_BUFFER buffer{};
  buffer.Flags=XAUDIO2_END_OF_STREAM;
  buffer.AudioBytes=static_cast<UINT32>(voice->samples.size()*sizeof(int16_t));
  buffer.pAudioData=reinterpret_cast<const BYTE*>(voice->samples.data());
  buffer.PlayBegin=options.start_frame;
  buffer.LoopBegin=options.loop_begin;buffer.LoopLength=options.loop_length;
  buffer.LoopCount=options.loop_count;
  const auto filter=NativeFilter(options.filter,options.filter_frequency,options.filter_one_over_q);
  if(FAILED(voice->source->SetFilterParameters(&filter)) ||
     FAILED(voice->source->SetFrequencyRatio(options.frequency_ratio)))return false;
  if(voice->live_dsp){if(!voice->live_dsp->Prime(voice->source,channels))return false;}
  else if(FAILED(voice->source->SubmitSourceBuffer(&buffer)))return false;
  if(!state_->UpdateVolume(*voice))return false;
  if((options.stereo_pan||options.spatial)&&!state_->UpdateMatrix(*voice,options.stereo_pan,options.spatial_level))return false;
  if(!voice->automation.empty()&&!state_->ApplyFevBlock(*voice,FevVoiceBlockAt(voice->automation,voice->automation_clock.Frame())))return false;
  if(!voice->clock.pending && !voice->clock.paused && FAILED(voice->source->Start(0)))return false;
  // Publish an ID only after a real XAudio2 buffer has been accepted.
  voice->id=++state_->last_voice_id;
  const auto id=voice->id;
  state_->voices.push_back(std::move(voice));
  if(started)*started=id;
  return true;
}
bool NativeXAudio2Mixer::PlayFsb4Pcm16(Bus bus,
    std::span<const std::byte> bank,uint32_t sample_index,float gain) {
  if(!Ready())return false;
  const auto decoded=DecodeFsb4Pcm16(bank,sample_index);
  return decoded && PlayPcm16(bus,decoded->pcm,
      decoded->sample_rate,decoded->channels,gain);
}
bool NativeXAudio2Mixer::PlayIndexedWaveBankPcm16(Bus bus,
    const hulk::eor::Index& index,
    const std::filesystem::path& wavebanks_arc,
    uint32_t resource_hash,uint32_t sample_index,float gain) {
  if(!Ready() || !resource_hash)return false;
  // Accept a real Xbox USA (big-endian index) OR official PC 2008
  // (little-endian index) WaveBanks archive. Shared resource hashes are
  // names, not permission to mix indices and different platform ARC
  // payloads. The original ARC's little-endian byte-count header must
  // agree exactly with the selected index's highest WaveBanks ending.
  // This provides the native PC audio-data branch without touching the
  // running Xbox world, XEX shader set, or 32-bit FMOD binaries.
  const auto group=index.groups().find("WaveBanks");
  if(group==index.groups().end() || group->second.empty())return false;
  const auto record=index.FindHash("WaveBanks",resource_hash);
  if(!record || !record->size || record->reserved ||
     record->size>(64u<<20))return false;
  uint64_t end=0;
  for(const auto& entry:group->second) {
    if(entry.reserved || entry.offset<4u || !entry.size)return false;
    // Windows SDK headers may define a function-like max macro.
    end=(std::max)(end,uint64_t(entry.offset)+entry.size);
  }
  if(end<4 || end>UINT32_MAX)return false;
  try {
    const auto file_size=std::filesystem::file_size(wavebanks_arc);
    if(file_size<end)return false;
    std::ifstream archive(wavebanks_arc,std::ios::binary);
    std::array<uint8_t,4> header{};
    if(!archive.read(reinterpret_cast<char*>(header.data()),header.size()))
      return false;
    const auto declared=uint32_t(header[0])|
        uint32_t(header[1])<<8u|uint32_t(header[2])<<16u|
        uint32_t(header[3])<<24u;
    if(declared!=end)return false;
    const auto data=hulk::eor::ReadResource(
        wavebanks_arc,*record,64u<<20);
    if(const auto bank=InspectOriginalWaveBank(data,resource_hash,index.byte_order()==ByteOrder::Big)) {
      if(sample_index>=bank->samples.size())return false;
      const auto& sample=bank->samples[sample_index];
      const auto pcm=DecodeOriginalFsb3Sample(sample);
      return pcm && PlayPcm16(bus,*pcm,sample.rate,sample.channels,gain);
    }
    return PlayFsb4Pcm16(bus,data,sample_index,gain);
  } catch (...) {
    return false;
  }
}
bool NativeXAudio2Mixer::PlayProjectWaveSample(Bus bus,const hulk::eor::Index& index,
    const std::filesystem::path& project_archive,const std::filesystem::path& wave_archive,
    uint32_t project_hash,uint32_t bank_ordinal,uint32_t sample_ordinal,float gain,
    VoiceId* started) {
  if(started)*started=0;
  if(!Ready()||!ValidGain(gain))return false;
  try {
    const auto sample=fmod::ReadProjectWaveSample(index,project_archive,wave_archive,
        project_hash,bank_ordinal,sample_ordinal);
    if(!sample)return false;
    const Fsb3Sample source{sample->name,sample->frames,sample->mode,sample->rate,
        sample->channels,sample->payload};
    const auto pcm=DecodeOriginalFsb3Sample(source);
    return pcm && PlayPcm16(bus,*pcm,source.rate,source.channels,gain,started);
  } catch (...) {return false;}
}
void NativeXAudio2Mixer::BindProjectWaveCache(const hulk::eor::Index& index,
    const std::filesystem::path& project,const std::filesystem::path& wave) noexcept {
  if(!Ready())return;
  try {
    std::lock_guard lock(state_->mutex);
    // Bind only to a new, verified immutable archive generation. Clear
    // before publishing the new borrowed owner, even if paths match.
    state_->wave_cache.Clear();
    state_->prepared_wave.Clear();state_->wave_owner.reset();
    state_->wave_index=nullptr;
    state_->wave_project=project;state_->wave_archive=wave;
    state_->wave_owner=std::make_shared<const State::WaveSource>(State::WaveSource{index,project,wave});
    state_->wave_index=&index;
  } catch (...) {
    // Allocation failure leaves the optional cache disabled. Direct
    // decoding remains available; never unwind an original audio hook.
  }
}
bool NativeXAudio2Mixer::PrepareProjectWaveform(uint32_t hash,size_t offset) noexcept {
  if(!Ready())return false;
  try {return state_->PrepareWave({hash,offset});}
  catch (...) {return false;}
}
bool NativeXAudio2Mixer::PlayProjectWaveform(Bus bus,const hulk::eor::Index& index,
    const std::filesystem::path& project_archive,const std::filesystem::path& wave_archive,
    uint32_t project_hash,size_t fev_offset,float gain,VoiceId* started,VoiceOptions options) {
  if(started)*started=0;
  if(!Ready()||!ValidGain(gain))return false;
  try {
    const auto sample=state_->ReadWave(index,project_archive,wave_archive,project_hash,fev_offset);
    return sample && PlayPcm16(bus,sample->pcm,sample->rate,sample->channels,gain,started,options);
  } catch (...) {return false;}
}
bool NativeXAudio2Mixer::PlayEventVariant(Bus bus,const hulk::eor::Index& index,
    const std::filesystem::path& project_archive,const std::filesystem::path& wave_archive,
    uint32_t project_hash,std::string_view group,std::string_view event_name,
    uint32_t layer,uint32_t instance,uint32_t variant,float gain,VoiceId* started,VoiceOptions options) {
  if(started)*started=0;
  if(!Ready() || !ValidGain(gain))return false;
  try {
    const auto offset=fmod::ResolveEventWaveform(index,project_archive,project_hash,
        group,event_name,layer,instance,variant);
    return offset && PlayProjectWaveform(bus,index,project_archive,wave_archive,
        project_hash,*offset,gain,started,options);
  } catch (...) {return false;}
}
bool NativeXAudio2Mixer::PlayEventVariantWithFevDsp(Bus bus,const hulk::eor::Index& index,
    const std::filesystem::path& project_archive,const std::filesystem::path& wave_archive,
    uint32_t project_hash,std::string_view group,std::string_view event_name,
    uint32_t layer,uint32_t instance,uint32_t variant,
    std::span<const FevDspBinding> bindings,std::span<const FevParameterSnapshot> snapshots,
    float gain,VoiceId* started,VoiceOptions options) {
  if(started)*started=0;
  if(!Ready()||!ValidGain(gain)||options.loop_count||options.static_dsp.count||
     !options.dsp_blocks.empty()||!options.fev_voice_blocks.empty())return false;
  try {
    const auto offset=fmod::ResolveEventWaveform(index,project_archive,project_hash,
        group,event_name,layer,instance,variant);
    if(!offset)return false;
    const auto sample=state_->ReadWave(index,project_archive,wave_archive,project_hash,*offset);
    if(!sample)return false;
    const auto blocks=fmod::ResolveEventNamedDsp(index,project_archive,project_hash,
        group,event_name,layer,bindings,snapshots,sample->rate);
    if(!blocks)return false;
    std::optional<std::vector<FevVoiceBlock>> schedule;
    if(bindings.empty()){
      schedule=fmod::ResolveEventVoiceSchedule(index,project_archive,project_hash,group,event_name,layer,snapshots,options.spatial.has_value(),true);
      if(!schedule||schedule->empty())return false;
      const auto& controls=schedule->front().controls;
      if(controls.offset_ms)options.start_frame=FevOffsetFrame(*controls.offset_ms,sample->frames,sample->rate);
      options.fev_voice_blocks=*schedule;
    }
    options.dsp_blocks=*blocks;
    const auto& pcm=sample->pcm;
    if(options.live_fev_dsp&&(!schedule||schedule->size()!=1||blocks->size()!=1))return false;
    // The predeclared offset trajectory and DSP must share event time.
    // Bake only source selection, then run DSP on the continuous playback
    // sequence, rather than jumping through previously filtered PCM.
    if(schedule&&HasMovingFevOffset(*schedule)&&
       std::any_of(blocks->begin(),blocks->end(),[](const auto& b){return b.chain.count!=0;})){
      const auto rendered=RenderFevSeekPcm(pcm,sample->rate,sample->channels,*schedule,kMaxNativePcmSamples);
      if(!rendered)return false;
      const size_t frames=rendered->size()/sample->channels;
      const auto voice_end=std::lower_bound(schedule->begin(),schedule->end(),frames,
          [](const FevVoiceBlock& b,size_t f){return b.first_frame<f;});
      schedule->erase(voice_end,schedule->end());
      for(auto& b:*schedule)b.controls.offset_ms.reset();
      const auto dsp_end=std::lower_bound(blocks->begin(),blocks->end(),frames,
          [](const DspParameterBlock& b,size_t f){return b.first_frame<f;});
      options.start_frame=0;
      options.fev_voice_blocks=*schedule;
      options.dsp_blocks=std::span<const DspParameterBlock>(*blocks).first(
          static_cast<size_t>(dsp_end-blocks->begin()));
      return PlayPcm16(bus,*rendered,sample->rate,sample->channels,gain,started,options);
    }
    return PlayPcm16(bus,pcm,sample->rate,sample->channels,gain,started,options);
  } catch (...) {return false;}
}
bool NativeXAudio2Mixer::PlayBoundLiveCueWithFevDsp(Bus bus,
    const hulk::eor::Index& index,const std::filesystem::path& project_archive,
    const std::filesystem::path& wave_archive,uint32_t project_hash,
    const FevEventTable& table,const LiveFevBinding& binding,const LiveFmodCue& cue,
    VoiceId* started,VoiceOptions options) {
  if(started)*started=0;
  if(!Ready()||!options.live_fev_dsp||options.loop_count||options.static_dsp.count||
     !options.dsp_blocks.empty()||!options.fev_voice_blocks.empty())return false;
  try {
    // The bridge supplies the binding from the current verified source
    // catalog and observed event snapshot. Recheck the selected waveform;
    // ReadWave still authenticates the archive and index on a cache miss.
    const auto offset=ResolveLiveFmodCue(table,binding,cue);
    if(!offset)return false;
    const auto sample=state_->ReadWave(index,project_archive,wave_archive,project_hash,*offset);
    if(!sample)return false;
    const auto& event=table.events[binding.event_index];
    const std::array<FevParameterSnapshot,1> snapshots{{{0,
        std::span<const float>(binding.physical_values)}}};
    const auto blocks=BuildFevNamedDspBlocks(event,cue.layer,{},snapshots,sample->rate);
    const auto schedule=BuildFevVoiceSchedule(event,cue.layer,snapshots,
        options.spatial.has_value(),true);
    if(!blocks||blocks->size()!=1||!schedule||schedule->size()!=1)return false;
    const auto& controls=schedule->front().controls;
    if(controls.offset_ms)
      options.start_frame=FevOffsetFrame(*controls.offset_ms,sample->frames,sample->rate);
    options.fev_voice_blocks=*schedule;
    options.dsp_blocks=*blocks;
    // Each voice retains its own PCM/DSP state and source cursor. No
    // project archive re-read or FEV reparse is needed for live controls.
    return PlayPcm16(bus,sample->pcm,sample->rate,sample->channels,1.f,started,options);
  } catch (...) {return false;}
}
std::optional<std::vector<VoiceId>> NativeXAudio2Mixer::PlayEventGroup(Bus bus,
    const hulk::eor::Index& index,const std::filesystem::path& project_archive,
    const std::filesystem::path& wave_archive,uint32_t project_hash,
    std::string_view group,std::string_view event_name,std::span<const EventCueRequest> cues) {
  if(!Ready())return {};
  std::lock_guard lock(state_->mutex);
  return AdmitEventVoiceGroup<EventCueRequest>(cues,[&](const EventCueRequest& cue) {
    auto options=cue.options;options.start_paused=true;
    VoiceId id=0;
    if(!PlayEventVariant(bus,index,project_archive,wave_archive,project_hash,
        group,event_name,cue.layer,cue.instance,cue.variant,cue.gain,&id,options))
      return VoiceId{0};
    return id;
  },[&](const EventCueRequest& cue,VoiceId id) {
    return cue.options.start_paused || PauseVoice(id,false);
  },[&](VoiceId id) noexcept {(void)StopVoice(id);});
}
size_t NativeXAudio2Mixer::StopEventVoices(std::span<const VoiceId> voices) noexcept {
  if(!Ready())return 0;
  std::lock_guard lock(state_->mutex);
  size_t done=0;
  for(auto id:voices)if(StopVoice(id))++done;
  return done;
}
size_t NativeXAudio2Mixer::PauseEventVoices(std::span<const VoiceId> voices,bool pause) noexcept {
  if(!Ready())return 0;
  std::lock_guard lock(state_->mutex);
  size_t done=0;
  for(auto id:voices)if(PauseVoice(id,pause))++done;
  return done;
}
bool NativeXAudio2Mixer::StopVoice(VoiceId id) noexcept {
  if(!Ready()||!id)return false;
  std::lock_guard lock(state_->mutex);
  const auto it=std::find_if(state_->voices.begin(),state_->voices.end(),
      [id](const auto& voice){return voice->id==id;});
  if(it==state_->voices.end())return false;
  state_->TouchRoomBuses(**it);
  state_->voices.erase(it);
  return true;
}
bool NativeXAudio2Mixer::PauseVoice(VoiceId id,bool pause) noexcept {
  if(!Ready()||!id)return false;
  std::lock_guard lock(state_->mutex);
  Update();
  for(auto& voice:state_->voices)if(voice->id==id) {
    if(voice->clock.paused==pause)return true;
    if(!voice->clock.pending) {
      const auto hr=pause?voice->source->Stop(0):voice->source->Start(0);
      if(FAILED(hr))return false;
    }
    voice->clock.paused=pause;
    return true;
  }
  return false;
}
bool NativeXAudio2Mixer::AdvanceScheduledVoices(uint32_t elapsed_ms) noexcept {
  if(!Ready())return false;
  std::lock_guard lock(state_->mutex);
  Update();
  bool ok=true;
  for(auto it=state_->voices.begin();it!=state_->voices.end();) {
    auto& v=**it;
    if(v.clock.Advance(elapsed_ms)) {
      if(FAILED(v.source->Start(0))) {it=state_->voices.erase(it);ok=false;continue;}
      v.clock.pending=false;
    }
    // Use the source cursor, not video FPS or wall time. A discontinuity
    // is not a valid original seek; fail rather than replay stale controls.
    if(!v.live_dsp&&!v.clock.pending&&!v.clock.paused&&!v.automation.empty()){
      XAUDIO2_VOICE_STATE status{};v.source->GetState(&status,0);
      if(!status.BuffersQueued){it=state_->voices.erase(it);continue;}
      if(!v.automation_clock.Observe(status.SamplesPlayed)){it=state_->voices.erase(it);ok=false;continue;}
      const auto block=FevVoiceBlockAt(v.automation,v.automation_clock.Frame());
      if(block!=v.applied_block){
        bool applied=false;
        const auto& target=v.automation[block].controls;
        if(v.moving_seek&&target.offset_ms!=v.automation[v.applied_block].controls.offset_ms&&target.offset_ms){
          const auto frame=FevOffsetFrame(*target.offset_ms,
              static_cast<uint32_t>(v.samples.size()/v.channels),v.sample_rate);
          // Native explicit absolute-offset policy; original FMOD elapsed-time
          // correction requires the verified guest event owner's clock.
          applied=ReplaceVoiceAt(v.id,frame,block);
        }else applied=state_->ApplyFevBlock(v,block);
        if(!applied){it=state_->voices.erase(it);ok=false;continue;}
      }
    }
    ++it;
  }
  return ok;
}
bool NativeXAudio2Mixer::SetVoiceFrequencyRatio(VoiceId id,float ratio) noexcept {
  if(!Ready()||!id||!ValidVoiceRatio(ratio))return false;
  std::lock_guard lock(state_->mutex);
  Update();
  for(auto& voice:state_->voices)if(voice->id==id){
    // XAudio2 clamps to the creation-time maximum. Validate the full
    // remaining schedule before changing the base, rather than silently
    // clipping future pitch values or terminating the voice mid-event.
    const auto required=RequiredFevVoiceRatio(voice->automation,ratio);
    if(!required||*required>voice->max_ratio)return false;
    const auto effective=State::EffectivePitch(*voice,ratio,voice->automation_ratio,voice->spatial_level);
    if(!effective||FAILED(voice->source->SetFrequencyRatio(*effective)))return false;
    voice->base_ratio=ratio;return true;
  }
  return false;
}
bool NativeXAudio2Mixer::SetVoiceLiveFevGainPitch(VoiceId id,float gain,float ratio) noexcept {
  if(!Ready()||!id||!ValidGain(gain)||!ValidVoiceRatio(ratio))return false;
  std::lock_guard lock(state_->mutex);
  Update();
  for(auto& voice:state_->voices)if(voice->id==id){
    if(voice->automation.size()!=1||voice->moving_seek)return false;
    const auto effective=State::EffectivePitch(*voice,voice->base_ratio,ratio,voice->spatial_level);
    if(!effective)return false;
    float previous=1.f;voice->source->GetFrequencyRatio(&previous);
    if(FAILED(voice->source->SetFrequencyRatio(*effective)))return false;
    const auto old_gain=voice->automation_gain;
    voice->automation_gain=gain;
    if(!state_->UpdateVolume(*voice)){
      voice->automation_gain=old_gain;(void)voice->source->SetFrequencyRatio(previous);return false;
    }
    voice->automation_ratio=ratio;
    voice->automation[0].controls.gain=gain;voice->automation[0].controls.ratio=ratio;
    return true;
  }
  return false;
}
bool NativeXAudio2Mixer::SetVoiceLiveFevDsp(VoiceId id,const FevEventEntry& event,uint32_t layer,
    std::span<const float> values,bool spatial_ready) noexcept {
  if(!Ready()||!id)return false;
  std::lock_guard lock(state_->mutex);
  Update();
  for(auto& voice:state_->voices)if(voice->id==id){
    if(!voice->live_dsp||voice->automation.size()!=1)return false;
    try {
      const auto controls=EvaluateFevLayerGainPitch(event,layer,values,spatial_ready);
      if(!controls||controls->unhandled||
          controls->values.offset_ms!=voice->automation[0].controls.offset_ms)return false;
      const std::array<FevParameterSnapshot,1> snapshot{{{0,values}}};
      const auto blocks=BuildFevNamedDspBlocks(event,layer,{},snapshot,voice->sample_rate);
      return blocks&&blocks->size()==1&&voice->live_dsp->stream.Publish(blocks->front().chain);
    }catch(...){return false;}
  }
  return false;
}
bool NativeXAudio2Mixer::SetVoicePan(VoiceId id,float pan) noexcept {
  if(!Ready()||!id)return false;
  std::lock_guard lock(state_->mutex);
  Update();
  for(auto& voice:state_->voices)if(voice->id==id)
    return state_->UpdatePan(*voice,pan);
  return false;
}
bool NativeXAudio2Mixer::SetVoiceSpatialState(VoiceId id,const SpatialVoiceState& spatial) noexcept {
  if(!Ready()||!id||!ValidSpatialState(spatial))return false;
  std::lock_guard lock(state_->mutex);
  Update();
  for(auto& voice:state_->voices)if(voice->id==id){
    const auto old=voice->spatial;
    voice->spatial=spatial;
    if(state_->UpdateMatrix(*voice,voice->pan,voice->spatial_level))return true;
    voice->spatial=old;return false;
  }
  return false;
}
bool NativeXAudio2Mixer::SetReverbRoom(const OriginalFmodReverbRoom& room) noexcept {
  if(!Ready()||!ValidOriginalFmodReverbRoom(room))return false;
  std::lock_guard lock(state_->mutex);
  if(state_->reverb_room&&*state_->reverb_room==room)return true;
  return state_->ApplyReverbRoom(room);
}
bool NativeXAudio2Mixer::SetVoiceRoomRoutes(VoiceId id,const NativeRoomRoutes& routes) noexcept {
  if(!Ready()||!id||!routes.Valid(ValidOriginalFmodReverbRoom))return false;
  std::lock_guard lock(state_->mutex);
  Update();
  for(auto& voice:state_->voices)if(voice->id==id)return state_->ApplyRoomRoutes(*voice,routes);
  return false;
}
bool NativeXAudio2Mixer::SetVoiceReverbSend(VoiceId id,float gain) noexcept {
  if(!Ready()||!id||!ValidGain(gain))return false;
  std::lock_guard lock(state_->mutex);
  Update();
  for(auto& voice:state_->voices)if(voice->id==id)
    return state_->ApplyReverbSend(*voice,gain);
  return false;
}
bool NativeXAudio2Mixer::SetVoiceSpatialMix(VoiceId id,std::optional<SpatialVoiceState> spatial,
    std::optional<float> pan,std::optional<float> level) noexcept {
  if(!Ready()||!id||(spatial&&!ValidSpatialState(*spatial))||
     (level&&(!spatial||!std::isfinite(*level)||*level<0.f||*level>1.f))||
     (pan&&(!std::isfinite(*pan)||*pan< -1.f||*pan>1.f)))return false;
  std::lock_guard lock(state_->mutex);
  Update();
  for(auto& voice:state_->voices)if(voice->id==id){
    const auto old=voice->spatial;
    voice->spatial=spatial;
    if(state_->UpdateMatrix(*voice,pan,level))return true;
    voice->spatial=old;return false;
  }
  return false;
}
bool NativeXAudio2Mixer::SeekVoiceFrame(VoiceId id,uint32_t frame) noexcept {
  if(!Ready()||!id)return false;
  std::lock_guard lock(state_->mutex);
  Update();
  return ReplaceVoiceAt(id,frame,std::nullopt);
}
bool NativeXAudio2Mixer::ReplaceVoiceAt(VoiceId id,uint32_t frame,std::optional<size_t> automation_block) noexcept {
  for(auto& entry:state_->voices)if(entry->id==id){
    auto& old=*entry;
    // Streaming DSP requires a separately defined history-reset seek policy.
    if(old.live_dsp)return false;
    auto plan=PlanFevVoiceSeek(old.automation,frame,
        static_cast<uint32_t>(old.samples.size()/old.channels),old.looping);
    if(!plan)return false;
    if(automation_block){
      if(!old.moving_seek||*automation_block>=old.automation.size())return false;
      plan->block=*automation_block;
    }else if(old.moving_seek)return false; // independent event clock owns automatic seeks
    // Prepare a stopped replacement. Its buffer borrows the existing
    // voice's owned PCM, which remains resident through the entire swap.
    State::Voice next;
    next.channels=old.channels;next.output_channels=old.output_channels;
    next.sample_rate=old.sample_rate;next.bus=old.bus;next.gain=old.gain;
    next.base_ratio=old.base_ratio;next.max_ratio=old.max_ratio;
    next.automation_gain=old.automation_gain;next.automation_ratio=old.automation_ratio;
    next.flat_matrix=old.flat_matrix;next.spatial=old.spatial;
    next.reverb_send=old.reverb_send;
    next.room_routes=old.room_routes;
    next.pan=old.pan;next.spatial_level=old.spatial_level;
    if(!old.automation.empty()){
      const auto& controls=old.automation[plan->block].controls;
      next.automation_gain=controls.gain;next.automation_ratio=controls.ratio;
      if(controls.pan)next.pan=controls.pan;
      next.spatial_level=controls.pan3d_level;
    }
    WAVEFORMATEX wave{};
    wave.wFormatTag=WAVE_FORMAT_PCM;wave.nChannels=old.channels;
    wave.nSamplesPerSec=old.sample_rate;wave.wBitsPerSample=16;
    wave.nBlockAlign=static_cast<WORD>(old.channels*sizeof(int16_t));
    wave.nAvgBytesPerSec=wave.nSamplesPerSec*wave.nBlockAlign;
    if(!state_->CreateSource(next,wave))return false;
    XAUDIO2_FILTER_PARAMETERS filter{};old.source->GetFilterParameters(&filter);
    if(FAILED(next.source->SetFilterParameters(&filter))||
       !state_->UpdateVolume(next)||
       !state_->UpdateMatrix(next,next.pan,next.spatial_level))return false;
    XAUDIO2_BUFFER buffer{};
    buffer.Flags=XAUDIO2_END_OF_STREAM;
    buffer.AudioBytes=static_cast<UINT32>(old.samples.size()*sizeof(int16_t));
    buffer.pAudioData=reinterpret_cast<const BYTE*>(old.samples.data());
    buffer.PlayBegin=plan->frame;
    if(FAILED(next.source->SubmitSourceBuffer(&buffer)))return false;
    // Do not destroy the original until the replacement is admitted.
    const bool running=!old.clock.paused&&!old.clock.pending;
    if(running){
      if(FAILED(old.source->Stop(0)))return false;
      if(FAILED(next.source->Start(0))){
        (void)old.source->Start(0);
        return false;
      }
    }
    std::swap(old.source,next.source); // next's destructor retires old source
    // SetOutputVoices and its dry/wet matrices belong to the SOURCE VOICE,
    // not the logical event ID. A pending matrix from the destroyed voice
    // must never be retried on the newly admitted replacement.
    AdoptReplacementRoomState(old.room_routes,old.room_matrix_progress,
                              next.room_routes,next.room_matrix_progress);
    old.output_channels=next.output_channels;
    old.first_frame=plan->frame;
    if(automation_block)old.automation_clock.Rebase();
    else old.automation_clock={plan->frame,0};
    old.applied_block=plan->block;
    old.automation_gain=next.automation_gain;old.automation_ratio=next.automation_ratio;
    old.pan=next.pan;old.spatial_level=next.spatial_level;
    return true;
  }
  return false;
}
bool NativeXAudio2Mixer::SetVoiceFilter(VoiceId id,VoiceFilter filter,float frequency,float one_over_q) noexcept {
  if(!Ready()||!id||!ValidVoiceFilter(filter,frequency,one_over_q))return false;
  const auto parameters=NativeFilter(filter,frequency,one_over_q);
  std::lock_guard lock(state_->mutex);
  Update();
  for(auto& voice:state_->voices)if(voice->id==id)
    return SUCCEEDED(voice->source->SetFilterParameters(&parameters));
  return false;
}
bool NativeXAudio2Mixer::SetVoiceGain(VoiceId id,float gain) noexcept {
  if(!Ready()||!id||!ValidGain(gain))return false;
  std::lock_guard lock(state_->mutex);
  Update();
  for(auto& voice:state_->voices)if(voice->id==id) {
    const auto previous=voice->gain;
    voice->gain=gain;
    if(state_->UpdateVolume(*voice))return true;
    voice->gain=previous;
    return false;
  }
  return false;
}
bool NativeXAudio2Mixer::SetBusVolume(Bus bus,float gain) noexcept {
  const unsigned index=BusIndex(bus);
  if(!Ready() || index>=3u || !ValidGain(gain))return false;
  std::lock_guard lock(state_->mutex);
  state_->bus_volumes[index]=gain;
  bool ok=true;
  for(auto& voice:state_->voices)if(voice->bus==index)
    if(!state_->UpdateVolume(*voice))ok=false;
  return ok;
}
bool NativeXAudio2Mixer::SetMasterVolume(float gain) noexcept {
  if(!Ready() || !std::isfinite(gain) || gain<0.f || gain>2.f)return false;
  std::lock_guard lock(state_->mutex);
  // The mastering voice includes dry and wet output, without replacing
  // original event gain, category controls, or room/reverb proportions.
  return SUCCEEDED(state_->master->SetVolume(gain,XAUDIO2_COMMIT_NOW));
}
void NativeXAudio2Mixer::SetMuted(bool muted) noexcept {
  if(!Ready())return;
  std::lock_guard lock(state_->mutex);
  state_->muted=muted;
  if(state_->reverb)(void)state_->reverb->SetVolume(muted?0.f:1.f);
  for(auto& bus:state_->room_buses)if(bus.voice)(void)bus.voice->SetVolume(muted?0.f:1.f);
  for(auto& voice:state_->voices)state_->UpdateVolume(*voice);
}
void NativeXAudio2Mixer::StopAll() noexcept {
  if(!Ready())return;
  std::lock_guard lock(state_->mutex);
  state_->voices.clear();
  state_->ClearRoomBuses();
  state_->wave_cache.Clear();state_->wave_index=nullptr;
  state_->prepared_wave.Clear();state_->wave_owner.reset();
}
bool NativeXAudio2Mixer::OwnsVoice(VoiceId id) const noexcept {
  if(!Ready()||!id)return false;
  std::lock_guard lock(state_->mutex);
  return std::any_of(state_->voices.begin(),state_->voices.end(),
      [id](const auto& voice){return voice && voice->id==id;});
}
size_t NativeXAudio2Mixer::ActiveVoices() const noexcept {
  if(!Ready())return 0u;
  std::lock_guard lock(state_->mutex);
  return state_->voices.size();
}
} // namespace hulk::eor::audio
#endif // _WIN32
