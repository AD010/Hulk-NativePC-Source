#pragma once
// Exact original USA postprocess provenance, not a global half-texel rule.
#include "eor_spirv_bank.h"
#include "eor_xdk_guest_constants.h"
#include "eor_verified_sampler_bindings.h"
#include <bit>
#include <cmath>
namespace hulk::eor::gpu {
inline constexpr aot::Digest kToneDofVs{
  0xc4u,0xc3u,0xeau,0x4au,0x66u,0xc8u,0x3cu,0xf4u,
  0xe9u,0xc8u,0x81u,0xbfu,0xc1u,0x75u,0xfeu,0x59u,
  0x14u,0x09u,0x3du,0x86u,0x2eu,0xe5u,0x2fu,0xbdu,
  0xc6u,0x32u,0x21u,0xd6u,0x37u,0xccu,0x7eu,0x8au,
};
inline constexpr aot::Digest kToneDofPs{
  0x23u,0xaau,0x68u,0xf0u,0xccu,0x17u,0xd4u,0x50u,
  0xc5u,0x1fu,0x0eu,0xe0u,0xb4u,0x2eu,0x3cu,0x77u,
  0xccu,0x0cu,0xcbu,0xbeu,0xbau,0x53u,0xf7u,0x80u,
  0x20u,0x2du,0xfau,0xe9u,0xafu,0x24u,0x70u,0xd4u,
};
inline constexpr aot::Digest kToneBloomVs{
  0xdfu,0x07u,0x39u,0x8bu,0x17u,0xabu,0x6fu,0x48u,
  0xa0u,0xf0u,0x3cu,0x20u,0x07u,0xf5u,0x41u,0x39u,
  0x50u,0x67u,0x44u,0xceu,0x9au,0x26u,0xa6u,0xdbu,
  0x38u,0x69u,0x85u,0xfcu,0xf2u,0xcau,0xe8u,0xa2u,
};
inline constexpr aot::Digest kToneBloomPs{
  0x07u,0x6bu,0xefu,0x59u,0x47u,0x55u,0xb3u,0x4fu,
  0x89u,0xe6u,0xe2u,0xcau,0x8eu,0xd8u,0xdbu,0x91u,
  0x6au,0x59u,0xb5u,0xa2u,0xa9u,0xdau,0x29u,0x23u,
  0x48u,0x8eu,0x49u,0x52u,0xe2u,0x37u,0xc7u,0x0du,
};
inline constexpr uint32_t kToneDofEffect=0xab8cc705u,kToneBloomEffect=0xc934f7f6u;
inline constexpr uint32_t kToneSourceParamsRegister=21u;
inline constexpr bool OriginalToneComposite(uint32_t effect,uint32_t pass,
    const aot::Digest& vs,const aot::Digest& ps) noexcept {
  return pass==0u && ((effect==kToneDofEffect && vs==kToneDofVs && ps==kToneDofPs) ||
                     (effect==kToneBloomEffect && vs==kToneBloomVs && ps==kToneBloomPs));
}
// USA 8263750C..82637558 computes .5 / Source0 width/height iff flag
// 0x800 is present; 82637650/82637720 set SourceParams[0]. CTAB of both
// exact PS containers maps this to c21.xy. The pinned SPIR-V programs
// add ONLY these components to Source0Map (s0) UV. Other sampled inputs,
// DOF parameters, tone curve, and unscaled bloom buffers stay unchanged.
// Require the original live resolved image, not a nearby archive/mip or
// a guessed frame size. Never write the guest constants or regenerate
// the original shader bank. No matching original nonzero value -> no fix.
inline std::optional<std::array<float,2>> OriginalToneHalfTexelCorrection(
    uint32_t effect,uint32_t pass,const aot::Digest& vs,const aot::Digest& ps,
    const VerifiedEorSampler& image,uint32_t observed_owner,
    const xdk::OriginalShaderRegisters& registers,
    uint32_t source_width,uint32_t source_height,
    uint32_t physical_width,uint32_t physical_height) noexcept {
  if(!OriginalToneComposite(effect,pass,vs,ps) ||
     image.original_effect_hash!=effect || image.original_pass_index!=pass ||
     image.stage!=OriginalSamplerStage::Pixel || image.original_fetch_register!=0u ||
     image.exact_shader_variable_name!="HulkTexture2D_s0" ||
     !image.original_material_ownership_verified || !image.original_shader_fetch_slot_verified ||
     !image.original_texture_format_and_mips_verified || !observed_owner ||
     image.original_resolved_guest_object!=observed_owner || image.original_texture_hash ||
     image.original_runtime_texture_guest_object || !registers.complete_float_banks ||
     !(registers.valid_pixel_fetch&1u) || !source_width || !source_height ||
     source_width>8192u || source_height>8192u || !physical_width || !physical_height ||
     physical_width>16384u || physical_height>16384u ||
     (source_width==physical_width && source_height==physical_height))return {};
  const auto& fetch=registers.pixel_fetch[0];
  if((fetch[2]&8191u)+1u!=source_width || ((fetch[2]>>13)&8191u)+1u!=source_height)return {};
  const auto original=xdk::ReadOriginalShaderFloat4(registers,xdk::OriginalShaderStage::Pixel,
                                                    kToneSourceParamsRegister);
  if(!original || (*original)[0]!=0.5f/float(source_width) ||
     (*original)[1]!=0.5f/float(source_height))return {};
  return std::array<float,2>{0.5f/float(physical_width),0.5f/float(physical_height)};
}
} // namespace hulk::eor::gpu
