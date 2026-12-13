#pragma once
#include <bit>
#include <cstdint>
#include <initializer_list>
#include <vector>

namespace hulk::eor::gpu {

// Native final-output conversion for Xenos k_8_8_8_8_GAMMA surfaces.
// Scene storage remains linear RGBA16_UNORM so fixed-function blending is
// correct. This one-to-one fullscreen pass encodes RGB only when the
// completed scene is copied to an ordinary 8-bit Windows presentation image.
// Alpha is copied unchanged. It uses an immutable SPIR-V module; no runtime
// GLSL/HLSL compiler is required.
inline std::vector<uint32_t> BuildNativeXenosGammaPresentSpirv(
    int32_t source_delta_x=0,int32_t source_delta_y=0,uint32_t source_samples=1u) {
  std::vector<uint32_t> w{0x07230203u,0x00010000u,0u,0u,0u};
  uint32_t next=1;
  const auto id=[&] {return next++;};
  const auto emit=[&](uint32_t op,std::initializer_list<uint32_t> a) {
    w.push_back((uint32_t(a.size()+1u)<<16u)|op);
    w.insert(w.end(),a.begin(),a.end());
  };
  const auto result=[&](uint32_t op,uint32_t type,std::initializer_list<uint32_t> a) {
    const auto n=id();
    w.push_back((uint32_t(a.size()+3u)<<16u)|op);
    w.push_back(type);w.push_back(n);
    w.insert(w.end(),a.begin(),a.end());
    return n;
  };

  const auto main=id(),glsl=id();
  const auto type_void=id(),type_bool=id(),type_float=id(),type_float2=id(),
      type_float4=id(),type_int=id(),type_int2=id(),type_image=id(),
      ptr_image=id(),ptr_input=id(),ptr_output=id(),type_function=id();
  const auto source=id(),frag_coord=id(),output=id();

  emit(17,{1u}); // Shader capability.
  emit(11,{glsl,0x4c534c47u,0x6474732eu,0x3035342eu,0u}); // GLSL.std.450.
  emit(14,{0u,1u}); // Logical GLSL450 memory model.
  emit(15,{4u,main,0x6e69616du,0u,frag_coord,output}); // Fragment main.
  emit(16,{main,7u}); // OriginUpperLeft.
  emit(5,{source,0x72756f53u,0x00006563u}); // Source.
  emit(71,{source,34u,0u}); // DescriptorSet 0.
  emit(71,{source,33u,0u}); // Binding 0.
  emit(71,{frag_coord,11u,15u}); // BuiltIn FragCoord.
  emit(71,{output,30u,0u}); // Location 0.

  emit(19,{type_void});
  emit(20,{type_bool});
  emit(22,{type_float,32u});
  emit(23,{type_float2,type_float,2u});
  emit(23,{type_float4,type_float,4u});
  emit(21,{type_int,32u,1u});
  emit(23,{type_int2,type_int,2u});
  if(source_samples!=1u && source_samples!=2u &&
     source_samples!=4u && source_samples!=8u)return {};
  emit(25,{type_image,type_float,1u,0u,0u,source_samples>1u?1u:0u,1u,0u});
  emit(32,{ptr_image,0u,type_image});
  emit(32,{ptr_input,1u,type_float4});
  emit(32,{ptr_output,3u,type_float4});
  emit(33,{type_function,type_void});
  const auto fconst=[&](float value) {
    return result(43u,type_float,{std::bit_cast<uint32_t>(value)});
  };
  const auto zero=fconst(0.0f),one=fconst(1.0f);
  const auto t64=fconst(64.0f/1023.0f);
  const auto t128=fconst(128.0f/1023.0f);
  const auto t512=fconst(512.0f/1023.0f);
  const auto scale1=fconst(1023.0f);
  const auto scale2=fconst(1023.0f/2.0f);
  const auto scale4=fconst(1023.0f/4.0f);
  const auto scale8=fconst(1023.0f/8.0f);
  const auto offset32=fconst(32.0f/255.0f);
  const auto offset64=fconst(64.0f/255.0f);
  const auto offset128=fconst(128.0f/255.0f);
  const auto inv255=fconst(1.0f/255.0f);
  const auto iconst=[&](int32_t value) {
    return result(43u,type_int,{uint32_t(value)});
  };
  const auto lod_zero=iconst(0);
  std::vector<uint32_t> sample_indices;
  if(source_samples>1u) {
    sample_indices.reserve(source_samples);
    for(uint32_t sample=0;sample<source_samples;++sample)
      sample_indices.push_back(iconst(static_cast<int32_t>(sample)));
  }
  const auto source_delta=result(44u,type_int2,{
      iconst(source_delta_x),iconst(source_delta_y)});
  // SPIR-V module-scope constants must precede every global OpVariable and
  // OpFunction. Prebuild the MSAA averaging scalar here, not in the block.
  uint32_t sample_average_weight=0u;
  if(source_samples>1u)
    sample_average_weight=fconst(1.0f/static_cast<float>(source_samples));

  // SPIR-V module logical layout requires all constants before global
  // OpVariable declarations.
  emit(59,{ptr_image,source,0u});
  emit(59,{ptr_input,frag_coord,1u});
  emit(59,{ptr_output,output,3u});

  emit(54,{type_void,main,0u,type_function});
  emit(248,{id()});

  // Fetch the corresponding source pixel. A single-sample texture uses Lod;
  // an MSAA gamma target explicitly fetches and averages each linear sample.
  const auto frag=result(61u,type_float4,{frag_coord});
  const auto pixel_f=result(79u,type_float2,{frag,frag,0u,1u});
  const auto pixel_i=result(110u,type_int2,{pixel_f});
  const auto source_pixel=result(128u,type_int2,{pixel_i,source_delta}); // OpIAdd
  const auto image=result(61u,type_image,{source});
  uint32_t color=0;
  if(source_samples==1u) {
    color=result(95u,type_float4,{image,source_pixel,2u,lod_zero});
  } else {
    color=result(95u,type_float4,{image,source_pixel,64u,sample_indices[0]});
    for(uint32_t sample=1u;sample<source_samples;++sample) {
      const auto value=result(95u,type_float4,
          {image,source_pixel,64u,sample_indices[sample]});
      color=result(129u,type_float4,{color,value}); // OpFAdd.
    }
    color=result(142u,type_float4,{color,sample_average_weight});
  }
  const auto component=[&](uint32_t index) {
    return result(81u,type_float,{color,index});
  };
  const auto binary=[&](uint32_t op,uint32_t a,uint32_t b) {
    return result(op,type_float,{a,b});
  };
  const auto select=[&](uint32_t condition,uint32_t yes,uint32_t no) {
    return result(169u,type_float,{condition,yes,no});
  };
  const auto encode=[&](uint32_t input) {
    const auto clamped=result(12u,type_float,{glsl,43u,input,zero,one});
    const auto ge64=result(190u,type_bool,{clamped,t64});
    const auto ge128=result(190u,type_bool,{clamped,t128});
    const auto ge512=result(190u,type_bool,{clamped,t512});
    const auto scale=select(ge512,scale8,
        select(ge128,scale4,select(ge64,scale2,scale1)));
    const auto offset=select(ge512,offset128,
        select(ge128,offset64,select(ge64,offset32,zero)));
    const auto scaled=binary(133u,clamped,scale); // OpFMul.
    const auto truncated=result(12u,type_float,{glsl,3u,scaled}); // GLSL Trunc.
    return binary(129u,binary(133u,truncated,inv255),offset); // OpFAdd.
  };

  const auto red=encode(component(0u));
  const auto green=encode(component(1u));
  const auto blue=encode(component(2u));
  const auto alpha=component(3u);
  const auto encoded=result(80u,type_float4,{red,green,blue,alpha});
  emit(62,{output,encoded});
  emit(253,{});
  emit(56,{});
  w[3]=next;
  return w;
}

} // namespace hulk::eor::gpu
