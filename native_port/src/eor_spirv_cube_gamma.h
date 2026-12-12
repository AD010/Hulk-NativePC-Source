#pragma once
#include "eor_spirv_literal_string.h"
#include <initializer_list>
// Post-filter original RGBA piecewise gamma conversion, specialized by authenticated live image slots.
// The original bank remains immutable. No texture re-encoding or sRGB approximation.
#include <bit>
#include <cmath>
#include <cstdint>
#include <map>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>
namespace hulk::eor::aot {
// CPU reference for the Xbox 360 Xenos piecewise gamma-to-linear transfer.
// Segment coefficients follow PWLGammaToLinear in Xenia's xenos.cc:
// scale = {1,2,4,8}/1024 and offsets = {0,-64,-256,-1024}.
struct OriginalXenosGammaSegment {
  float multiplier;
  float offset;
};
inline constexpr OriginalXenosGammaSegment OriginalXenosGammaSegmentFor(
    float gamma) noexcept {
  if(gamma>=192.0f/255.0f)return {8.0f,-1024.0f};
  if(gamma>=96.0f/255.0f)return {4.0f,-256.0f};
  if(gamma>=64.0f/255.0f)return {2.0f,-64.0f};
  return {1.0f,0.0f};
}
inline float OriginalXenosGammaToLinearReference(float gamma) noexcept {
  // Match Xenia's saturate behavior for finite inputs and flush NaN to zero.
  if(!(gamma>0.0f))gamma=0.0f;
  else if(gamma>1.0f)gamma=1.0f;
  const auto segment=OriginalXenosGammaSegmentFor(gamma);
  float linear=gamma*(255.0f*segment.multiplier)+segment.offset;
  linear+=std::trunc(linear*(segment.multiplier/1024.0f));
  return linear/1023.0f;
}
inline std::vector<uint32_t> LowerOriginalCubeGamma(std::span<const uint32_t> src,uint16_t mask) {
  if(!mask)return {src.begin(),src.end()};
  auto fail=[](){throw std::invalid_argument("Unsupported original RGBA gamma SPIR-V ABI");};
  if(src.size()<5 || src[0]!=0x07230203u || !src[3] || src[3]>0x1000000u)fail();
  std::map<uint32_t,uint32_t> cubes,loads,sampled,extracted_images,vector_types;
  uint32_t fp=0,boolean=0,glsl=0;size_t function=0,memory_model=0;uint16_t declared=0,handled=0;
  for(size_t i=5;i<src.size();) {
    const uint32_t n=src[i]>>16,op=src[i]&65535u;if(!n || n>src.size()-i)fail();
    auto w=src.subspan(i,n);
    if(op==5 || op==11){
      if(n<3)fail();
      const auto literal=DecodeTerminalSpirvString(w.subspan(2));
      if(!literal)fail();
      if(op==11) {if(*literal=="GLSL.std.450")glsl=w[1];}
      else {
      const auto& s=*literal;
      for(const std::string_view prefix:{"HulkTextureCube_s","HulkTexture2D_s","HulkTexture1D_s"}) {
        if(!s.starts_with(prefix))continue;
        const auto suffix=s.substr(prefix.size());
        if(suffix.empty() || suffix.size()>2 || suffix.find_first_not_of("0123456789")!=std::string::npos)fail();
        const unsigned slot=std::stoul(suffix);if(slot>=16)fail();
        cubes[w[1]]=slot;declared|=uint16_t(1u<<slot);break;
      }
    }}
    else if(op==14 && n==3){if(memory_model)fail();memory_model=i;}
    else if(op==20 && n==2)boolean=w[1];
    else if(op==22 && n==3 && w[2]==32)fp=w[1];
    else if(op==23 && n==4 && w[3]==4)vector_types[w[1]]=w[2];
    else if(op==54 && !function)function=i;
    else if(op==61 && n>=4)loads[w[2]]=w[3];
    else if(op==86 && n==5)sampled[w[2]]=w[3];
    else if(op==100 && n==4)extracted_images[w[2]]=w[3];
    i+=n;
  }
  if(!fp || !function || !memory_model || memory_model>=function || (mask&~declared))fail();
  // A simple texture-only fragment shader may not already contain a
  // Boolean type or GLSL extended-instruction import. Gamma lowering
  // owns these new declarations; do not reject otherwise valid UI/world
  // shaders merely because DXC optimized away all prior comparisons.
  std::vector<uint32_t> out(src.begin(),src.begin()+memory_model);uint32_t next=src[3];
  auto emit=[&](uint32_t op,std::initializer_list<uint32_t> args){out.push_back(uint32_t((args.size()+1)<<16)|op);out.insert(out.end(),args);};
  if(!glsl){glsl=next++;emit(11,{glsl,0x4c534c47u,0x6474732eu,0x3035342eu,0u});}
  out.insert(out.end(),src.begin()+memory_model,src.begin()+function);
  if(!boolean){boolean=next++;emit(20,{boolean});}
  auto constant=[&](float v){uint32_t id=next++;emit(43,{fp,id,std::bit_cast<uint32_t>(v)});return id;};
  const auto zero=constant(0),one=constant(1),c255=constant(255),c64=constant(64),c96=constant(96),c192=constant(192),two=constant(2),four=constant(4),eight=constant(8),negative64=constant(-64),negative256=constant(-256),negative1024=constant(-1024),inv1024=constant(1.f/1024),inv1023=constant(1.f/1023);
  auto binary=[&](uint32_t op,uint32_t type,uint32_t a,uint32_t b){uint32_t id=next++;emit(op,{type,id,a,b});return id;};
  auto select=[&](uint32_t cond,uint32_t a,uint32_t b){uint32_t id=next++;emit(169,{fp,id,cond,a,b});return id;};
  for(size_t i=function;i<src.size();) {
    const auto n=src[i]>>16,op=src[i]&65535u;auto w=src.subspan(i,n);i+=n;
    bool gamma=false;uint32_t slot=0;
    // An OpImageQueryLod (105) returns LOD, not sampled colors. It is
    // used by the original getCompTexLOD adapter and needs no RGB decode.
    // Track direct image reads too: do not silently ignore an unsupported
    // color fetch from a slot that also has a supported sample.
    if(((op>=87 && op<=98) || op==105) && n>=4) {
      uint32_t image=w[3];
      if(const auto e=extracted_images.find(image);e!=extracted_images.end())image=e->second;
      if(const auto s=sampled.find(image);s!=sampled.end())image=s->second;
      if(const auto l=loads.find(image);l!=loads.end()) {
        if(const auto c=cubes.find(l->second);c!=cubes.end()) {
          slot=c->second;gamma=(mask&(1u<<slot))!=0;
        }
      }
    }
    if(!gamma){out.insert(out.end(),w.begin(),w.end());continue;}
    handled|=uint16_t(1u<<slot);
    if(op==105) {
      if(n!=5 || !sampled.contains(w[3]))fail();
      out.insert(out.end(),w.begin(),w.end());continue;
    }
    if((op!=87 && op!=88) || !vector_types.contains(w[1]) || vector_types.at(w[1])!=fp)fail();
    const uint32_t raw=next++,type=w[1],original=w[2];
    auto start=out.size();out.insert(out.end(),w.begin(),w.end());out[start+2]=raw;
    uint32_t components[4]{};
    // Xenos fetch signs are per RGBA component. The live 0xFE gamma
    // signature authenticates all four lanes, and Xenos applies the PWL
    // conversion to every sampled lane that the shader consumes. Alpha is
    // not exempt: leaving it encoded changes alpha-test/blend coverage.
    for(unsigned c=0;c<4;++c){
      const uint32_t val=next++;
      emit(81,{fp,val,raw,c});
      uint32_t clamp=next++;emit(12,{fp,clamp,glsl,43,val,zero,one});
      const auto x=binary(133,fp,clamp,c255);
      // Xenos selects the higher segment at the exact 64/96/192 byte
      // thresholds. Its offsets are negative; the truncation correction
      // is added to the piecewise-linear value (not subtracted).
      const auto p=binary(190,boolean,x,c64),q=binary(190,boolean,x,c96),r=binary(190,boolean,x,c192);
      const auto mul=select(r,eight,select(q,four,select(p,two,one)));
      const auto offset=select(r,negative1024,select(q,negative256,select(p,negative64,zero)));
      const auto lin=binary(129,fp,binary(133,fp,x,mul),offset);
      const auto frac=binary(133,fp,binary(133,fp,lin,mul),inv1024);
      const uint32_t truncated=next++;emit(12,{fp,truncated,glsl,3,frac});
      components[c]=binary(133,fp,binary(129,fp,lin,truncated),inv1023);
    }
    emit(80,{type,original,components[0],components[1],components[2],components[3]});
  }
  if(handled!=mask)fail();
  out[3]=next;
  return out;
}
}
