#pragma once
#include "eor_anim_vector_decoder.h"
#include "eor_anim_quaternion_decoder.h"
#include <cstdlib>

inline void TestOriginalAnimationDecoders() {
  using namespace hulk::eor::shared_anim;
  const auto check=[](bool ok){if(!ok)std::abort();};
  // Four keys with nonuniform durations and zero tension. Source bits
  // intentionally cross word boundaries. Seek in both directions.
  constexpr std::array<unsigned,4> durations{0,4,18,6};
  std::array<std::uint32_t,8> vector_words{},rotation_words{};
  const auto put=[](auto& words,unsigned pos,unsigned width,std::uint32_t value){
    for(unsigned i=0;i<width;++i)if((value>>i)&1u)words[(pos+i)/32u]|=1u<<((pos+i)%32u);
  };
  const AnimationKeyLayout vector_layout{3,14,4,29,5,0,3};
  const AnimationKeyLayout rotation_layout{7,15,4,29,5,0,3};
  for(unsigned i=0;i<4;++i){
    const auto vp=vector_layout.start+vector_layout.stride*i;
    put(vector_words,vp,5,durations[i]);
    for(unsigned j=0;j<3;++j)put(vector_words,vp+5+j*3,3,i+j);
    const auto qp=rotation_layout.start+rotation_layout.stride*i;
    put(rotation_words,qp,5,durations[i]); // all quaternion keys = W=1
  }
  OriginalVectorDecoderState vector;
  const std::array<float,3> scale{1.f,2.f,4.f},bias{0.f,0.f,0.f};
  InitializeOriginalVectorDecoder(vector,vector_layout,vector_words,scale,bias,0.f);
  check(vector.interval.index==0 && vector.interval.begin==0.f && vector.interval.end==4.f);
  check((SampleOriginalVectorDecoder(vector,vector_layout,vector_words,scale,bias,0.f,0.f)==std::array<float,3>{0.f,2.f,8.f}));
  check((SampleOriginalVectorDecoder(vector,vector_layout,vector_words,scale,bias,0.f,28.f)==std::array<float,3>{3.f,8.f,20.f}));
  check(vector.interval.index==2 && vector.interval.last_frame==28.f);
  check((SampleOriginalVectorDecoder(vector,vector_layout,vector_words,scale,bias,0.f,4.f)==std::array<float,3>{1.f,4.f,12.f}));
  check((SampleOriginalVectorDecoder(vector,vector_layout,vector_words,scale,bias,0.f,22.f)==std::array<float,3>{2.f,6.f,16.f}));
  const auto middle=SampleOriginalVectorDecoder(vector,vector_layout,vector_words,scale,bias,0.f,12.f);
  check(middle[0]>1.f && middle[0]<2.f && vector.interval.last_frame==12.f);
  OriginalQuaternionDecoderState rotation;
  InitializeOriginalQuaternionDecoder(rotation,rotation_layout,rotation_words,1.f/3.f,0.f);
  for(const float frame:{0.f,28.f,1.f,17.5f,22.f,4.f,0.f}){
    check((SampleOriginalQuaternionDecoder(rotation,rotation_layout,rotation_words,1.f/3.f,0.f,frame)==AnimationQuaternion{1.f,0.f,0.f,0.f}));
    check(rotation.interval.last_frame==frame);
  }
  check((NormalizeOriginalQuaternion({0.f,0.f,0.f,0.f})==AnimationQuaternion{0.f,0.f,0.f,1.f}));
  check((OriginalQuaternionLerp({1.f,0.f,0.f,0.f},{-1.f,0.f,0.f,0.f},.5f)==AnimationQuaternion{0.f,0.f,0.f,0.f}));
  check((OriginalQuaternionNlerp({1.f,0.f,0.f,0.f},{-1.f,0.f,0.f,0.f},.5f)==AnimationQuaternion{0.f,0.f,0.f,1.f}));
  bool rejected=false;
  try{SampleOriginalVectorDecoder(vector,vector_layout,vector_words,scale,bias,0.f,29.f);}catch(const std::out_of_range&){rejected=true;}
  check(rejected);
  rejected=false;
  try{InitializeOriginalQuaternionDecoder(rotation,rotation_layout,std::span<const std::uint32_t>{rotation_words.data(),1},1.f/3.f,0.f);}catch(const std::out_of_range&){rejected=true;}
  check(rejected);
}
