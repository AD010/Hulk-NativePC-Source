#include "eor_xdk_hook_bridge.h"
#include "eor_xdk_fmod_bridge.h"
#include "eor_xdk_guest_memory.h"
#include "eor_original_archive_layout.h"
#include "eor_native_audio_xaudio2.h"
#include "eor_native_audio_route.h"
#include "eor_fmod_live_events.h"
#include "eor_fmod_live_cues.h"
#include "eor_fmod_capture_schedule.h"
#include "eor_reverb_route.h"
#include "eor_fmod_start_trace_bridge.h"
#include "eor_fmod_project.h"
#include <rex/cvar.h>
#include <rex/logging.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <utility>
#include <vector>
namespace hulk::eor::xdk {
namespace {
#ifdef _WIN32
std::mutex g_native_fmod_mutex;
std::unique_ptr<audio::NativeXAudio2Mixer> g_native_fmod_mixer;
// Separate mutex: original PCM is reported by the audio output thread.
// The route never acquires the guest event mutex. The mixer pointer is
// published and cleared under this lock before its owning unique_ptr dies.
std::mutex g_native_fmod_route_mutex;
audio::NativeFmodOutputRoute g_native_fmod_route;
audio::NativeXAudio2Mixer* g_native_fmod_route_mixer=nullptr;
bool g_native_fmod_auto_output=false,g_native_fmod_route_audible=false;
int32_t g_native_fmod_route_volume=-1;
std::atomic<bool> g_native_fmod_enabled{false};
uint8_t* g_native_fmod_base=nullptr;
uint32_t g_native_fmod_owner=0;
std::vector<audio::LiveFmodEvent> g_native_fmod_events;
std::unique_ptr<fmod::LiveFevCatalog> g_native_fmod_catalog;
std::unique_ptr<Index> g_native_fmod_index;
std::filesystem::path g_native_fmod_project_arc,g_native_fmod_wave_arc;
audio::LiveCueRegistry g_native_fmod_shadow_voices;
audio::FmodStartTraceRegistry g_native_fmod_start_trace;
uint8_t* g_native_fmod_trace_base=nullptr;
bool g_native_fmod_shadow_enabled=false;
struct BoundNativeFmodEvent {
  uint32_t owner=0,project_hash=0;
  audio::LiveFevBinding binding;
  std::vector<audio::FevLayerGainPitch> layer_controls;
};
std::vector<BoundNativeFmodEvent> g_native_fmod_bound_events;
audio::FmodCaptureSchedule g_native_fmod_capture_schedule;
bool g_native_fmod_capture_failed=false;
#endif
} // namespace
#ifdef _WIN32
// This narrow callback crosses the SDK/game module boundary without
// sharing a C++ object, global variable, DLL ABI or additional file.
// Legacy nonzero PCM wins BEFORE that buffer is submitted to XAudio2.
extern "C" __declspec(dllexport) void HulkOriginalPcmActivity(uint32_t activity) noexcept {
  try {
    std::lock_guard lock(g_native_fmod_route_mutex);
    g_native_fmod_route.Observe(static_cast<audio::OriginalPcmActivity>(activity));
    if(g_native_fmod_route_audible && !g_native_fmod_route.CanPlayNative()) {
      if(g_native_fmod_route_mixer)g_native_fmod_route_mixer->SetMuted(true);
      g_native_fmod_route_audible=false;
    }
  } catch(...) {}
}
static void RefreshNativeFmodOutput() noexcept {
  try {
    std::lock_guard lock(g_native_fmod_route_mutex);
    if(!g_native_fmod_auto_output || !g_native_fmod_route_mixer)return;
    const auto volume=rex::cvar::Query<int32_t>("audio_volume");
    const auto gain=audio::NativeHostOutputGain(volume);
    const bool audible=g_native_fmod_route.CanPlayNative() &&
        !rex::cvar::Query<bool>("audio_mute") && gain>0.f;
    if(audible && volume!=g_native_fmod_route_volume) {
      if(!g_native_fmod_route_mixer->SetMasterVolume(gain)) {
        g_native_fmod_route_mixer->SetMuted(true);
        g_native_fmod_route_audible=false;
        return;
      }
      g_native_fmod_route_volume=volume;
    }
    if(audible!=g_native_fmod_route_audible) {
      g_native_fmod_route_mixer->SetMuted(!audible);
      g_native_fmod_route_audible=audible;
      REXLOG_INFO("[HULK/FMOD-NATIVE] verified native fallback audible={}",audible);
    }
  } catch(...) {}
}
#endif
bool StartNativeFmodUpdateService() noexcept {
#ifdef _WIN32
  try {
    std::lock_guard lock(g_native_fmod_mutex);
    if(g_native_fmod_mixer)return true;
    auto mixer=std::make_unique<audio::NativeXAudio2Mixer>();
    if(!mixer->Ready())return false;
    const char* shadow=std::getenv("HULK_EXPERIMENTAL_NATIVE_FMOD_SHADOW");
    const bool force_shadow=shadow&&shadow[0]=='1'&&shadow[1]=='\0';
#if defined(HULK_EOR_ONLY)
    const bool auto_output=!force_shadow;
#else
    const bool auto_output=false;
#endif
    g_native_fmod_shadow_enabled=force_shadow||auto_output;
    if(g_native_fmod_shadow_enabled)mixer->SetMuted(true);
    g_native_fmod_mixer=std::move(mixer);
    {
      std::lock_guard route_lock(g_native_fmod_route_mutex);
      g_native_fmod_route_mixer=g_native_fmod_mixer.get();
      g_native_fmod_auto_output=auto_output;
      g_native_fmod_route_audible=false;g_native_fmod_route_volume=-1;
    }
    g_native_fmod_enabled.store(true,std::memory_order_release);
    return true;
  } catch (...) {}
#endif
  return false;
}
void ConfigureNativeFmodSource(const std::filesystem::path& root) noexcept {
#ifdef _WIN32
  if(root.empty()||!g_native_fmod_enabled.load(std::memory_order_acquire))return;
  try {
    for(const auto& location:hulk::eor::source::OriginalArchiveLocations(root)){
      const auto archive=location.directory/"FMODPROJ.ARC";
      if(!hulk::eor::source::IsArchiveFile(archive))continue;
      auto wave=hulk::eor::source::OriginalWaveArchive(location);
      if(wave.empty())continue;
      try {
        const auto index=Index::LoadPinnedUsa(location.index);
        auto catalog=fmod::LoadLiveFevCatalog(index,archive);
        if(!catalog)continue;
        auto index_owner=std::make_unique<Index>(index);
        auto project_path=archive;
        std::lock_guard lock(g_native_fmod_mutex);
        if(!g_native_fmod_mixer)return;
        REXLOG_INFO("[HULK/FMOD-NATIVE] loaded {} verified source projects",catalog->projects.size());
        g_native_fmod_mixer->StopAll();
        g_native_fmod_shadow_voices.Clear();
        g_native_fmod_start_trace.Clear();g_native_fmod_trace_base=nullptr;
        g_native_fmod_capture_schedule.Reset();
        g_native_fmod_index=std::move(index_owner);
        g_native_fmod_project_arc=std::move(project_path);
        g_native_fmod_wave_arc=std::move(wave);
        g_native_fmod_catalog=std::move(catalog);
        g_native_fmod_bound_events.clear();
        g_native_fmod_mixer->BindProjectWaveCache(*g_native_fmod_index,
            g_native_fmod_project_arc,g_native_fmod_wave_arc);
        return;
      } catch (...) {}
    }
    REXLOG_WARN("[HULK/FMOD-NATIVE] matching pinned USA index/project archive not found");
  } catch (...) {}
#else
  (void)root;
#endif
}
void StopNativeFmodUpdateService() noexcept {
#ifdef _WIN32
  g_native_fmod_enabled.store(false,std::memory_order_release);
  std::lock_guard lock(g_native_fmod_mutex);
  {
    std::lock_guard route_lock(g_native_fmod_route_mutex);
    g_native_fmod_route_mixer=nullptr;g_native_fmod_auto_output=false;
    g_native_fmod_route_audible=false;g_native_fmod_route_volume=-1;
  }
  g_native_fmod_mixer.reset();
  g_native_fmod_base=nullptr;g_native_fmod_owner=0;
  g_native_fmod_events.clear();g_native_fmod_bound_events.clear();g_native_fmod_catalog.reset();
  g_native_fmod_index.reset();g_native_fmod_project_arc.clear();g_native_fmod_wave_arc.clear();
  g_native_fmod_shadow_voices.Clear();g_native_fmod_shadow_enabled=false;
  g_native_fmod_start_trace.Clear();g_native_fmod_trace_base=nullptr;
  g_native_fmod_capture_schedule.Reset();g_native_fmod_capture_failed=false;
#endif
}
void TraceFmodSelectionBegin(uint8_t* base,uint32_t child) noexcept {
#ifdef _WIN32
  audio::FmodStartTraceScope::Reset(base);
  if(!base||!child||!g_native_fmod_enabled.load(std::memory_order_acquire))return;
  std::lock_guard lock(g_native_fmod_mutex);
  if(g_native_fmod_shadow_enabled&&g_native_fmod_trace_base==base)g_native_fmod_start_trace.Forget(child);
#else
  (void)base;(void)child;
#endif
}
void TraceFmodSelectionStore(uint8_t* base,uint32_t child,uint32_t parent,uint32_t ordinal) noexcept {
#ifdef _WIN32
  if(!audio::FmodStartTraceScope::Active(base)||!g_native_fmod_enabled.load(std::memory_order_acquire))return;
  audio::FmodStartTraceScope::Reset(base);
  const auto read=[&](uint32_t address,std::byte* data,size_t size){return ReadGuest(base,address,data,size);};
  if(const auto selected=audio::CaptureFmodSelectionStore(child,parent,ordinal,read))
    audio::FmodStartTraceScope::Record(base,*selected);
#else
  (void)base;(void)child;(void)parent;(void)ordinal;
#endif
}
void TraceFmodCachedRecord(uint8_t* base,uint32_t child,uint32_t ordinal) noexcept {
#ifdef _WIN32
  if(!audio::FmodStartTraceScope::Active(base)||!g_native_fmod_enabled.load(std::memory_order_acquire))return;
  audio::FmodStartTraceScope::Reset(base);
  const auto read=[&](uint32_t address,std::byte* data,size_t size){return ReadGuest(base,address,data,size);};
  if(const auto selected=audio::CaptureFmodCachedRecord(child,ordinal,read))
    audio::FmodStartTraceScope::Record(base,*selected);
#else
  (void)base;(void)child;(void)ordinal;
#endif
}
void TraceFmodChannelStart(uint8_t* base,uint32_t child) noexcept {
#ifdef _WIN32
  const auto selected=audio::FmodStartTraceScope::Consume(base);
  if(!base||!child||!g_native_fmod_enabled.load(std::memory_order_acquire))return;
  const auto read=[&](uint32_t address,std::byte* data,size_t size){return ReadGuest(base,address,data,size);};
  const auto channel=selected?audio::ConfirmFmodChannelStart(*selected,child,read):std::nullopt;
  try {
    std::lock_guard lock(g_native_fmod_mutex);
    if(!g_native_fmod_shadow_enabled||!g_native_fmod_mixer||
       (g_native_fmod_trace_base&&g_native_fmod_trace_base!=base))return;
    g_native_fmod_trace_base=base;
    g_native_fmod_start_trace.Forget(child);
    if(channel)(void)g_native_fmod_start_trace.Observe(*selected,*channel);
    // The generated hook runs on the verified successful wave-start path.
    // A root's own wave ordinal is stable at this point; give its new
    // start a serial even when no child-selection hook produced evidence.
    const auto flags=audio::FmodTraceWord(child,20,read),handle=audio::FmodTraceWord(child,36,read);
    if(flags&&(*flags&8u)&&handle&&*handle) {
      if(!channel)if(const auto root=audio::CaptureFmodRootWaveStart(child,*handle,read))
        (void)g_native_fmod_start_trace.Observe(*root,*handle);
      g_native_fmod_capture_schedule.WaveStarted();
    }
  }catch(...){ /* diagnostic failure cannot affect original playback */ }
#else
  (void)base;(void)child;
#endif
}
std::optional<audio::FmodUpdateStamp> CaptureOriginalFmodUpdate(uint32_t owner,uint8_t* base) noexcept {
#ifdef _WIN32
  if(!base||!g_native_fmod_enabled.load(std::memory_order_acquire))return {};
  const auto read=[&](uint32_t address,std::byte* data,size_t size){return ReadGuest(base,address,data,size);};
  if(!audio::VerifyFmodUpdateBody(read))return {};
  return audio::CaptureFmodUpdateStamp(owner,read);
#else
  (void)owner;(void)base;return {};
#endif
}
void FinishOriginalFmodUpdate(std::optional<audio::FmodUpdateStamp> stamp,uint32_t original_result,uint8_t* base) noexcept try {
#ifdef _WIN32
  if(!stamp||!base||!g_native_fmod_enabled.load(std::memory_order_acquire))return;
  const auto read=[&](uint32_t address,std::byte* data,size_t size){return ReadGuest(base,address,data,size);};
  const auto after=audio::CaptureFmodUpdateStamp(stamp->owner,read);
  if(!after)return;
  const auto delta=audio::FmodUpdateDelta(*stamp,*after,original_result);
  if(!delta)return;
  std::lock_guard lock(g_native_fmod_mutex);
  if(!g_native_fmod_mixer)return;
  if(!g_native_fmod_owner){
    g_native_fmod_owner=stamp->owner;g_native_fmod_base=base;
    REXLOG_INFO("[HULK/FMOD-NATIVE] verified original EventSystem update; native clock connected (original playback retained)");
  }
  if(g_native_fmod_owner!=stamp->owner||g_native_fmod_base!=base) {
    // A new EventSystem can be created after the old system shuts down.
    // Never switch between two simultaneously valid original owners or
    // dereference a stale guest mapping from a previous runtime instance.
    if(g_native_fmod_base!=base ||
       audio::CaptureFmodUpdateStamp(g_native_fmod_owner,read))return;
    // The new owner already passed the pinned update ABI and delta
    // checks above. Retire every old shadow voice and selection before
    // observing the replacement, preserving original audible playback.
    try {
      g_native_fmod_mixer->StopAll();
      g_native_fmod_shadow_voices.Clear();
      g_native_fmod_start_trace.Clear();
      g_native_fmod_trace_base=nullptr;
      g_native_fmod_events.clear();
      g_native_fmod_bound_events.clear();
      g_native_fmod_capture_schedule.Reset();
      g_native_fmod_capture_failed=false;
      g_native_fmod_owner=stamp->owner;
      if(g_native_fmod_index)g_native_fmod_mixer->BindProjectWaveCache(
          *g_native_fmod_index,g_native_fmod_project_arc,g_native_fmod_wave_arc);
    } catch (...) {return;}
  }
  RefreshNativeFmodOutput();
  if(!g_native_fmod_mixer->AdvanceScheduledVoices(*delta))
    REXLOG_WARN("[HULK/FMOD-NATIVE] native voice update rejected");
  // Capture only after the original update has returned successfully.
  // Diagnostic-only mode retains its old cadence; the muted native
  // playback path samples faster and wakes immediately after a wave start.
  const auto now=std::chrono::steady_clock::now();
  if(!g_native_fmod_capture_schedule.Begin(now,g_native_fmod_shadow_enabled))return;
  try {
    auto active=audio::CaptureLiveFmodEvents(stamp->owner,read,
      [&](uint32_t event,uint32_t start,uint32_t child,uint32_t parent,uint32_t channel,uint32_t definition)
          ->std::optional<audio::LiveFmodSelectedOrdinal>{
        if(g_native_fmod_trace_base!=base)return {};
        return g_native_fmod_start_trace.Resolve(event,start,child,parent,channel,definition);
      });
    if(!active){
      if(!g_native_fmod_capture_failed)
        REXLOG_WARN("[HULK/FMOD-NATIVE] live event snapshot rejected; original playback retained");
      g_native_fmod_capture_failed=true;return;
    }
    g_native_fmod_capture_failed=false;
    if(g_native_fmod_trace_base==base)g_native_fmod_start_trace.Retain(
      [&](const audio::FmodStartIdentity& key,uint32_t channel){
        const auto event=std::find_if(active->begin(),active->end(),[&](const auto& e){
          return e.owner==key.event&&e.start_stamp==key.stamp;});
        if(event==active->end())return false;
        if(!event->cue_channels_complete)return true;
        return std::any_of(event->cues.begin(),event->cues.end(),[&](const auto& c){
            return c.instance_owner==key.child&&c.channel==channel;})||
          std::any_of(event->unresolved_channels.begin(),event->unresolved_channels.end(),[&](const auto& c){
            return c.instance_owner==key.child&&c.channel==channel;});
      });
    unsigned reported=0;
    std::vector<BoundNativeFmodEvent> bound;
    // Bind each immutable event snapshot once. Keep failed/partial
    // bindings absent: never substitute values from an older update.
    std::map<const audio::LiveFmodEvent*,audio::LiveFevBinding> live_bindings;
    for(const auto& event:*active){
      if(g_native_fmod_catalog){
        const auto project=g_native_fmod_catalog->projects.find(event.project);
        if(project!=g_native_fmod_catalog->projects.end()){
          auto binding=audio::BindLiveFevEvent(event,project->first,project->second.table);
          if(binding){
            if(g_native_fmod_shadow_enabled)live_bindings.emplace(&event,*binding);
            const auto& definition=project->second.table.events[binding->event_index];
            BoundNativeFmodEvent item{event.owner,project->second.hash,std::move(*binding),{}};
            for(uint32_t layer=0;layer<definition.layer_records.size();++layer){
              const auto controls=audio::EvaluateFevLayerGainPitch(definition,layer,item.binding.physical_values);
              if(!controls)break;
              item.layer_controls.push_back(*controls);
            }
            if(item.layer_controls.size()==definition.layer_records.size())bound.push_back(std::move(item));
          }
        }
      }
      const auto same=std::find_if(g_native_fmod_events.begin(),g_native_fmod_events.end(),
        [&](const auto& old){return old.owner==event.owner&&old.project_owner==event.project_owner&&
           old.project==event.project&&old.group==event.group&&old.name==event.name;});
      if(same==g_native_fmod_events.end()&&reported++<16u)
        REXLOG_DEBUG("[HULK/FMOD-NATIVE] active event {} / {} / {} parameters={}",
          event.project,event.group,event.name,event.parameters.size());
    }
    if(bound.size()!=g_native_fmod_bound_events.size())
      REXLOG_DEBUG("[HULK/FMOD-NATIVE] bound {} of {} observed active event roots to original FEV",bound.size(),active->size());
    if(g_native_fmod_shadow_enabled&&g_native_fmod_catalog&&g_native_fmod_index&&!g_native_fmod_wave_arc.empty()){
      // Admit a bounded polyphonic batch per shadow update. Archive I/O
      // and decoding are asynchronous; final voice creation stays here.
      const auto find_binding=[&](const audio::LiveFmodEvent& event)->const audio::LiveFevBinding* {
        const auto it=live_bindings.find(&event);
        return it==live_bindings.end()?nullptr:&it->second;
      };
      const auto source_ready=[&](const audio::LiveFmodEvent& event,const audio::LiveFmodCue& cue) {
        // Parameter lists can be incomplete during original event updates.
        // Do not tombstone a new cue or stop an existing voice just because
        // the current FEV binding cannot yet be authenticated.
        if(cue.spatial) {
          if(!audio::ResolveLiveFmodSpatial(*cue.spatial))return false;
        } else if(!cue.audibility || cue.audibility->spatial)return false;
        const auto project=g_native_fmod_catalog->projects.find(event.project);
        if(project==g_native_fmod_catalog->projects.end())return false;
        const auto* binding=find_binding(event);
        return binding && audio::ResolveLiveFmodCue(project->second.table,*binding,cue).has_value();
      };
      g_native_fmod_shadow_voices.RetireCompleted(
          [&](uint64_t id){return g_native_fmod_mixer->OwnsVoice(id);});
      g_native_fmod_shadow_voices.ReconcileReady(*active,
        [&](const audio::LiveFmodEvent& event,const audio::LiveFmodCue& cue)->uint64_t{
          const auto project=g_native_fmod_catalog->projects.find(event.project);
          if(project==g_native_fmod_catalog->projects.end())return 0;
          const auto* binding=find_binding(event);
          if(!binding)return 0;
          const auto offset=audio::ResolveLiveFmodCue(project->second.table,*binding,cue);
          if(!offset)return 0;
          const auto& definition=project->second.table.events[binding->event_index];
          audio::VoiceId id=0;
          bool accepted=false;
          // Source waveform route checks the archive/index pairing again.
          // Use current observed parameters, not a fabricated future curve.
          const auto spatial=cue.spatial?audio::ResolveLiveFmodSpatial(*cue.spatial):std::nullopt;
          if(!spatial&&(!cue.audibility||cue.audibility->spatial||cue.spatial))return 0; // require positive 2D evidence, never guess a missing 3D pose
          audio::VoiceOptions options;
          options.spatial=spatial;
          const auto* sends=spatial && cue.spatial->reverb_sends ? &*cue.spatial->reverb_sends :
              !spatial && cue.audibility && cue.audibility->flat_reverb_sends ? &*cue.audibility->flat_reverb_sends : nullptr;
          if(sends){
            if(const auto wet=audio::ResolveNativeRoomRoutes(*sends))options.room_routes=*wet;
          }
          options.reserve_live_pitch=true;
          options.start_paused=cue.audibility&&cue.audibility->paused.value_or(false);
          if(const auto controls=audio::ResolveLiveMutableControls(definition,cue.layer,binding->physical_values,spatial.has_value())){
            options.frequency_ratio=controls->ratio;
            options.stereo_pan=controls->pan;
            options.spatial_level=controls->pan3d_level;
            accepted=g_native_fmod_mixer->PlayProjectWaveform(audio::Bus::Sfx,*g_native_fmod_index,
                g_native_fmod_project_arc,g_native_fmod_wave_arc,project->second.hash,*offset,audio::ResolveLiveShadowGain(cue,controls->gain),&id,options);
          }else{
            options.live_fev_dsp=true;
            accepted=g_native_fmod_mixer->PlayBoundLiveCueWithFevDsp(audio::Bus::Sfx,*g_native_fmod_index,
                g_native_fmod_project_arc,g_native_fmod_wave_arc,project->second.hash,project->second.table,
                *binding,cue,&id,options);
          }
          // Successful cue admissions are high-frequency diagnostic events.
          // The pinned SDK gates DEBUG before evaluating formatting arguments.
          if(accepted) {
            REXLOG_DEBUG("[HULK/FMOD-NATIVE] verified source cue {} / {} variant={} admitted={} id={} source_audibility={}",
                event.project,cue.definition,cue.variant,accepted,id,cue.audibility?cue.audibility->combined:-1.f);
          } else {
            REXLOG_INFO("[HULK/FMOD-NATIVE] verified source cue {} / {} variant={} admitted={} id={} source_audibility={}",
                event.project,cue.definition,cue.variant,accepted,id,cue.audibility?cue.audibility->combined:-1.f);
          }
          if(accepted&&cue.spatial&&cue.spatial->acoustics){
            const auto& a=*cue.spatial->acoustics;
            REXLOG_DEBUG("[HULK/FMOD-NATIVE] acoustic source direct={} reflected={} reverb_sends={}",
                a.direct,a.reflected,cue.spatial->reverb_sends?static_cast<int>(cue.spatial->reverb_sends->count):-1);
          }
          return accepted?id:0;
        },
        [&](uint64_t id){(void)g_native_fmod_mixer->StopVoice(id);},
        audio::FmodCaptureSchedule::ShadowStartBudget(),
        [&](const audio::LiveFmodEvent& event,const audio::LiveFmodCue& cue) {
          // Capacity pressure is not a failed decoder/FEV route. Recheck
          // after reconciliation stops ended voices and before every new
          // admission, but never gate updates of already playing voices.
          if(g_native_fmod_mixer->ActiveVoices()>=audio::kMaxNativeAudioVoices ||
             !source_ready(event,cue))return false;
          const auto project=g_native_fmod_catalog->projects.find(event.project);
          const auto* binding=find_binding(event);
          if(project==g_native_fmod_catalog->projects.end()||!binding)return false;
          const auto offset=audio::ResolveLiveFmodCue(project->second.table,*binding,cue);
          return offset && g_native_fmod_mixer->PrepareProjectWaveform(project->second.hash,*offset);
        });
      g_native_fmod_shadow_voices.UpdateActiveReady(*active,
        [&](uint64_t id,const audio::LiveFmodEvent& event,const audio::LiveFmodCue& cue){
          const auto project=g_native_fmod_catalog->projects.find(event.project);
          if(project==g_native_fmod_catalog->projects.end())return false;
          const auto* binding=find_binding(event);
          if(!binding||!audio::ResolveLiveFmodCue(project->second.table,*binding,cue))return false;
          const auto& definition=project->second.table.events[binding->event_index];
          if(cue.layer>=definition.layer_records.size())return false;
          const auto spatial=cue.spatial?audio::ResolveLiveFmodSpatial(*cue.spatial):std::nullopt;
          if(!spatial&&(!cue.audibility||cue.audibility->spatial||cue.spatial))return false;
          const auto* sends=spatial && cue.spatial->reverb_sends ? &*cue.spatial->reverb_sends :
              !spatial && cue.audibility && cue.audibility->flat_reverb_sends ? &*cue.audibility->flat_reverb_sends : nullptr;
          // Only a validated empty list clears wet routing. Missing evidence
          // retains the previous route for either 2D or 3D audio.
          if(sends)if(const auto wet=audio::ResolveNativeRoomRoutes(*sends))
            if(!g_native_fmod_mixer->SetVoiceRoomRoutes(id,*wet))return false;
          if(cue.audibility&&cue.audibility->paused&&
             !g_native_fmod_mixer->PauseVoice(id,*cue.audibility->paused))return false;
          // Live DSP updates the next unqueued PCM block, retaining its
          // original filter history and existing XAudio2 source voice.
          const auto controls=audio::ResolveLiveMutableControls(definition,cue.layer,binding->physical_values,spatial.has_value());
          if(!controls){
            const auto snapshot=audio::EvaluateFevLayerGainPitch(definition,cue.layer,binding->physical_values,spatial.has_value());
            if(!snapshot||snapshot->unhandled)return false;
            return g_native_fmod_mixer->SetVoiceLiveFevDsp(id,definition,cue.layer,binding->physical_values,spatial.has_value())&&
                g_native_fmod_mixer->SetVoiceLiveFevGainPitch(id,snapshot->values.gain,snapshot->values.ratio)&&
                g_native_fmod_mixer->SetVoiceSpatialMix(id,spatial,snapshot->values.pan,snapshot->values.pan3d_level);
          }
          return g_native_fmod_mixer->SetVoiceGain(id,audio::ResolveLiveShadowGain(cue,controls->gain))&&
              g_native_fmod_mixer->SetVoiceFrequencyRatio(id,controls->ratio)&&
              g_native_fmod_mixer->SetVoiceSpatialMix(id,spatial,controls->pan,controls->pan3d_level);
        },
        [&](uint64_t id){(void)g_native_fmod_mixer->StopVoice(id);},
        source_ready);
    }
    g_native_fmod_bound_events=std::move(bound);
    g_native_fmod_events=std::move(*active);
  } catch (...) {
    // Diagnostic allocation or read failure must not affect original audio.
  }
#else
  (void)stamp;(void)original_result;(void)base;
#endif
} catch (...) {
  // Lock acquisition, initial owner publication and host logging are
  // also inside the original callback's exception boundary. Never let
  // a host-side failure escape into the recompilation's audio update.
}
} // namespace hulk::eor::xdk
