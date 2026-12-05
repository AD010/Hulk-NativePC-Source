#pragma once
#include "eor_anim_linked_end.h"
#include <cstdlib>
#include <map>
#include <vector>

inline void TestOriginalAnimationLinkedEnd() {
  using namespace hulk::eor::shared_anim;
  using U=std::uint32_t;
  const auto check=[](bool ok){if(!ok)std::abort();};
  struct Ops {
    std::map<U,U> words;
    std::vector<std::array<float,2>> ranges;
    unsigned lookups=0,samples=0;
    U ReadWord(U a){return words.at(a);} void WriteWord(U a,U v){words.at(a)=v;}
    U FindPrimaryTrack(U owner,U key){if(owner!=0x2000u||key!=17u)std::abort();++lookups;return 0x4000u;}
    float SynchronizedFrame(U owner,U track,U linked){if(owner!=0x2000u||track!=0x3000u||linked!=0x4000u)std::abort();return 1.f;}
    void AppendRange(U t,float begin,float end){if(t!=0x3000u)std::abort();ranges.push_back({begin,end});}
    std::array<float,3> SampleMotionVector(U,U t){++samples;return {std::bit_cast<float>(words.at(t+84u)),0.f,0.f};}
    float SampleMotionAngle(U,U t){return std::bit_cast<float>(words.at(t+84u));}
    void AccumulateMotionDelta(U,std::array<float,3>& translation,float& angle,const std::array<float,3>& delta,float begin,float end){for(unsigned i=0;i<3u;++i)translation[i]+=delta[i];angle+=end-begin;}
  } ops;
  constexpr U owner=0x2000u,track=0x3000u;
  ops.words={{track+84u,0x41100000u},{track+144u,17u}};
  OriginalTrackSampleStart state;state.path=OriginalTrackFramePath::Linked;state.prior_frame=9.f;state.last_frame=10.f;state.sample={9.f,0.f,0.f};state.angle=9.f;
  FinishOriginalLinkedFrame(owner,track,1u,1u,state,ops);
  check(ops.lookups==1u && ops.samples==2u && ops.words.at(track+84u)==0x3f800000u);
  check((ops.ranges==std::vector<std::array<float,2>>{{9.f,10.f},{0.f,1.f}}));
  check(state.delta[0]==1.f && state.angular_delta==1.f && state.angle==0.f);
  ops.ranges.clear();state.path=OriginalTrackFramePath::AlreadyUpdated;state.saved_frame=9.f;state.prior_frame=1.f;state.angle=1.f;state.sample={1.f,0.f,0.f};state.delta={};state.angular_delta=0.f;
  FinishOriginalLinkedFrame(owner,track,1u,1u,state,ops);
  check(ops.lookups==1u && ops.samples==4u && ops.words.at(track+84u)==0x41100000u);
  check((ops.ranges==std::vector<std::array<float,2>>{{1.f,0.f},{10.f,9.f}}));
  check(state.delta[0]==-1.f && state.angular_delta==-1.f && state.angle==10.f);
  ops.ranges.clear();state.prior_frame=9.f;
  FinishOriginalLinkedFrame(owner,track,1u,1u,state,ops);
  check(ops.ranges.empty() && ops.samples==4u);
}
