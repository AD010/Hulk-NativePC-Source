#include "../native_port/src/eor_fmod_live_cues.h"
#include "../native_port/src/eor_native_audio_xaudio2.h"
#include <cassert>
#include <fstream>
#include <iostream>
using namespace hulk::eor::audio;
int main(int argc,char** argv){
  FevEventTable table;table.events.resize(1);table.events[0].layers={{0}};
  FevSoundDefinition def;def.name="test";def.weights={50,25,25};def.variants={100,200,std::nullopt};table.definitions.push_back(def);
  LiveFevBinding binding;LiveFmodCue cue{1000,2000,0,0,1,3,25,"test"};
  assert(ResolveLiveFmodCue(table,binding,cue)==200u);
  auto bad=cue;bad.weight=50;assert(!ResolveLiveFmodCue(table,binding,bad));bad=cue;bad.variant=2;assert(!ResolveLiveFmodCue(table,binding,bad));
  bad=cue;bad.definition="wrong";assert(!ResolveLiveFmodCue(table,binding,bad));bad=cue;bad.layer=1;assert(!ResolveLiveFmodCue(table,binding,bad));
  LiveFmodEvent e;e.owner=100;e.project_owner=200;e.start_stamp=300;e.cues_complete=true;e.cues={cue};
  std::array<LiveFmodEvent,1> active{e};LiveCueRegistry registry;unsigned starts=0,stops=0;
  auto start=[&](const auto&,const auto&){return uint64_t(++starts);};auto stop=[&](uint64_t id){assert(id);++stops;};
  registry.Reconcile(active,start,stop);registry.Reconcile(active,start,stop);assert(starts==1&&stops==0);
  active[0].cues_complete=false;active[0].cues.clear();registry.Reconcile(active,start,stop);assert(stops==0);
  active[0]=e;active[0].cues[0].variant=0;registry.Reconcile(active,start,stop);assert(starts==2&&stops==1);
  active[0].start_stamp++;registry.Reconcile(active,start,stop);assert(starts==3&&stops==2);
  registry.Reconcile({},start,stop);assert(stops==3&&registry.Size()==0);
  auto fail=[&](const auto&,const auto&){++starts;return uint64_t(0);};
  registry.Reconcile(active,fail,stop);registry.Reconcile(active,fail,stop);assert(starts==4&&stops==3);
  registry.Reconcile({},start,stop);assert(stops==3);
  // Existing voices update without re-admission. Failed updates do not restart.
  active[0]=e;registry.Reconcile(active,start,stop);
  unsigned updates=0;auto update=[&](uint64_t,const auto&,const auto&){++updates;return true;};
  registry.UpdateActive(active,update,stop);assert(updates==1);
  registry.UpdateActive(active,[&](uint64_t,const auto&,const auto&){++updates;return false;},stop);
  assert(updates==2);const auto previous_starts=starts,previous_stops=stops;
  registry.Reconcile(active,start,stop);registry.UpdateActive(active,update,stop);
  assert(starts==previous_starts&&stops==previous_stops&&updates==2);
  registry.Reconcile({},start,stop);
  active[0]=e;active[0].cues_complete=false;
  active[0].cues.push_back(cue);active[0].cues.back().instance_owner++;
  registry.Reconcile(active,start,stop,2);assert(registry.Size()==2);
  const auto prior_updates=updates;registry.UpdateActive(active,update,stop);assert(updates==prior_updates+2);
  active[0].cues.clear();registry.Reconcile(active,start,stop);assert(registry.Size()==2);
  active[0].cues_complete=true;registry.Reconcile(active,start,stop);assert(registry.Size()==0);
  active[0]=e;active[0].cues_complete=false;active[0].cue_channels_complete=true;
  auto other=cue;other.instance_owner++;other.channel++;
  active[0].cues.push_back(other);registry.Reconcile(active,start,stop,2);assert(registry.Size()==2);
  active[0].cues.clear();active[0].unresolved_channels={{other.instance_owner,other.channel}};
  registry.Reconcile(active,start,stop);assert(registry.Size()==1);
  // Reusing the same channel with a known different variant replaces it.
  active[0].unresolved_channels.clear();other.variant=0;active[0].cues={other};
  const auto before_reuse=stops;registry.Reconcile(active,start,stop);
  assert(registry.Size()==1&&stops==before_reuse+1);
  active[0].cues.clear();registry.Reconcile(active,start,stop);assert(registry.Size()==0);
  active[0]=e;active[0].cues[0].start_serial=1;registry.Reconcile(active,start,stop);
  const auto before_restart=stops;active[0].cues[0].start_serial=2;registry.Reconcile(active,start,stop);
  assert(registry.Size()==1&&stops==before_restart+1);registry.Reconcile({},start,stop);
  // A recycled channel can keep its pointer and variant ordinal while
  // changing the actual definition. The old native voice must be retired.
  active[0]=e;registry.Reconcile(active,start,stop);
  auto old_key=KeyForLiveCue(active[0],active[0].cues[0]);
  active[0].cues[0].definition="replacement";
  assert(!MatchesLiveCue(old_key,active[0],active[0].cues[0]));
  assert(!(old_key==KeyForLiveCue(active[0],active[0].cues[0])));
  auto recycled_stops=stops,recycled_starts=starts;
  registry.Reconcile(active,start,stop);
  assert(registry.Size()==1&&stops==recycled_stops+1&&starts==recycled_starts+1);
  active[0].cues[0].layer++;
  active[0].cues_complete=false;
  active[0].cue_channels_complete=false;
  registry.Reconcile(active,start,stop);
  assert(registry.Size()==1&&stops==recycled_stops+2&&starts==recycled_starts+2);
  registry.Reconcile({},start,stop);
  // Missing live pose must not create a permanent failed-start entry.
  active[0]=e;
  bool source_ready=false;
  unsigned readiness_checks=0;
  const auto readiness=[&](const auto&,const auto&){++readiness_checks;return source_ready;};
  const auto before_deferred=starts;
  registry.ReconcileReady(active,start,stop,1,readiness);
  assert(registry.Size()==0&&starts==before_deferred);
  source_ready=true;
  registry.ReconcileReady(active,start,stop,1,readiness);
  assert(registry.Size()==1&&starts==before_deferred+1&&readiness_checks==2);
  for(unsigned i=0;i<1000;++i)registry.ReconcileReady(active,start,stop,1,readiness);
  assert(registry.Size()==1&&starts==before_deferred+1&&readiness_checks==2);
  registry.Reconcile({},start,stop);
  // Keep an already playing voice and its sample position through a
  // transient missing pose. A later complete update uses the same ID.
  active[0]=e;
  registry.Reconcile(active,start,stop);
  const auto prior_pose_stops=stops,prior_pose_starts=starts;
  unsigned pose_updates=0;
  auto pose_update=[&](uint64_t id,const auto&,const auto&){
    assert(id==prior_pose_starts);++pose_updates;return true;
  };
  registry.UpdateActiveReady(active,pose_update,stop,
      [](const auto&,const auto&){return false;});
  assert(registry.Size()==1&&pose_updates==0&&stops==prior_pose_stops);
  registry.UpdateActiveReady(active,pose_update,stop,
      [](const auto&,const auto&){return true;});
  assert(pose_updates==1&&starts==prior_pose_starts&&stops==prior_pose_stops);
  registry.Reconcile({},start,stop);
  // Failed or completed native voices cannot starve later source events.
  {
    LiveCueRegistry polyphonic;
    LiveFmodEvent many=e;many.cues.clear();
    for(uint32_t i=0;i<128;++i){
      auto c=cue;c.instance_owner+=i;c.channel+=i;many.cues.push_back(c);
    }
    std::array<LiveFmodEvent,1> snapshot{many};
    unsigned attempts=0,retired=0;
    const auto fail_cue=[&](const auto&,const auto&){++attempts;return uint64_t(0);};
    const auto start_cue=[&](const auto&,const auto&){return uint64_t(++attempts);};
    const auto stop_cue=[&](uint64_t id){assert(id);++retired;};
    polyphonic.Reconcile(snapshot,fail_cue,stop_cue,128);
    assert(polyphonic.Size()==128&&attempts==128);
    for(uint32_t i=128;i<257;++i){
      auto c=cue;c.instance_owner+=i;c.channel+=i;snapshot[0].cues.push_back(c);
    }
    polyphonic.Reconcile(snapshot,start_cue,stop_cue,257);
    assert(polyphonic.Size()==256&&attempts==256);
    polyphonic.Reconcile(snapshot,start_cue,stop_cue,257);
    assert(attempts==256); // 128 active voices; the final one must wait
    // Mixer completion is authoritative even if no source control
    // snapshot is ready. Do not stop or restart finished native IDs.
    polyphonic.RetireCompleted([](uint64_t){return false;});
    assert(retired==0);
    polyphonic.UpdateActive(snapshot,[](uint64_t,const auto&,const auto&){assert(false);return false;},stop_cue);
    assert(retired==0);
    polyphonic.Reconcile(snapshot,start_cue,stop_cue,257);
    assert(polyphonic.Size()==257&&attempts==257);
    polyphonic.Reconcile({},start_cue,stop_cue);
    assert(polyphonic.Size()==0&&retired==1);
  }
  // The host mixer has a lower capacity than the source cue registry.
  // Temporary backpressure is not a permanent failed-start tombstone.
  {
    LiveCueRegistry pressure;
    std::array<LiveFmodEvent,1> snapshot{e};
    snapshot[0].cues.clear();
    for(uint32_t i=0;i<65;++i) {
      auto c=cue;c.instance_owner+=i;c.channel+=i;snapshot[0].cues.push_back(c);
    }
    size_t playing=0;
    uint64_t serial=0;
    const auto admit=[&](const auto&,const auto&){++playing;return ++serial;};
    const auto end=[&](uint64_t){assert(playing);--playing;};
    const auto ready=[&](const auto&,const auto&){return playing<kMaxNativeAudioVoices;};
    pressure.ReconcileReady(snapshot,admit,end,65,ready);
    assert(playing==64 && serial==64 && pressure.Size()==64);
    unsigned changed=0;
    pressure.UpdateActive(snapshot,[&](uint64_t,const auto&,const auto&){++changed;return true;},end);
    assert(changed==64); // full mixer does not block existing controls
    snapshot[0].cues.erase(snapshot[0].cues.begin());
    pressure.ReconcileReady(snapshot,admit,end,65,ready);
    assert(playing==64 && serial==65 && pressure.Size()==64);
    pressure.Reconcile({},admit,end);
    assert(playing==0 && pressure.Size()==0);
  }
  auto mix_cue=cue;
  assert(ResolveLiveShadowGain(mix_cue,.7f)==.7f);
  mix_cue.audibility=LiveFmodAudibility{.8f,.5f,.4f,false};
  assert(ResolveLiveShadowGain(mix_cue,.7f)==.4f);
  mix_cue.audibility->spatial=true;assert(ResolveLiveShadowGain(mix_cue,.7f)==.7f);
  mix_cue.audibility->spatial=false;mix_cue.audibility->combined=1.1f;
  assert(ResolveLiveShadowGain(mix_cue,.7f)==.7f);
  FevEventEntry controlled;controlled.layer_records.resize(1);
  std::array<std::byte,24> fields{};fields[10]=std::byte{0x80};fields[11]=std::byte{0x3f};
  controlled.parameters.push_back({"Intensity",fields,{}});
  FevEffectRecord fx;fx.control=UINT32_MAX;fx.header={0,0x0c};fx.points={{{0,0,2}},{{0x3f800000,0x3f800000,2}}};
  controlled.layer_records[0].effects.push_back(fx);
  std::array<float,1> values{.25f};auto controls=ResolveLiveMutableControls(controlled,0,values);
  assert(controls&&controls->gain==.25f);values[0]=.75f;
  assert(ResolveLiveMutableControls(controlled,0,values)->gain==.75f);
  controlled.layer_records[0].effects[0].header[1]=0x404;
  assert(!ResolveLiveMutableControls(controlled,0,values));
  const auto spatial_control=ResolveLiveMutableControls(controlled,0,values,true);
  assert(spatial_control&&spatial_control->pan3d_level==.75f);
  controlled.layer_records[0].effects[0].header[1]=0x44;
  assert(!ResolveLiveMutableControls(controlled,0,values));
  if(argc==1)return 0;
  assert(argc==2);std::ifstream f(argv[1],std::ios::binary);assert(f);unsigned projects=0;size_t waves=0,nonwaves=0;
  for(;;){uint32_t h[4];if(!f.read(reinterpret_cast<char*>(h),16)){assert(f.eof()&&!f.gcount());break;}
    std::vector<std::byte> bytes(h[3]);assert(f.read(reinterpret_cast<char*>(bytes.data()),bytes.size()));if(!h[0])continue;
    auto text=AudioText(bytes);auto end=text.find('\0');auto parsed=InspectFevEventTable(AudioBytes(bytes).subspan(end+1),text.substr(0,end));assert(parsed);++projects;
    for(size_t n=0;n<parsed->events.size();++n){
      const auto& event=parsed->events[n];LiveFevBinding b;b.event_index=n;
      for(uint32_t l=0;l<event.layers.size();++l)for(uint32_t i=0;i<event.layers[l].size();++i){
        const auto& d=parsed->definitions[event.layers[l][i]];
        for(uint32_t v=0;v<d.variants.size();++v){
          LiveFmodCue c{1,2,l,i,v,static_cast<uint32_t>(d.variants.size()),d.weights[v],std::string(d.name)};
          assert(ResolveLiveFmodCue(*parsed,b,c)==d.variants[v]);
          if(d.variants[v])++waves;else ++nonwaves;
        }
      }
    }
  }
  std::cout<<projects<<" projects, "<<waves<<" source waveform routes, "<<nonwaves<<" non-wave selections rejected\n";
}
