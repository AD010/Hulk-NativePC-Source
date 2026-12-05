#pragma once
#include "eor_anim_update_edges.h"
#include "eor_anim_track_removal.h"
#include <array>
#include <cstdlib>
#include <map>
#include <vector>

inline void TestOriginalAnimationUpdateEdges() {
  using namespace hulk::eor::shared_anim;
  using U=std::uint32_t;
  const auto check=[](bool ok){if(!ok)std::abort();};
  constexpr U owner=0x2000,track=0x3000,resource=0x4000;
  struct Ops {
    std::map<U,U> words;
    unsigned updates=0,calls=0;
    U ReadWord(U a){return words.at(a);} U ReadByte(U a){return words.at(a);}
    void WriteWord(U a,U v){words.at(a)=v;} void WriteByte(U a,U v){words.at(a)=v;}
    void UpdateWeight(U o,U t){if(o!=0x2000||t!=0x3000)std::abort();++updates;words.at(t+100u)=0x3f000000u;words.at(t+210u)=0u;}
    void CallTrackCallback(U cb,U context,U t,U r,U tr,U rot){
      if(cb!=0x8000||context!=9u||t!=0x3000||r!=0x4000||tr!=0x5000||rot!=0x6000)std::abort();
      ++calls;words.at(t+8u)=0x800u;words.at(t+207u)=1u;words.at(t+208u)=0u;
    }
  } ops;
  ops.words={{track+80u,0},{track+204u,1},{track+210u,1},{owner+84u,0},{track+100u,0x3e800000u},
    {track+206u,0},{track+168u,resource},{track+48u,0},{track+8u,1},{owner+144u,1},{track+209u,1},{resource+180u,2},
    {track+12u,0},{track+200u,0x7000},{owner+76u,0x7100},{0x7000,0x3f000000},{0x7100,0x40000000},
    {track+84u,0x40000000},{track+88u,0},{track+207u,0},{track+208u,1},{owner+136u,0x3f000000},{owner+140u,0},
    {track+52u,0x8000},{track+60u,9},{owner+28u,resource}};
  auto begin=BeginOriginalTrackUpdate(owner,track,.25f,ops);
  check(!begin.proceed && ops.updates==1 && ops.words.at(track+80u)==0x3e800000u);
  ops.words.at(track+204u)=0;
  begin=BeginOriginalTrackUpdate(owner,track,.25f,ops);
  check(begin.proceed && begin.has_resource && begin.emit_events && begin.has_motion && begin.weight==1.f);
  check(ops.words.at(track+80u)==0x3f000000u && ops.words.at(owner+84u)==1u);
  check(begin.translation_axes==1u && begin.angle_channel==0u);
  ops.words.at(track+8u)=6u;ops.words.at(track+12u)=3u;
  const auto captured=BeginOriginalTrackUpdate(owner,track,0.f,ops);
  ops.words.at(track+8u)=0u;ops.words.at(track+12u)=0u;
  check(captured.has_motion && captured.translation_axes==6u && captured.angle_channel==3u);
  auto weights=PrepareOriginalTrackBlendWeights(owner,track,.5f,ops);
  check(weights.effective==.5f && weights.translation==.5f && weights.rotation==1.f && weights.replace_translation && weights.replace_rotation);
  check(ops.words.at(track+88u)==ops.words.at(track+84u));
  ops.words.at(track+8u)=0x900u;
  weights=PrepareOriginalTrackBlendWeights(owner,track,.5f,ops);
  check(!weights.replace_translation && weights.replace_rotation);
  FinishOriginalTrackUpdate(owner,track,0x5000u,0x6000u,weights.effective,ops);
  check(ops.calls==1 && ops.words.at(owner+136u)==0x3f800000u && ops.words.at(owner+140u)==0x3f800000u);
  // Common tail is reached without the callback by the resource path.
  ops.words.at(track+207u)=0u;ops.words.at(track+208u)=0u;
  UpdateOriginalTrackPersistentWeights(owner,track,.25f,ops);
  check(ops.calls==1 && ops.words.at(owner+136u)==0x3fa00000u && ops.words.at(owner+140u)==0x3fa00000u);
  ops.words.at(track+8u)=0x900u;
  UpdateOriginalTrackPersistentWeights(owner,track,.25f,ops);
  check(ops.calls==1 && ops.words.at(owner+136u)==0x3fa00000u && ops.words.at(owner+140u)==0x3fa00000u);
  ops.words.at(track+168u)=0;ops.words.at(owner+84u)=0;ops.words.at(track+8u)=0x800u;
  begin=BeginOriginalTrackUpdate(owner,track,.25f,ops);
  check(begin.proceed && !begin.has_resource && !begin.emit_events && !begin.has_motion && begin.weight==.5f);
  struct RemovalOps {
    std::map<U,U> words{{0x3048u,1u},{0x3090u,2u},{0x30a8u,0u}};
    std::vector<U> trace;
    U ReadWord(U a){return words.at(a);}
    void WriteWord(U a,U v){words.at(a)=v;trace.insert(trace.end(),{7u,a,v});}
    void SetOriginalTrackLink(U o,U k,U link,float f){
      trace.insert(trace.end(),{1u,o,k,link,std::bit_cast<U>(f)});words.at(0x3048u)=3u;
    }
    void ReleaseTrackDecoderStorage(U o,U t){trace.insert(trace.end(),{2u,o,t});words.at(0x3048u)=4u;}
    void EraseTrackKey(U table,U key){trace.insert(trace.end(),{3u,table,key});words.at(0x3048u)=5u;}
    void DestroyTrackLinkTable(U table){trace.insert(trace.end(),{4u,table});words.at(0x30a8u)=0x4000u;}
    void ReleaseAnimationResource(U r){trace.insert(trace.end(),{5u,r});}
    void ReleaseBlock(U ptr,U size,U bucket){trace.insert(trace.end(),{6u,ptr,size,bucket});}
  } removal;
  RemoveOriginalAnimationTrack(owner,track,removal);
  check((removal.trace==std::vector<U>{1u,owner,1u,0xffffffffu,0u,2u,owner,track,
      3u,owner+48u,4u,3u,owner+56u,5u,4u,track+184u,5u,resource,7u,track+168u,0u,
      6u,track,212u,0u}) && removal.words.at(track+168u)==0u);
  removal.trace.clear();
  check(DestroyOriginalAnimationTrack(track,2u,removal)==track);
  check((removal.trace==std::vector<U>{4u,track+184u,5u,resource,7u,track+168u,0u}));
}
