#pragma once
#include "eor_anim_track_update.h"
#include "eor_anim_motion_delta.h"
#include <cstdlib>
#include <map>
#include <vector>

namespace eor_track_update_test {
using namespace hulk::eor::shared_anim;
using U=std::uint32_t;
constexpr U O=0x2000,T=0x3000,TR=0x5000,ROT=0x6000,LOCAL=0x1050,DEST=0x7000;
struct Ops {
  std::map<U,U> words;
  std::vector<U> trace;
  U alloc=0x9000u;
  void push(std::initializer_list<U> a){trace.insert(trace.end(),a);}
  U ReadWord(U a){return words.at(a);} U ReadByte(U a){return words.at(a);}
  void WriteWord(U a,U v){words[a]=v;} void WriteByte(U a,U v){words[a]=v;}
  float fl(U a){return std::bit_cast<float>(ReadWord(a));}
  U FrameStamp(){return ReadWord(0x82e67e70u);}
  void UpdateWeight(U o,U t){push({10u,o,t});WriteWord(t+100u,ReadWord(0xa000u));WriteByte(t+210u,ReadWord(0xa004u));}
  OriginalAnimationVector SampleMotionVector(U o,U t){push({11u,o,t,ReadWord(t+84u)});return {fl(t+84u),2.f,-1.f};}
  float SampleMotionAngle(U o,U t){push({12u,o,t,ReadWord(t+84u)});return fl(t+84u)*.25f;}
  void AccumulateMotionDelta(U t,OriginalAnimationVector& d,float& a,const OriginalAnimationVector& delta,float b,float e){push({13u,t,std::bit_cast<U>(delta[0]),std::bit_cast<U>(delta[1]),std::bit_cast<U>(delta[2]),std::bit_cast<U>(b),std::bit_cast<U>(e)});for(unsigned i=0;i<3u;++i)d[i]+=delta[i];a+=e-b;}
  U AllocateBlock(U size,U bucket){push({14u,size,bucket});alloc+=16u;return alloc;}
  void ReleaseBlock(U ptr,U size,U bucket){push({15u,ptr,size,bucket});}
  void AppendRange(U t,float b,float e){AppendOriginalAnimationRange(LOCAL,t,b,e,*this);}
  void EndCallback(U cb,U context){push({16u,cb,context});WriteWord(T+84u,ReadWord(0xa008u));}
  U FindPrimaryTrack(U owner,U key){push({17u,owner,key});return 0x8000u;}
  float SynchronizedFrame(U owner,U track,U linked){push({18u,owner,track,linked});return fl(0xa00cu);}
  void CallTrackCallback(U cb,U context,U track,U resource,U tr,U rot){push({19u,cb,context,track,resource,tr,rot});WriteWord(T+8u,ReadWord(0xa010u));}
  void SetOriginalTrackLink(U o,U k,U link,float f){push({20u,o,k,link,std::bit_cast<U>(f)});}
  void ReleaseTrackDecoderStorage(U o,U t){push({21u,o,t});}
  void EraseTrackKey(U table,U key){push({22u,table,key});}
  void DestroyTrackLinkTable(U table){push({23u,table});}
  void ReleaseAnimationResource(U resource){push({24u,resource});}
};
// A compact fixed corpus: expected digest is over sorted logical memory
// words and callback trace from execution of the authenticated original
// body (not a hash of compiled code or a visual acceptance test).
inline Ops Fixture(unsigned mode) {
  Ops ops;
  auto& m=ops.words;
  const auto bits=[](float f){return std::bit_cast<U>(f);};
  m={{O+28u,0x4000u},{O+64u,0u},{O+68u,bits(1.f)},{O+76u,0x7100u},
      {O+84u,1u},{O+136u,bits(2.f)},{O+140u,bits(3.f)},{O+144u,1u},
      {T,bits(1.f)},{T+8u,7u},{T+12u,2u},{T+13u,0u},{T+48u,0u},
      {T+52u,0xb100u},{T+60u,123u},{T+64u,0xb000u},{T+68u,456u},
      {T+72u,789u},{T+76u,36u},{T+80u,bits(.5f)},{T+84u,bits(1.f)},
      {T+88u,bits(-1.f)},{T+92u,bits(-1.f)},{T+96u,bits(1.f)},{T+100u,bits(.5f)},
      {T+136u,bits(6.f)},{T+140u,bits(.5f)},{T+144u,0xffffffffu},{T+152u,bits(2.f)},
      {T+168u,0x4000u},{T+200u,0x7110u},{T+204u,0u},{T+205u,0u},
      {T+206u,0u},{T+207u,0u},{T+208u,0u},{T+209u,1u},{T+210u,1u},
      {0x4014u,5u},{0x40b4u,1u},{DEST,0u},{LOCAL,0xdeadbeefu},
      {0x7100u,bits(2.f)},{0x7110u,bits(.5f)},{0x82e67e70u,37u},{0x82e2c804u,0x3c888889u},
      {0xa000u,bits(.25f)},{0xa004u,0u},{0xa008u,bits(2.f)},{0xa00cu,bits(.5f)},{0xa010u,0x800u}};
  for(U i=0;i<6u;++i)m[O+88u+i*4u]=bits(float(i+1u));
  for(U i=0;i<3u;++i) {
    m[TR+i*4u]=bits(float(i+1u));m[ROT+i*4u]=bits(-float(i+1u));
    m[T+156u+i*4u]=bits(float(i+1u));m[0x82e67ee0u+i*4u]=0u;
  }
  switch(mode) {
    case 0:m[T+204u]=1u;break;
    case 1:m[T+168u]=0u;break;
    case 2:m[T+168u]=0u;m[T+206u]=1u;m[T+8u]=0x800u;break;
    case 3:break;
    case 4:m[T+13u]=2u;m[T+140u]=bits(6.f);break;
    case 5:m[T+144u]=13u;m[T+84u]=bits(3.5f);break;
    case 6:m[T+76u]=37u;m[T+88u]=bits(3.5f);break;
    case 7:m[T+140u]=bits(-3.f);break;
    case 8:m[T+13u]=1u;m[T+140u]=bits(6.f);break;
    case 9:m[T+168u]=0u;m[T+52u]=0u;break;
    default:std::abort();
  }
  return ops;
}
inline std::uint64_t Digest(const Ops& ops) {
  std::uint64_t h=14695981039346656037ull;
  const auto mix=[&](U x){h=(h^x)*1099511628211ull;};
  mix(static_cast<U>(ops.words.size()));
  for(const auto& [a,x]:ops.words){mix(a);mix(x);}
  mix(static_cast<U>(ops.trace.size()));for(auto x:ops.trace)mix(x);
  return h;
}
} // namespace eor_track_update_test

inline void TestOriginalAnimationTrackUpdate() {
  using namespace eor_track_update_test;
  constexpr std::uint64_t expected[]={0x488eae194390cb3full,0x5e21d01e900b5084ull,0x79a0f47d83438f95ull,0xd6f9210071d4c2b7ull,0x1eefd655b6be0af3ull,0xa0e1df81005ad063ull,0x88d0ab2ef4801873ull,0x3e51b41e49e15b59ull,0x2a509df91bd6f196ull,0xad3045c9c1eac6a2ull};
  for(unsigned i=0;i<10u;++i) {
    auto ops=Fixture(i);
    UpdateOriginalAnimationTrackWitness(O,T,TR,ROT,DEST,LOCAL,ops);
    if(Digest(ops)!=expected[i])std::abort();
  }
}
