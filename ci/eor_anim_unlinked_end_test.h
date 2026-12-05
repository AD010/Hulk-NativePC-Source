#pragma once
#include "eor_anim_unlinked_end.h"
#include <cstdlib>
#include <map>
#include <vector>

inline void TestOriginalAnimationUnlinkedEnd() {
  using namespace hulk::eor::shared_anim;
  using U=std::uint32_t;
  const auto check=[](bool ok){if(!ok)std::abort();};
  struct Ops {
    std::map<U,U> words;
    std::vector<std::array<float,2>> ranges;
    unsigned callbacks=0,samples=0;
    U ReadWord(U a){return words.at(a);} U ReadByte(U a){return words.at(a);}
    void WriteWord(U a,U v){words.at(a)=v;} void WriteByte(U a,U v){words.at(a)=v;}
    void AppendRange(U t,float begin,float end){if(t!=0x3000u)std::abort();ranges.push_back({begin,end});}
    void EndCallback(U callback,U context){if(callback!=0x8000u||context!=9u)std::abort();++callbacks;words.at(0x3054u)=0x3f800000u;}
    std::array<float,3> SampleMotionVector(U o,U t){if(o!=0x2000u||t!=0x3000u)std::abort();++samples;return {std::bit_cast<float>(words.at(t+84u)),0.f,0.f};}
    float SampleMotionAngle(U,U t){return std::bit_cast<float>(words.at(t+84u));}
    void AccumulateMotionDelta(U,std::array<float,3>& translation,float& angle,const std::array<float,3>& delta,float begin,float end){for(unsigned i=0;i<3u;++i)translation[i]+=delta[i];angle+=end-begin;}
  } ops;
  constexpr U owner=0x2000u,track=0x3000u;
  ops.words={{track+84u,0x40c00000u},{track+13u,0},{track+205u,0},{track+64u,0x8000u},{track+68u,9u}};
  OriginalTrackSampleStart state;state.last_frame=4.f;state.prior_frame=3.f;state.sample={3.f,0.f,0.f};state.angle=3.f;
  check(!FinishOriginalUnlinkedFrame(owner,track,1u,1u,state,ops));
  check(ops.words.at(track+84u)==0x40000000u && ops.words.at(track+205u)==1u && ops.samples==2u && ops.callbacks==0u);
  check((ops.ranges==std::vector<std::array<float,2>>{{3.f,4.f},{0.f,2.f}}));
  check((state.delta==std::array<float,3>{1.f,0.f,0.f}) && state.angular_delta==1.f && state.angle==0.f);
  ops.ranges.clear();ops.words[track+13u]=2u;ops.words[track+84u]=0x40c00000u;
  check(FinishOriginalUnlinkedFrame(owner,track,1u,0u,state,ops));
  check(ops.callbacks==1u && ops.ranges.empty() && ops.words.at(track+84u)==0x3f800000u);
  ops.words[track+84u]=0xbf800000u;
  check(!FinishOriginalUnlinkedFrame(owner,track,1u,0u,state,ops));
  check(ops.callbacks==2u && ops.ranges.empty() && ops.words.at(track+84u)==0x3f800000u);
  ops.words[track+13u]=1u;ops.words[track+84u]=0xbf800000u;state.prior_frame=2.f;
  check(!FinishOriginalUnlinkedFrame(owner,track,1u,0u,state,ops));
  check((ops.ranges==std::vector<std::array<float,2>>{{2.f,1.f}}) && ops.callbacks==3u);
  ops.ranges.clear();ops.words[track+13u]=0u;ops.words[track+84u]=0x40c00000u;state.last_frame=0.f;
  check(!FinishOriginalUnlinkedFrame(owner,track,0u,0u,state,ops) && ops.words.at(track+84u)==0u);
}
