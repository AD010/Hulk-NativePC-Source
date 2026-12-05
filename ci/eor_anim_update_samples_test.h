#pragma once
#include "eor_anim_update_samples.h"
#include "eor_anim_range_dispatch.h"
#include <cstdlib>
#include <map>
#include <vector>

inline void TestOriginalAnimationUpdateSamples() {
  using namespace hulk::eor::shared_anim;
  using U=std::uint32_t;
  const auto check=[](bool ok){if(!ok)std::abort();};
  struct Ops {
    std::map<U,U> words;
    unsigned vector_calls=0,angle_calls=0,delta_calls=0;
    U ReadWord(U a){return words.at(a);} U ReadByte(U a){return words.at(a);}
    void WriteWord(U a,U value){words.at(a)=value;}
    U FrameStamp(){return 7u;}
    std::array<float,3> SampleMotionVector(U owner,U track){
      if(owner!=0x2000u||track!=0x3000u)std::abort();
      ++vector_calls;return {std::bit_cast<float>(words.at(track+84u)),2.f,3.f};
    }
    float SampleMotionAngle(U owner,U track){
      if(owner!=0x2000u||track!=0x3000u)std::abort();
      ++angle_calls;return std::bit_cast<float>(words.at(track+84u));
    }
    void AccumulateMotionDelta(U track,std::array<float,3>& translation,float& angular,
        const std::array<float,3>& delta,float begin,float end){
      if(track!=0x3000u||delta!=std::array<float,3>{2.f,0.f,0.f}||begin!=1.f||end!=3.f)std::abort();
      ++delta_calls;for(unsigned i=0;i<3u;++i)translation[i]+=delta[i];angular+=end-begin;
    }
  } ops;
  constexpr U owner=0x2000u,track=0x3000u,resource=0x4000u;
  ops.words={{track+84u,0x40400000u},{track+88u,0x3f800000u},{track+144u,0xffffffffu},
      {track+76u,7u},{track+168u,resource},{resource+20u,5u}};
  auto start=BeginOriginalTrackSamples(owner,track,ops);
  check(start.path==OriginalTrackFramePath::AlreadyUpdated && start.saved_frame==3.f && start.prior_frame==1.f && start.last_frame==4.f);
  check((start.sample==std::array<float,3>{1.f,2.f,3.f}) && start.angle==1.f);
  ops.words[track+84u]=0x40400000u;
  FinishOriginalTrackSamples(owner,track,256u,start,ops);
  check(ops.vector_calls==1u && ops.angle_calls==1u && ops.delta_calls==0u);
  FinishOriginalTrackSamples(owner,track,257u,start,ops);
  check((start.delta==std::array<float,3>{2.f,0.f,0.f}) && start.angular_delta==2.f);
  check(ops.vector_calls==2u && ops.angle_calls==2u && ops.delta_calls==1u);
  ops.words[track+88u]=0xbf800000u;ops.words[track+144u]=0u;
  start=BeginOriginalTrackSamples(owner,track,ops);
  check(start.path==OriginalTrackFramePath::Linked && start.saved_frame==0.f && start.prior_frame==3.f && ops.words.at(track+88u)==0x40400000u);
  ops.words[track+144u]=0xffffffffu;ops.words[track+76u]=6u;
  start=BeginOriginalTrackSamples(owner,track,ops);
  check(start.path==OriginalTrackFramePath::Advance);
  ops.words[owner+68u]=0x40000000u;ops.words[track+96u]=0x3f800000u;
  ops.words[track]=0x40400000u;ops.words[track+140u]=0x3f000000u;
  ops.words[track+136u]=0x40800000u;
  AdvanceOriginalTrackFrame(owner,track,3.f,.25f,ops);
  check(ops.words.at(track+84u)==0x40800000u && ops.words.at(track+140u)==0u);
  ops.words[track]=0xc0400000u;ops.words[track+140u]=0u;
  AdvanceOriginalTrackFrame(owner,track,1.f,.25f,ops);
  check(ops.words.at(track+84u)==0xbf000000u && ops.words.at(track+140u)==0u);

}

inline void TestOriginalAnimationRangeDispatch() {
  using namespace hulk::eor::shared_anim;
  using U=std::uint32_t;
  const auto check=[](bool ok){if(!ok)std::abort();};
  struct Ops {
    std::map<U,U> words;
    std::vector<U> freed;
    U next=0x9000u;
    U ReadWord(U a){return words.at(a);} U ReadByte(U a){return words.at(a);}
    void WriteWord(U a,U value){words[a]=value;}
    U AllocateBlock(U size,U bucket){if(size!=12u||bucket!=12u)std::abort();const auto p=next;next+=16u;return p;}
    void ReleaseBlock(U token,U size,U bucket){if(size!=12u||bucket!=12u)std::abort();freed.push_back(token);}
  } ops;
  ops.words={{0x2090u,1},{0x2040u,0},{0x3008u,0},{0x4000u,0x5000u},{0x5000u,0x6000u},{0x5004u,0x5000u},{0x5008u,0},
      {0x6000u,0x7000u},{0x6004u,0},{0x6008u,0x40000000u},{0x705cu,0xbf800000u},
      {0x1050u,0x8010u},{0x8000u,0x6100u},{0x8004u,0x8010u},{0x8008u,0},{0x8010u,0x6110u},{0x8014u,0x8000u},{0x8018u,0x8000u}};
  const auto initial=ops.words;
  DispatchOriginalTrackRanges(0x2000u,0x3000u,0x4000u,0x1050u,256u,1.f,ops);
  check(ops.words==initial && ops.freed.empty());
  DispatchOriginalTrackRanges(0x2000u,0x3000u,0x4000u,0x1050u,257u,1.f,ops);
  check((ops.freed==std::vector<U>{0x6000u,0x5000u}) && ops.words.at(0x705cu)==0x40000000u);
  check(ops.words.at(0x4000u)==0x9000u && ops.words.at(0x9000u)==0x6110u && ops.words.at(0x9004u)==0x9010u);
  check(ops.words.at(0x9010u)==0x6100u && ops.words.at(0x9014u)==0x9000u && ops.words.at(0x1050u)==0x8010u);
  ops.words=initial;ops.words[0x3008u]=0x100u;ops.freed.clear();ops.next=0x9000u;
  DispatchOriginalTrackRanges(0x2000u,0x3000u,0x4000u,0x1050u,1u,1.f,ops);
  check(ops.freed.empty() && ops.words.at(0x4000u)==0x5000u && ops.words.at(0x705cu)==0xbf800000u);
}
