#include "../src/eor_spirv_cube_gamma.h"
#include "../src/eor_original_scalar_fetch_signs.h"
#include <array>
#include <cassert>
#include <cmath>
#include <limits>


namespace {
void EmitSpirv(std::vector<uint32_t>& words,uint16_t opcode,
               std::initializer_list<uint32_t> operands) {
  words.push_back((uint32_t(operands.size()+1u)<<16u)|opcode);
  words.insert(words.end(),operands.begin(),operands.end());
}
void EmitSpirvName(std::vector<uint32_t>& words,uint32_t target,
                   const char* name) {
  std::vector<uint8_t> bytes;
  for(const char* p=name;*p;++p)bytes.push_back(static_cast<uint8_t>(*p));
  bytes.push_back(0);
  while(bytes.size()%4u)bytes.push_back(0);
  std::vector<uint32_t> operands{target};
  for(size_t i=0;i<bytes.size();i+=4u)
    operands.push_back(uint32_t(bytes[i])|(uint32_t(bytes[i+1])<<8u)|
        (uint32_t(bytes[i+2])<<16u)|(uint32_t(bytes[i+3])<<24u));
  EmitSpirv(words,5u,operands);
}
std::vector<uint32_t> GammaSampleShader() {
  std::vector<uint32_t> words{0x07230203u,0x00010000u,0u,24u,0u};
  EmitSpirv(words,17u,{1u});                 // OpCapability Shader
  EmitSpirv(words,14u,{0u,1u});             // OpMemoryModel Logical GLSL450
  EmitSpirvName(words,9u,"HulkTexture2D_s0");
  EmitSpirv(words,19u,{1u});                // OpTypeVoid
  EmitSpirv(words,22u,{2u,32u});            // OpTypeFloat
  EmitSpirv(words,23u,{3u,2u,4u});          // OpTypeVector float4
  EmitSpirv(words,23u,{20u,2u,2u});         // OpTypeVector float2
  EmitSpirv(words,25u,{4u,2u,1u,0u,0u,0u,1u,0u}); // OpTypeImage 2D
  EmitSpirv(words,26u,{5u});                // OpTypeSampler
  EmitSpirv(words,27u,{6u,4u});             // OpTypeSampledImage
  EmitSpirv(words,32u,{7u,0u,4u});          // OpTypePointer UniformConstant image
  EmitSpirv(words,32u,{11u,0u,5u});         // OpTypePointer UniformConstant sampler
  EmitSpirv(words,33u,{8u,1u});             // OpTypeFunction void()
  EmitSpirv(words,59u,{7u,9u,0u});          // OpVariable image
  EmitSpirv(words,59u,{11u,12u,0u});        // OpVariable sampler
  EmitSpirv(words,54u,{1u,13u,0u,8u});      // OpFunction
  EmitSpirv(words,248u,{14u});             // OpLabel
  EmitSpirv(words,61u,{4u,15u,9u});        // OpLoad image
  EmitSpirv(words,61u,{5u,16u,12u});       // OpLoad sampler
  EmitSpirv(words,86u,{6u,17u,15u,16u});  // OpSampledImage
  EmitSpirv(words,1u,{20u,21u});            // OpUndef float2
  EmitSpirv(words,87u,{3u,18u,17u,21u});  // OpImageSampleImplicitLod
  EmitSpirv(words,56u,{});                  // OpFunctionEnd
  return words;
}
}

int main() {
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

  // Fetch sign 0xFE means Xenos gamma on X, Y, Z and W. The SPIR-V
  // lowering must apply the PWL transfer to alpha as well as RGB; alpha
  // controls the original blend/coverage result and cannot stay encoded.
  const auto lowered=hulk::eor::aot::LowerOriginalCubeGamma(GammaSampleShader(),1u);
  uint32_t alpha_component=0,alpha_gamma_clamp=0,clamp_count=0,trunc_count=0;
  for(size_t i=5;i<lowered.size();) {
    const uint32_t count=lowered[i]>>16u,op=lowered[i]&65535u;
    assert(count && count<=lowered.size()-i);
    if(op==81u && count==5u && lowered[i+4u]==3u)
      alpha_component=lowered[i+2u];
    if(op==12u && count==8u) {
      if(lowered[i+4u]==43u) {
        ++clamp_count;
        if(alpha_component && lowered[i+5u]==alpha_component)alpha_gamma_clamp=1u;
      } else if(lowered[i+4u]==3u)++trunc_count;
    }
    i+=count;
  }
  assert(clamp_count==4u && trunc_count==4u && alpha_gamma_clamp);
  return 0;
}
