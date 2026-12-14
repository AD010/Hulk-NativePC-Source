#pragma once
#include "eor_spirv_literal_string.h"
#include <initializer_list>
// Post-filter Xenos piecewise gamma conversion for exactly the sampled source
// components whose independent TextureSign fields request PWL conversion.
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
inline std::vector<uint32_t> LowerOriginalCubeGamma(std::span<const uint32_t> src,uint64_t gamma_components_per_slot) {
  if(!gamma_components_per_slot)return {src.begin(),src.end()};
  auto fail=[](){throw std::invalid_argument("Unsupported original RGB gamma SPIR-V ABI");};
  if(src.size()<5 || src[0]!=0x07230203u || !src[3] || src[3]>0x1000000u)fail();
  std::map<uint32_t,uint32_t> cubes,loads,sampled,extracted_images,vector_types;
  uint32_t fp=0,boolean=0,glsl=0;size_t function=0,memory_model=0;uint16_t declared=0;uint64_t handled=0;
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
  uint16_t requested_slots=0;
  for(unsigned slot=0;slot<16u;++slot) {
    if(((gamma_components_per_slot>>(slot*4u))&0x0fu)!=0u)
      requested_slots=static_cast<uint16_t>(requested_slots|(1u<<slot));
  }
  if(!fp || !function || !memory_model || memory_model>=function ||
     (requested_slots&static_cast<uint16_t>(~declared)))fail();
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
    bool gamma=false;uint32_t slot=0;uint8_t component_mask=0;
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
          slot=c->second;
          component_mask=static_cast<uint8_t>((gamma_components_per_slot>>(slot*4u))&0x0fu);
          gamma=component_mask!=0u;
        }
      }
    }
    if(!gamma){out.insert(out.end(),w.begin(),w.end());continue;}
    handled|=uint64_t{component_mask}<<(slot*4u);
    if(op==105) {
      if(n!=5 || !sampled.contains(w[3]))fail();
      out.insert(out.end(),w.begin(),w.end());continue;
    }
    if((op!=87 && op!=88) || !vector_types.contains(w[1]) || vector_types.at(w[1])!=fp)fail();
    const uint32_t raw=next++,type=w[1],original=w[2];
    auto start=out.size();out.insert(out.end(),w.begin(),w.end());out[start+2]=raw;
    uint32_t components[4]{};
    for(unsigned c=0;c<4;++c) {
      const uint32_t val=next++;
      emit(81,{fp,val,raw,c});
      // The sign applies to the source data channel before any later shader
      // swizzle. Preserve unsigned/signed/biased channels byte-for-byte here.
      if(!(component_mask&(1u<<c))) {
        components[c]=val;
        continue;
      }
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
  if(handled!=gamma_components_per_slot)fail();
  out[3]=next;
  return out;
}
// CPU reference for Xenos k_8_8_8_8_GAMMA render-target conversion.
// This is the forward transfer (linear shader output -> stored gamma bytes),
// distinct from OriginalXenosGammaToLinearReference used for texture fetches.
// Coefficients and branch points follow Xenia's LinearToPWLGamma.
inline float OriginalLinearToXenosGammaReference(float linear) noexcept {
  if(!(linear>0.0f))linear=0.0f;
  else if(linear>1.0f)linear=1.0f;
  float scale=1023.0f,offset=0.0f;
  if(linear>=64.0f/1023.0f){scale=1023.0f/2.0f;offset=32.0f/255.0f;}
  if(linear>=128.0f/1023.0f){scale=1023.0f/4.0f;offset=64.0f/255.0f;}
  if(linear>=512.0f/1023.0f){scale=1023.0f/8.0f;offset=128.0f/255.0f;}
  return std::trunc(linear*scale)/255.0f+offset;
}

// Convert only the RGB components stored to outputs whose Xenos
// RB_COLOR_INFO format is k_8_8_8_8_GAMMA (format 1). Alpha is preserved.
// Output locations are SPIR-V Location decorations, matching SV_TargetN.
// Only full float4 output stores are accepted; component-pointer writes or
// calls that escape an output pointer fail closed rather than bypassing gamma.
inline std::vector<uint32_t> LowerOriginalRenderTargetGamma(
    std::span<const uint32_t> src,uint8_t target_mask) {
  if(!target_mask)return {src.begin(),src.end()};
  auto fail=[](){throw std::invalid_argument("Unsupported original Xenos gamma render-target SPIR-V ABI");};
  if((target_mask&~0x0fu) || src.size()<5 || src[0]!=0x07230203u ||
     !src[3] || src[3]>0x1000000u)fail();

  struct PointerType {uint32_t storage=0,pointee=0;};
  std::map<uint32_t,PointerType> pointers;
  std::map<uint32_t,std::pair<uint32_t,uint32_t>> variables;
  std::map<uint32_t,uint32_t> vector4_components,locations;
  uint32_t fp=0,boolean=0,glsl=0;
  size_t memory_model=0,function=0;

  for(size_t i=5;i<src.size();) {
    const uint32_t count=src[i]>>16u,op=src[i]&65535u;
    if(!count || count>src.size()-i)fail();
    const auto w=src.subspan(i,count);
    if(op==11u) {
      if(count<3u)fail();
      const auto name=DecodeTerminalSpirvString(w.subspan(2));
      if(!name)fail();
      if(*name=="GLSL.std.450")glsl=w[1];
    } else if(op==14u && count==3u) {
      if(memory_model)fail();
      memory_model=i;
    } else if(op==20u && count==2u) {
      boolean=w[1];
    } else if(op==22u && count==3u && w[2]==32u) {
      if(fp && fp!=w[1])fail();
      fp=w[1];
    } else if(op==23u && count==4u && w[3]==4u) {
      vector4_components[w[1]]=w[2];
    } else if(op==32u && count==4u) {
      pointers[w[1]]={w[2],w[3]};
    } else if(op==59u && count>=4u && w[3]==3u) {
      variables[w[2]]={w[1],w[3]};
    } else if(op==71u && count==4u && w[2]==30u) {
      if(locations.contains(w[1]) && locations.at(w[1])!=w[3])fail();
      locations[w[1]]=w[3];
    } else if(op==54u && !function) {
      function=i;
    }
    i+=count;
  }
  if(!fp || !function || !memory_model || memory_model>=function)fail();

  // Validate the exact Output variable -> Output pointer -> float4 chain.
  std::map<uint32_t,uint32_t> gamma_outputs; // variable ID -> location
  std::map<uint32_t,uint32_t> output_locations; // location -> variable ID
  for(const auto& [id,variable]:variables) {
    const auto location=locations.find(id);
    if(location==locations.end() || location->second>=4u ||
       !(target_mask&(1u<<location->second)))continue;
    const auto pointer=pointers.find(variable.first);
    if(pointer==pointers.end() || pointer->second.storage!=3u)fail();
    const auto vector=vector4_components.find(pointer->second.pointee);
    if(vector==vector4_components.end() || vector->second!=fp)fail();
    if(output_locations.contains(location->second))fail();
    gamma_outputs.emplace(id,location->second);
    output_locations.emplace(location->second,id);
  }

  std::vector<uint32_t> out(src.begin(),src.begin()+memory_model);
  uint32_t next=src[3];
  auto emit=[&](uint32_t op,std::initializer_list<uint32_t> args) {
    out.push_back((uint32_t(args.size()+1u)<<16u)|op);
    out.insert(out.end(),args.begin(),args.end());
  };
  if(!glsl) {
    glsl=next++;
    emit(11u,{glsl,0x4c534c47u,0x6474732eu,0x3035342eu,0u});
  }
  out.insert(out.end(),src.begin()+memory_model,src.begin()+function);
  if(!boolean) {
    boolean=next++;
    emit(20u,{boolean});
  }
  auto constant=[&](float value) {
    const uint32_t id=next++;
    emit(43u,{fp,id,std::bit_cast<uint32_t>(value)});
    return id;
  };
  const uint32_t zero=constant(0.0f),one=constant(1.0f);
  const uint32_t t64=constant(64.0f/1023.0f);
  const uint32_t t128=constant(128.0f/1023.0f);
  const uint32_t t512=constant(512.0f/1023.0f);
  const uint32_t scale1=constant(1023.0f);
  const uint32_t scale2=constant(1023.0f/2.0f);
  const uint32_t scale4=constant(1023.0f/4.0f);
  const uint32_t scale8=constant(1023.0f/8.0f);
  const uint32_t offset32=constant(32.0f/255.0f);
  const uint32_t offset64=constant(64.0f/255.0f);
  const uint32_t offset128=constant(128.0f/255.0f);
  const uint32_t inv255=constant(1.0f/255.0f);
  auto binary=[&](uint32_t op,uint32_t type,uint32_t a,uint32_t b) {
    const uint32_t id=next++;
    emit(op,{type,id,a,b});
    return id;
  };
  auto select=[&](uint32_t condition,uint32_t yes,uint32_t no) {
    const uint32_t id=next++;
    emit(169u,{fp,id,condition,yes,no});
    return id;
  };
  auto convert=[&](uint32_t input) {
    const uint32_t clamped=next++;
    emit(12u,{fp,clamped,glsl,43u,input,zero,one}); // GLSL.std.450 FClamp
    const uint32_t ge64=next++,ge128=next++,ge512=next++;
    emit(190u,{boolean,ge64,clamped,t64});
    emit(190u,{boolean,ge128,clamped,t128});
    emit(190u,{boolean,ge512,clamped,t512});
    const uint32_t scale=select(ge512,scale8,select(ge128,scale4,select(ge64,scale2,scale1)));
    const uint32_t offset=select(ge512,offset128,select(ge128,offset64,select(ge64,offset32,zero)));
    const uint32_t scaled=binary(133u,fp,clamped,scale); // OpFMul
    const uint32_t truncated=next++;
    emit(12u,{fp,truncated,glsl,3u,scaled}); // GLSL.std.450 Trunc
    return binary(129u,fp,binary(133u,fp,truncated,inv255),offset); // OpFAdd
  };

  std::map<uint32_t,uint32_t> derived_output_pointers;
  uint32_t transformed_stores=0;
  for(size_t i=function;i<src.size();) {
    const uint32_t count=src[i]>>16u,op=src[i]&65535u;
    if(!count || count>src.size()-i)fail();
    const auto w=src.subspan(i,count);
    i+=count;

    // Do not silently leave a partial component store in encoded space.
    if((op==65u || op==66u || op==67u || op==68u || op==69u || op==70u) && count>=4u) {
      if(gamma_outputs.contains(w[3]) || derived_output_pointers.contains(w[3]))fail();
      out.insert(out.end(),w.begin(),w.end());
      continue;
    }
    if(op==83u && count==4u &&
       (gamma_outputs.contains(w[3]) || derived_output_pointers.contains(w[3])))fail();
    if(op==57u && count>=4u) {
      for(size_t arg=4u;arg<count;++arg)
        if(gamma_outputs.contains(w[arg]) || derived_output_pointers.contains(w[arg]))fail();
    }
    if((op==63u || op==64u) && count>=3u &&
       (gamma_outputs.contains(w[1]) || derived_output_pointers.contains(w[1])))fail();

    if(op==62u && count>=3u && gamma_outputs.contains(w[1])) {
      const uint32_t vector_type=pointers.at(variables.at(w[1]).first).pointee;
      const uint32_t original=w[2];
      uint32_t components[4]{};
      for(uint32_t component=0;component<4u;++component) {
        components[component]=next++;
        emit(81u,{fp,components[component],original,component});
      }
      components[0]=convert(components[0]);
      components[1]=convert(components[1]);
      components[2]=convert(components[2]);
      const uint32_t encoded=next++;
      emit(80u,{vector_type,encoded,components[0],components[1],components[2],components[3]});
      out.push_back((count<<16u)|62u);
      out.push_back(w[1]);
      out.push_back(encoded);
      out.insert(out.end(),w.begin()+3,w.end());
      ++transformed_stores;
      continue;
    }
    out.insert(out.end(),w.begin(),w.end());
  }
  if(!transformed_stores) {
    // No direct color store means that this shader does not produce a
    // gamma-encoded target in this module. Preserve the validated original.
    return {src.begin(),src.end()};
  }
  out[3]=next;
  return out;
}

}
