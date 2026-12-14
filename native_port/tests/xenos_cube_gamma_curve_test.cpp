#include "../src/eor_spirv_cube_gamma.h"
#include "../src/eor_original_resolved_gamma.h"
#include "../src/eor_original_scalar_fetch_signs.h"
#include "../src/eor_native_xenos_gamma_present.h"
#include "../src/eor_xenos_gamma_target_caps.h"
#include <array>
#include <cassert>
#include <cmath>
#include <limits>
#include <initializer_list>
#include <vector>


namespace {
void EmitSpirv(std::vector<uint32_t>& words,uint16_t opcode,
               std::initializer_list<uint32_t> operands) {
  words.push_back((uint32_t(operands.size()+1u)<<16u)|opcode);
  words.insert(words.end(),operands.begin(),operands.end());
}
std::vector<uint32_t> MinimalGammaTextureShader() {
  std::vector<uint32_t> words{0x07230203u,0x00010000u,0u,32u,0u};
  EmitSpirv(words,17u,{1u});                         // Shader capability.
  EmitSpirv(words,14u,{0u,1u});                     // Logical GLSL450.
  words.push_back((6u<<16u)|15u);                  // Fragment entry point.
  words.push_back(4u);words.push_back(17u);         // Fragment, main ID.
  words.push_back(0x6e69616du);words.push_back(0u);// "main".
  words.push_back(11u);                             // Output interface.
  EmitSpirv(words,16u,{17u,7u});                   // OriginUpperLeft.
  EmitSpirv(words,71u,{11u,30u,0u});               // Output Location 0.
  EmitSpirv(words,71u,{12u,34u,0u});               // Image DescriptorSet 0.
  EmitSpirv(words,71u,{12u,33u,0u});               // Image Binding 0.
  EmitSpirv(words,71u,{13u,34u,0u});               // Sampler DescriptorSet 0.
  EmitSpirv(words,71u,{13u,33u,1u});               // Sampler Binding 1.
  // Exact scalar resource name consumed by LowerOriginalCubeGamma.
  words.push_back((7u<<16u)|5u);words.push_back(12u);
  words.push_back(0x6b6c7548u); // "Hulk".
  words.push_back(0x74786554u); // "Text".
  words.push_back(0x32657275u); // "ure2".
  words.push_back(0x30735f44u); // "D_s0".
  words.push_back(0u);          // NUL terminator.
  EmitSpirv(words,19u,{1u});                        // void.
  EmitSpirv(words,22u,{2u,32u});                  // float.
  EmitSpirv(words,23u,{3u,2u,2u});                // float2.
  EmitSpirv(words,23u,{4u,2u,4u});                // float4.
  EmitSpirv(words,25u,{5u,2u,1u,0u,0u,0u,1u,0u}); // sampled 2D image.
  EmitSpirv(words,26u,{6u});                       // sampler.
  EmitSpirv(words,27u,{7u,5u});                    // sampled image.
  EmitSpirv(words,32u,{8u,0u,5u});                // UniformConstant image*.
  EmitSpirv(words,32u,{9u,0u,6u});                // UniformConstant sampler*.
  EmitSpirv(words,32u,{10u,3u,4u});               // Output float4*.
  EmitSpirv(words,33u,{14u,1u});                  // void().
  EmitSpirv(words,59u,{10u,11u,3u});              // output variable.
  EmitSpirv(words,59u,{8u,12u,0u});               // image variable.
  EmitSpirv(words,59u,{9u,13u,0u});               // sampler variable.
  EmitSpirv(words,43u,{2u,15u,std::bit_cast<uint32_t>(0.5f)});
  EmitSpirv(words,44u,{3u,16u,15u,15u});          // UV=(0.5,0.5).
  EmitSpirv(words,54u,{1u,17u,0u,14u});           // main.
  EmitSpirv(words,248u,{18u});                     // label.
  EmitSpirv(words,61u,{5u,19u,12u});              // load image.
  EmitSpirv(words,61u,{6u,20u,13u});              // load sampler.
  EmitSpirv(words,86u,{7u,21u,19u,20u});          // OpSampledImage.
  EmitSpirv(words,87u,{4u,22u,21u,16u});          // OpImageSampleImplicitLod.
  EmitSpirv(words,62u,{11u,22u});                 // store full RGBA.
  EmitSpirv(words,253u,{});                       // return.
  EmitSpirv(words,56u,{});                        // function end.
  return words;
}
std::vector<uint32_t> MinimalGammaTargetShader() {
  std::vector<uint32_t> words{0x07230203u,0x00010000u,0u,14u,0u};
  EmitSpirv(words,17u,{1u});                         // Shader capability
  EmitSpirv(words,14u,{0u,1u});                     // Logical GLSL450 memory model
  EmitSpirv(words,15u,{4u,12u,0x6e69616du,0u,6u}); // Fragment main, output interface
  EmitSpirv(words,16u,{12u,7u});                    // OriginUpperLeft
  EmitSpirv(words,71u,{6u,30u,0u});                 // Location 0
  EmitSpirv(words,19u,{1u});                        // void
  EmitSpirv(words,22u,{2u,32u});                    // float
  EmitSpirv(words,23u,{3u,2u,4u});                  // float4
  EmitSpirv(words,32u,{4u,3u,3u});                  // Output pointer to float4
  EmitSpirv(words,33u,{5u,1u});                     // void()
  EmitSpirv(words,59u,{4u,6u,3u});                  // output variable
  EmitSpirv(words,43u,{2u,7u,std::bit_cast<uint32_t>(0.25f)});
  EmitSpirv(words,43u,{2u,8u,std::bit_cast<uint32_t>(0.50f)});
  EmitSpirv(words,43u,{2u,9u,std::bit_cast<uint32_t>(0.75f)});
  EmitSpirv(words,43u,{2u,10u,std::bit_cast<uint32_t>(0.40f)});
  EmitSpirv(words,44u,{3u,11u,7u,8u,9u,10u});       // RGBA output value
  EmitSpirv(words,54u,{1u,12u,0u,5u});              // main
  EmitSpirv(words,248u,{13u});                      // label
  EmitSpirv(words,62u,{6u,11u});                    // store SV_Target0
  EmitSpirv(words,253u,{});                         // return
  EmitSpirv(words,56u,{});                          // function end
  return words;
}
}

int main() {
  // The exact scalar binding fixture proves only source channels marked gamma
  // are decoded, while unsigned W/alpha remains unchanged.
  using hulk::eor::gpu::OriginalXenosGammaComponentMask;
  assert(OriginalXenosGammaComponentMask(0x00000002u)==0x0u);
  assert(OriginalXenosGammaComponentMask(0x000000FEu)==0x7u);
  assert(OriginalXenosGammaComponentMask(0x000003FEu)==0x0fu);
  const auto gamma_texture=MinimalGammaTextureShader();
  // USA 0xFE: RGB gamma, W/alpha unsigned.
  const auto lowered_texture=hulk::eor::aot::LowerOriginalCubeGamma(gamma_texture,0x7u);
  uint32_t sampled_raw=0u,raw_alpha=0u,lowered_alpha=0u;
  uint32_t sample_clamps=0u,sample_truncs=0u,sample_compares=0u;
  for(size_t i=5;i<lowered_texture.size();) {
    const uint32_t count=lowered_texture[i]>>16u,op=lowered_texture[i]&65535u;
    assert(count && count<=lowered_texture.size()-i);
    if(op==87u && count==5u)sampled_raw=lowered_texture[i+2u];
    else if(op==81u && count==5u && lowered_texture[i+4u]==3u &&
            lowered_texture[i+3u]==sampled_raw)raw_alpha=lowered_texture[i+2u];
    else if(op==12u && count>=6u) {
      if(lowered_texture[i+4u]==43u)++sample_clamps;
      if(lowered_texture[i+4u]==3u)++sample_truncs;
    } else if(op==190u)++sample_compares;
    else if(op==80u && count==7u && lowered_texture[i+1u]==4u)
      lowered_alpha=lowered_texture[i+6u];
    i+=count;
  }
  assert(sampled_raw && raw_alpha && lowered_alpha);
  assert(lowered_alpha==raw_alpha);
  assert(sample_clamps==3u && sample_truncs==3u && sample_compares==9u);

  // A separate all-gamma fetch variant must still decode W/alpha.
  const auto all_gamma=hulk::eor::aot::LowerOriginalCubeGamma(gamma_texture,0x0fu);
  uint32_t all_gamma_raw_alpha=0u,all_gamma_lowered_alpha=0u;
  uint32_t all_gamma_clamps=0u,all_gamma_truncs=0u,all_gamma_compares=0u;
  uint32_t all_gamma_raw_sample=0u;
  for(size_t i=5;i<all_gamma.size();) {
    const uint32_t count=all_gamma[i]>>16u,op=all_gamma[i]&65535u;
    assert(count && count<=all_gamma.size()-i);
    if(op==87u && count==5u)all_gamma_raw_sample=all_gamma[i+2u];
    else if(op==81u && count==5u && all_gamma[i+4u]==3u &&
            all_gamma[i+3u]==all_gamma_raw_sample)all_gamma_raw_alpha=all_gamma[i+2u];
    else if(op==12u && count>=6u) {
      if(all_gamma[i+4u]==43u)++all_gamma_clamps;
      if(all_gamma[i+4u]==3u)++all_gamma_truncs;
    } else if(op==190u)++all_gamma_compares;
    else if(op==80u && count==7u && all_gamma[i+1u]==4u)
      all_gamma_lowered_alpha=all_gamma[i+6u];
    i+=count;
  }
  assert(all_gamma_raw_alpha && all_gamma_lowered_alpha);
  assert(all_gamma_lowered_alpha!=all_gamma_raw_alpha);
  assert(all_gamma_clamps==4u && all_gamma_truncs==4u && all_gamma_compares==12u);

  // A format-1 source is Resolve-encoded into PWL RGBA8. Only a live gamma
  // TFETCH (sign 0xFE) requests inverse PWL conversion. Non-gamma and depth
  // Resolve paths retain the existing unsigned linear contract.
  using hulk::eor::gpu::OriginalResolvedFetchUsesPwlGamma;
  using hulk::eor::gpu::OriginalResolvedFetchColorSpaceSupported;
  assert(OriginalResolvedFetchColorSpaceSupported(false,0x00000002u));
  assert(!OriginalResolvedFetchColorSpaceSupported(false,0x000000FEu));
  assert(OriginalResolvedFetchColorSpaceSupported(true,0x00000002u));
  assert(OriginalResolvedFetchColorSpaceSupported(true,0x000000FEu));
  assert(!OriginalResolvedFetchUsesPwlGamma(false,0x000000FEu));
  assert(OriginalResolvedFetchUsesPwlGamma(true,0x000000FEu));
  assert(!OriginalResolvedFetchUsesPwlGamma(true,0x00000002u));

  // Physical-device capability selection must independently require blending,
  // sampled usage, combined image usage support and each actual MSAA count.
  using hulk::eor::gpu::XenosGammaTargetCapabilities;
  using hulk::eor::gpu::SupportsXenosGammaTarget;
  const XenosGammaTargetCapabilities full_gamma_caps{true,true,true,true,1u|2u|4u|8u};
  for(const uint32_t samples:std::array<uint32_t,4>{1u,2u,4u,8u})
    assert(SupportsXenosGammaTarget(full_gamma_caps,samples));
  assert(!SupportsXenosGammaTarget(full_gamma_caps,16u));
  auto no_blend=full_gamma_caps;no_blend.color_attachment_blend=false;
  assert(!SupportsXenosGammaTarget(no_blend,1u));
  auto no_color=full_gamma_caps;no_color.color_attachment=false;
  assert(!SupportsXenosGammaTarget(no_color,1u));
  auto no_sample=full_gamma_caps;no_sample.sampled_image=false;
  assert(!SupportsXenosGammaTarget(no_sample,1u));
  auto no_usage=full_gamma_caps;no_usage.required_image_usage=false;
  assert(!SupportsXenosGammaTarget(no_usage,1u));
  auto no_four=full_gamma_caps;no_four.sample_counts=1u|2u;
  assert(SupportsXenosGammaTarget(no_four,2u));
  assert(!SupportsXenosGammaTarget(no_four,4u));

  using hulk::eor::aot::OriginalXenosGammaToLinearReference;
  const auto close=[](float a,float b,float tolerance=1.0e-7f) {
    return std::fabs(a-b)<=tolerance;
  };

  // Select the correct segment at each threshold; quantization may leave a
  // small step at the upper boundary, but it must remain bounded.
  assert(close(OriginalXenosGammaToLinearReference(0.0f),0.0f));
  assert(close(OriginalXenosGammaToLinearReference(1.0f),1.0f));
  assert(close(OriginalXenosGammaToLinearReference(64.0f/255.0f),64.0f/1023.0f));
  assert(close(OriginalXenosGammaToLinearReference(96.0f/255.0f),128.0f/1023.0f));
  assert(close(OriginalXenosGammaToLinearReference(192.0f/255.0f),516.0f/1023.0f));
  for(const float edge:std::array<float,3>{64.0f/255.0f,96.0f/255.0f,192.0f/255.0f}) {
    const float below=std::nextafter(edge,0.0f);
    const float at=OriginalXenosGammaToLinearReference(edge);
    const float before=OriginalXenosGammaToLinearReference(below);
    assert(before<=at);
    assert(at-before<0.0031f);
  }

  // Exhaustively check every source byte: output must remain bounded and
  // monotonic, with no range violation or non-monotonic boundary step.
  float previous=-1.0f;
  for(unsigned code=0;code<=255;++code) {
    const float gamma=static_cast<float>(code)/255.0f;
    const float linear=OriginalXenosGammaToLinearReference(gamma);
    assert(std::isfinite(linear));
    assert(linear>=0.0f && linear<=1.0f);
    assert(linear>=previous);
    previous=linear;
  }
  assert(close(OriginalXenosGammaToLinearReference(-1.0f),0.0f));
  assert(close(OriginalXenosGammaToLinearReference(2.0f),1.0f));
  assert(close(OriginalXenosGammaToLinearReference(
      std::numeric_limits<float>::quiet_NaN()),0.0f));

  // The reverse transfer belongs to Xenos gamma render-target format 1,
  // not to standard sRGB. Verify every 10-bit linear input code is bounded
  // and monotonic through all three hardware segment transitions.
  using hulk::eor::aot::OriginalLinearToXenosGammaReference;
  assert(close(OriginalLinearToXenosGammaReference(0.0f),0.0f));
  assert(close(OriginalLinearToXenosGammaReference(1.0f),1.0f));
  assert(close(OriginalLinearToXenosGammaReference(-1.0f),0.0f));
  assert(close(OriginalLinearToXenosGammaReference(2.0f),1.0f));
  assert(close(OriginalLinearToXenosGammaReference(
      std::numeric_limits<float>::quiet_NaN()),0.0f));
  previous=-1.0f;
  for(unsigned code=0;code<=1023;++code) {
    const float linear=static_cast<float>(code)/1023.0f;
    const float gamma=OriginalLinearToXenosGammaReference(linear);
    assert(std::isfinite(gamma) && gamma>=0.0f && gamma<=1.0f);
    assert(gamma>=previous);
    previous=gamma;
  }
  for(const float edge:std::array<float,3>{
      64.0f/1023.0f,128.0f/1023.0f,512.0f/1023.0f}) {
    const float before=OriginalLinearToXenosGammaReference(std::nextafter(edge,0.0f));
    const float at=OriginalLinearToXenosGammaReference(edge);
    assert(before<=at && at-before<0.006f);
  }

  // A native gamma RT must transform RGB at the actual SV_Target location
  // while preserving alpha. This exercises SPIR-V output-interface parsing
  // and proves the stored value is replaced before the OpStore.
  const auto source=MinimalGammaTargetShader();
  assert(hulk::eor::aot::LowerOriginalRenderTargetGamma(source,0u)==source);
  const auto target_gamma=hulk::eor::aot::LowerOriginalRenderTargetGamma(source,1u);
  uint32_t transformed_value=0,alpha_value=0,store_count=0;
  uint32_t gamma_clamp_count=0,gamma_trunc_count=0,gamma_compare_count=0;
  for(size_t i=5;i<target_gamma.size();) {
    const uint32_t count=target_gamma[i]>>16u,op=target_gamma[i]&65535u;
    assert(count && count<=target_gamma.size()-i);
    if(op==12u && count>=5u) {
      if(target_gamma[i+4u]==43u)++gamma_clamp_count;
      if(target_gamma[i+4u]==3u)++gamma_trunc_count;
    } else if(op==190u)++gamma_compare_count;
    else if(op==80u && count==7u && target_gamma[i+1u]==3u) {
      transformed_value=target_gamma[i+2u];
      alpha_value=target_gamma[i+6u];
    } else if(op==62u && count==3u && target_gamma[i+1u]==6u) {
      assert(target_gamma[i+2u]!=11u);
      assert(target_gamma[i+2u]==transformed_value);
      ++store_count;
    }
    i+=count;
  }
  assert(store_count==1u && transformed_value && alpha_value);
  assert(gamma_clamp_count==3u && gamma_trunc_count==3u && gamma_compare_count==9u);
  bool alpha_is_unmodified_component_three=false;
  for(size_t i=5;i<target_gamma.size();) {
    const uint32_t count=target_gamma[i]>>16u,op=target_gamma[i]&65535u;
    if(op==81u && count==5u && target_gamma[i+2u]==alpha_value &&
       target_gamma[i+4u]==3u)alpha_is_unmodified_component_three=true;
    i+=count;
  }
  assert(alpha_is_unmodified_component_three);
  bool invalid_mask_rejected=false;
  try { (void)hulk::eor::aot::LowerOriginalRenderTargetGamma(source,0x10u); }
  catch(const std::invalid_argument&) { invalid_mask_rejected=true; }
  assert(invalid_mask_rejected);

  // The USA frontend_lightmap_dir uses signed-expanded FP16, not PWL gamma.
  // Keep this storage/sign contract separate from gamma-lowered color fetches.
  using hulk::eor::gpu::IsOriginalSignedExpandedFloat2D;
  using hulk::eor::gpu::OriginalScalarFetchSignsMatch;
  std::array<uint32_t,6> lightmap_fetch{};
  lightmap_fetch[0]=0x156u;
  lightmap_fetch[1]=29u;
  lightmap_fetch[3]=0xd11u;
  lightmap_fetch[5]=1u<<9u;
  assert(IsOriginalSignedExpandedFloat2D(lightmap_fetch));
  assert(OriginalScalarFetchSignsMatch(lightmap_fetch,false,true));
  assert(!OriginalScalarFetchSignsMatch(lightmap_fetch,false,false));
  assert(!OriginalScalarFetchSignsMatch(lightmap_fetch,true,true));

  auto gamma_fetch=lightmap_fetch;
  gamma_fetch[0]=254u;
  assert(!IsOriginalSignedExpandedFloat2D(gamma_fetch));
  assert(OriginalScalarFetchSignsMatch(gamma_fetch,true,false));
  assert(!OriginalScalarFetchSignsMatch(gamma_fetch,false,true));
  auto linear_fetch=lightmap_fetch;
  linear_fetch[0]=2u;
  assert(!IsOriginalSignedExpandedFloat2D(linear_fetch));
  assert(OriginalScalarFetchSignsMatch(linear_fetch,false,false));
  assert(!OriginalScalarFetchSignsMatch(linear_fetch,true,false));

  // The segment coefficients themselves are part of the regression ABI.
  using hulk::eor::aot::OriginalXenosGammaSegmentFor;
  const auto s0=OriginalXenosGammaSegmentFor(63.0f/255.0f);
  const auto s1=OriginalXenosGammaSegmentFor(64.0f/255.0f);
  const auto s2=OriginalXenosGammaSegmentFor(96.0f/255.0f);
  const auto s3=OriginalXenosGammaSegmentFor(192.0f/255.0f);
  assert(s0.multiplier==1.0f && s0.offset==0.0f);
  assert(s1.multiplier==2.0f && s1.offset==-64.0f);
  assert(s2.multiplier==4.0f && s2.offset==-256.0f);
  assert(s3.multiplier==8.0f && s3.offset==-1024.0f);
  // Match the exact forward PWL transfer for the full UNORM16 input
  // lattice, including every piecewise boundary and monotonicity.
  using hulk::eor::aot::OriginalLinearToXenosGammaReference;
  const auto encode_reference=[](float linear) {
    if(!(linear>0.0f))linear=0.0f;
    else if(linear>1.0f)linear=1.0f;
    float scale=1023.0f,offset=0.0f;
    if(linear>=64.0f/1023.0f){scale=1023.0f/2.0f;offset=32.0f/255.0f;}
    if(linear>=128.0f/1023.0f){scale=1023.0f/4.0f;offset=64.0f/255.0f;}
    if(linear>=512.0f/1023.0f){scale=1023.0f/8.0f;offset=128.0f/255.0f;}
    return std::trunc(linear*scale)/255.0f+offset;
  };
  float previous_encoded=0.0f;
  for(uint32_t i=0;i<=65535u;++i) {
    const float linear=float(i)/65535.0f;
    const float actual=encode_reference(linear);
    const float expected=OriginalLinearToXenosGammaReference(linear);
    assert(std::fabs(actual-expected)<1.0e-7f);
    assert(actual>=previous_encoded && actual<=1.0f);
    previous_encoded=actual;
  }

  // The final-present shader is the only place a linear gamma target is
  // encoded back to Xenos PWL bytes. Validate its image-fetch, three RGB
  // conversions, and unchanged alpha component before Vulkan pipeline use.
  const auto present=hulk::eor::gpu::BuildNativeXenosGammaPresentSpirv();
  const auto region_present=
      hulk::eor::gpu::BuildNativeXenosGammaPresentSpirv(13,-7);
  uint32_t region_add_result=0,region_fetch_coordinate=0;
  for(size_t i=5;i<region_present.size();) {
    const uint32_t count=region_present[i]>>16u,op=region_present[i]&65535u;
    assert(count && count<=region_present.size()-i);
    if(op==128u)region_add_result=region_present[i+2u]; // OpIAdd.
    if(op==95u)region_fetch_coordinate=region_present[i+4u]; // OpImageFetch coordinate.
    i+=count;
  }
  assert(region_add_result && region_fetch_coordinate==region_add_result);
  const auto require_spirv_module_scope_order=[](const std::vector<uint32_t>& module) {
    bool saw_global_variable=false,saw_function=false,has_global_variable=false;
    for(size_t i=5;i<module.size();) {
      const uint32_t count=module[i]>>16u,op=module[i]&65535u;
      assert(count && count<=module.size()-i);
      if(op==43u || op==44u) {
        // OpConstant and OpConstantComposite belong before all global
        // OpVariable declarations and before the first OpFunction.
        assert(!saw_global_variable && !saw_function);
      } else if(op==59u) {
        assert(!saw_function);
        saw_global_variable=true;has_global_variable=true;
      } else if(op==54u) {
        saw_function=true;
      }
      i+=count;
    }
    assert(has_global_variable && saw_function);
  };
  for(const uint32_t samples:std::array<uint32_t,4>{1u,2u,4u,8u}) {
    const auto module=hulk::eor::gpu::BuildNativeXenosGammaPresentSpirv(13,-7,samples);
    require_spirv_module_scope_order(module);
    uint32_t fetches=0,averages=0;
    for(size_t i=5;i<module.size();) {
      const uint32_t count=module[i]>>16u,op=module[i]&65535u;
      assert(count && count<=module.size()-i);
      if(op==95u)++fetches;
      if(op==142u)++averages;
      i+=count;
    }
    assert(fetches==samples && averages==(samples>1u?1u:0u));
  }
  const auto msaa_present=
      hulk::eor::gpu::BuildNativeXenosGammaPresentSpirv(0,0,4u);
  require_spirv_module_scope_order(present);
  require_spirv_module_scope_order(region_present);
  require_spirv_module_scope_order(msaa_present);
  uint32_t msaa_type=0,msaa_fetches=0,msaa_average=0;
  for(size_t i=5;i<msaa_present.size();) {
    const uint32_t count=msaa_present[i]>>16u,op=msaa_present[i]&65535u;
    assert(count && count<=msaa_present.size()-i);
    if(op==25u)msaa_type=msaa_present[i+6u]; // OpTypeImage MS operand.
    if(op==95u) {
      ++msaa_fetches;
      assert(count==7u && msaa_present[i+5u]==64u); // Sample operand.
    }
    if(op==142u)++msaa_average; // OpVectorTimesScalar.
    i+=count;
  }
  assert(msaa_type==1u && msaa_fetches==4u && msaa_average==1u);
  assert(present.size()>100u && present[0]==0x07230203u && present[3]>1u);
  uint32_t present_fetches=0,present_stores=0,present_clamps=0,present_truncs=0;
  uint32_t present_compares=0,present_alpha=0,present_output_alpha=0;
  for(size_t i=5;i<present.size();) {
    const uint32_t count=present[i]>>16u,op=present[i]&65535u;
    assert(count && count<=present.size()-i);
    if(op==95u)++present_fetches; // one-to-one OpImageFetch
    else if(op==62u)++present_stores;
    else if(op==12u && count>=6u) {
      if(present[i+4u]==43u)++present_clamps; // GLSL FClamp
      if(present[i+4u]==3u)++present_truncs;  // GLSL Trunc
    } else if(op==190u)++present_compares;
    else if(op==81u && count==5u && present[i+4u]==3u)
      present_alpha=present[i+2u];
    else if(op==80u && count==7u)
      present_output_alpha=present[i+6u];
    i+=count;
  }
  assert(present_fetches==1u && present_stores==1u);
  assert(present_clamps==3u && present_truncs==3u && present_compares==9u);
  assert(present_alpha && present_output_alpha==present_alpha);

  return 0;
}
