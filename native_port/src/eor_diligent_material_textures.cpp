#include "eor_diligent_material_textures.h"
#include "eor_diligent_scene_targets.h"
#include "eor_original_sampler_mips.h"
#include "eor_original_scalar_fetch_signs.h"
#include "eor_runtime_pixel_view.h"
#include "eor_spirv_texture_bindings.h"
#include "eor_world_anisotropy.h"
#include "ShaderResourceBinding.h"
#include "ShaderResourceVariable.h"
#include "TextureView.h"
#include "RenderDevice.h"
#include "Sampler.h"
#include <stdexcept>
#include <algorithm>
#include <bit>
#include <vector>
namespace hulk::eor::gpu {
namespace {
Diligent::SHADER_TYPE Stage(OriginalSamplerStage stage) {
  switch(stage) {
    case OriginalSamplerStage::Vertex:return Diligent::SHADER_TYPE_VERTEX;
    case OriginalSamplerStage::Pixel:return Diligent::SHADER_TYPE_PIXEL;
    default:throw std::invalid_argument("Unsupported original EoR shader texture stage");
  }
}
// Xenos texture-fetch dword 5 bits 0..1 select the border colour.
// Use only the two colours that core Vulkan can represent exactly.
// YCbCr borders require a separate verified shader/custom-border path.
constexpr int OriginalBorderValue(uint32_t fetch5) noexcept {
  const uint32_t color=fetch5&3u;
  return color<2u ? int(color) : -1;
}
static_assert(OriginalBorderValue(0)==0 && OriginalBorderValue(1)==1);
static_assert(OriginalBorderValue(2)==-1 && OriginalBorderValue(3)==-1);
static_assert(OriginalBorderValue(0xfffffffdu)==1);
Diligent::TEXTURE_ADDRESS_MODE OriginalAddressMode(uint32_t v) {
  using namespace Diligent;
  switch(v) {
    case 0:return TEXTURE_ADDRESS_WRAP;
    case 1:return TEXTURE_ADDRESS_MIRROR;
    case 2:return TEXTURE_ADDRESS_CLAMP;
    case 6:return TEXTURE_ADDRESS_BORDER;
    default:throw std::invalid_argument("Unsupported original texture address mode");
  }
}
void ApplyOriginalBorder(Diligent::SamplerDesc& desc,uint32_t fetch5) {
  using namespace Diligent;
  if(desc.AddressU!=TEXTURE_ADDRESS_BORDER &&
     desc.AddressV!=TEXTURE_ADDRESS_BORDER &&
     desc.AddressW!=TEXTURE_ADDRESS_BORDER)return;
  const int value=OriginalBorderValue(fetch5);
  if(value<0)throw std::invalid_argument("Original YCbCr border color has no core Vulkan representation");
  for(auto& component:desc.BorderColor)component=static_cast<float>(value);
}
}
static OriginalSamplerCacheKey SamplerCacheKey(const Diligent::SamplerDesc& d) noexcept {
  return {
    static_cast<uint32_t>(d.MinFilter),static_cast<uint32_t>(d.MagFilter),
    static_cast<uint32_t>(d.MipFilter),static_cast<uint32_t>(d.AddressU),
    static_cast<uint32_t>(d.AddressV),static_cast<uint32_t>(d.AddressW),
    static_cast<uint32_t>(d.Flags),static_cast<uint32_t>(d.UnnormalizedCoords),
    std::bit_cast<uint32_t>(d.MipLODBias),d.MaxAnisotropy,
    static_cast<uint32_t>(d.ComparisonFunc),
    std::bit_cast<uint32_t>(d.BorderColor[0]),std::bit_cast<uint32_t>(d.BorderColor[1]),
    std::bit_cast<uint32_t>(d.BorderColor[2]),std::bit_cast<uint32_t>(d.BorderColor[3]),
    std::bit_cast<uint32_t>(d.MinLOD),std::bit_cast<uint32_t>(d.MaxLOD)
  };
}
static Diligent::RefCntAutoPtr<Diligent::ISampler> AcquireOriginalSampler(
    Diligent::IRenderDevice* device,const Diligent::SamplerDesc& desc,
    OriginalSamplerCache* cache) {
  const auto key=SamplerCacheKey(desc);
  if(cache) {
    const auto it=cache->find(key);
    if(it!=cache->end())return it->second;
  }
  Diligent::RefCntAutoPtr<Diligent::ISampler> sampler;
  device->CreateSampler(desc,&sampler);
  if(!sampler)throw std::runtime_error("Original texture sampler creation failed");
  if(cache) {
    if(cache->size()>=512u)cache->erase(cache->begin());
    cache->insert_or_assign(key,sampler);
  }
  return sampler;
}
void BindUsaFontMainAtlas(Diligent::IRenderDevice* device,
    Diligent::IShaderResourceBinding* bindings,const UploadedEorTexture& atlas,
    const std::array<uint32_t,6>& fetch,OriginalSamplerCache* sampler_cache) {
  if(atlas.original_mip_levels!=1 || !atlas.host_texture ||
     atlas.host_texture->GetDesc().Format!=Diligent::TEX_FORMAT_BGRA8_UNORM ||
     (fetch[4]>>2&15u) || (fetch[5]>>12))
    throw std::invalid_argument("Original single-level font atlas unavailable");
  BindOriginalPixelImage2D(device,bindings,atlas,0,fetch,false,false,-1,nullptr,false,sampler_cache);
}
static void BindOriginalScalarImage2D(OriginalSamplerStage stage,Diligent::IRenderDevice* device,
    Diligent::IShaderResourceBinding* bindings,const UploadedEorTexture& texture,
    uint32_t slot,const std::array<uint32_t,6>& fetch,bool force_point,bool xbox_gamma_lowered,
    int32_t world_anisotropy,Diligent::ITextureView* verified_pc_prompt,bool full_world_mips,
    OriginalSamplerCache* sampler_cache) {
  using namespace Diligent;
  if(!device || !bindings || slot>=16 || !texture.host_texture || !texture.SRV() ||
     (texture.view_kind!=OriginalTextureViewKind::Native2D &&
      texture.view_kind!=OriginalTextureViewKind::Native1D &&
      texture.view_kind!=OriginalTextureViewKind::NativeCube))
    throw std::invalid_argument("Missing original scalar pixel shader image");
  if(stage==OriginalSamplerStage::Vertex && (slot>=4u || texture.view_kind!=OriginalTextureViewKind::Native2D ||
      force_point || xbox_gamma_lowered || world_anisotropy>=0 || verified_pc_prompt || full_world_mips))
    throw std::invalid_argument("Unsupported original vertex scalar sampler mode");
  const bool one_dimensional=texture.view_kind==OriginalTextureViewKind::Native1D;
  const bool cube=texture.view_kind==OriginalTextureViewKind::NativeCube;
  if(texture.original_runtime_texture_guest_object &&
     texture.original_runtime_fetch!=fetch)
    throw std::invalid_argument("Runtime texture fetch changed since capture");
  const auto& image=texture.host_texture->GetDesc();
  const bool runtime_row=one_dimensional && texture.original_runtime_texture_guest_object &&
      stage==OriginalSamplerStage::Pixel && xdk::IsOriginalRuntime1DRow(fetch) &&
      image.Type==RESOURCE_DIM_TEX_1D && image.Format==TEX_FORMAT_BGRA8_UNORM &&
      image.Height==1u && image.ArraySize==1u && image.SampleCount==1u && image.MipLevels==1u;
  const auto shape=fetch[2], sampling=fetch[3], format=fetch[1]&63u;
  const uint32_t guest_width=one_dimensional?(shape&0xffffffu)+1u:(shape&8191u)+1u;
  const uint32_t guest_height=one_dimensional?1u:((shape>>13)&8191u)+1u;
  const auto window=PlanOriginalMipWindow(image.Width,image.Height,image.MipLevels,
                                          guest_width,guest_height);
  // These four layouts are decoded by the USA LFXT asset loader. Validate
  // the live swizzle, exponent, signs and typed Vulkan SRV independently.
  const bool compatible=
      (format==2 && image.Format==TEX_FORMAT_R8_UNORM && (sampling&0x7ffffu)==0xd10u &&
       texture.replicated_r8_srv && texture.SRV()==texture.replicated_r8_srv.RawPtr()) ||
      (format==6 && image.Format==TEX_FORMAT_BGRA8_UNORM && (sampling&0x7ffffu)==0xc14u) ||
      (format==6 && image.Format==TEX_FORMAT_BGRA8_UNORM && (sampling&0x7ffffu)==0x1414u &&
       texture.original_runtime_texture_guest_object) ||
      (format==6 && image.Format==TEX_FORMAT_RGBA8_UNORM && (sampling&0x7ffffu)==0xd10u &&
       texture.original_runtime_texture_guest_object) ||
      (format==18 && image.Format==TEX_FORMAT_BC1_UNORM && (sampling&0x7ffffu)==0xd10u) ||
      (format==19 && image.Format==TEX_FORMAT_BC2_UNORM && (sampling&0x7ffffu)==0xd10u) ||
      (format==20 && image.Format==TEX_FORMAT_BC3_UNORM && (sampling&0x7ffffu)==0xd10u) ||
      (format==29 && image.Format==TEX_FORMAT_RGBA16_FLOAT && (sampling&0x7ffffu)==0xd11u);
  const bool signed_archive_fp16=stage==OriginalSamplerStage::Pixel &&
      !one_dimensional && !cube && texture.original_texture_hash!=0u &&
      !texture.original_runtime_texture_guest_object && !verified_pc_prompt &&
      image.Format==TEX_FORMAT_RGBA16_FLOAT;
  const bool compatible_signs=OriginalScalarFetchSignsMatch(fetch,xbox_gamma_lowered,signed_archive_fp16);
  if(!compatible || !compatible_signs ||
     (fetch[1]&(1u<<10)) ||
     (one_dimensional ?
        (texture.original_runtime_texture_guest_object ? !runtime_row :
         ((fetch[5]>>9&3u)!=0u || (shape>>24) || image.Height!=1u)) :
        ((fetch[5]>>9&3u)!=(cube?3u:1u) ||
         (shape>>26)!=(cube?5u:0u))) ||
     !window || (cube && (image.ArraySize!=6u || image.Width!=image.Height || window->base!=0)) ||
     texture.original_mip_levels!=image.MipLevels || !image.MipLevels || (sampling>>28))
    throw std::invalid_argument("Original pixel fetch constant and resident image disagree");
  auto filter=[](uint32_t v) {
    if(v>1)throw std::invalid_argument("Unsupported original texture filter");
    return v ? FILTER_TYPE_LINEAR:FILTER_TYPE_POINT;
  };
  SamplerDesc desc{};
  desc.AddressU=OriginalAddressMode(fetch[0]>>10&7u);
  desc.AddressV=one_dimensional ? TEXTURE_ADDRESS_CLAMP : OriginalAddressMode(fetch[0]>>13&7u);
  desc.AddressW=cube ? OriginalAddressMode(fetch[0]>>16&7u) : TEXTURE_ADDRESS_CLAMP;
  // Cube addressing has different edge semantics; retain the verified subset.
  if(cube && (desc.AddressU==TEXTURE_ADDRESS_BORDER ||
      desc.AddressV==TEXTURE_ADDRESS_BORDER || desc.AddressW==TEXTURE_ADDRESS_BORDER))
    throw std::invalid_argument("Original cube border sampling not verified");
  ApplyOriginalBorder(desc,fetch[5]);
  desc.MagFilter=force_point ? FILTER_TYPE_POINT : filter(sampling>>19&3u);
  desc.MinFilter=force_point ? FILTER_TYPE_POINT : filter(sampling>>21&3u);
  const auto mip=force_point ? 0u : (sampling>>23&3u);
  desc.MipFilter=mip==2u ? FILTER_TYPE_POINT : filter(mip);
  const auto range=PlanOriginalScalarFetchMipRange(fetch,guest_width,guest_height,
      window->count,force_point);
  if(!range)throw std::invalid_argument("Source sampler requires a missing original mip level");
  const auto lo=range->lo,hi=range->hi;
  desc.MinLOD=static_cast<float>(lo);
  desc.MaxLOD=static_cast<float>(hi);
  const auto bias_bits=static_cast<int>((fetch[4]>>12)&1023u);
  desc.MipLODBias=static_cast<float>(bias_bits>=512 ? bias_bits-1024 : bias_bits)/32.0f;
  if((fetch[4]>>22)!=0 && (hi!=lo || desc.MinFilter!=desc.MagFilter))
    throw std::invalid_argument("Original gradient adjustment affects texture filtering");
  const auto aniso=sampling>>25&7u;
  uint32_t original_aniso=1;
  const bool linear=desc.MinFilter==FILTER_TYPE_LINEAR && desc.MagFilter==FILTER_TYPE_LINEAR;
  if(aniso>1u) {
    if(aniso>5u || !linear || desc.MipFilter!=FILTER_TYPE_LINEAR || (fetch[5]>>5&15u))
      throw std::invalid_argument("Original anisotropic filter combination unsupported");
    original_aniso=1u<<(aniso-1u);
    if(original_aniso>device->GetAdapterInfo().Sampler.MaxAnisotropy)
      throw std::invalid_argument("Native device cannot reproduce original anisotropy");
  }
  const auto effective=NativeWorldAnisotropy(world_anisotropy,original_aniso,
      device->GetAdapterInfo().Sampler.MaxAnisotropy,world_anisotropy>=0,
      !cube && !one_dimensional,linear,mip!=2u,hi>lo,
      (fetch[1]>>12&0x1ffffu)!=0,(fetch[4]>>22)!=0 || (fetch[5]>>5&15u)!=0,
      force_point);
  if(effective>1u) {
    desc.MaxAnisotropy=effective;
    desc.MinFilter=desc.MagFilter=desc.MipFilter=FILTER_TYPE_ANISOTROPIC;
  }
  const auto native_mips=PlanNativeWorldMipBinding(image.Width,image.Height,guest_width,guest_height,
      *window,*range,full_world_mips && stage==OriginalSamplerStage::Pixel && !cube && !one_dimensional &&
      texture.original_texture_hash && !texture.original_runtime_texture_guest_object && !verified_pc_prompt &&
      !xbox_gamma_lowered && !force_point && linear && mip==1u &&
      (image.Format==TEX_FORMAT_BC1_UNORM || image.Format==TEX_FORMAT_BC2_UNORM || image.Format==TEX_FORMAT_BC3_UNORM) &&
      (fetch[1]>>12&0x1ffffu)!=0 && (fetch[5]>>12&0x1ffffu)!=0 &&
      (fetch[4]>>22)==0 && (fetch[5]>>5&15u)==0);
  desc.MinLOD=static_cast<float>(native_mips.range.lo);
  desc.MaxLOD=static_cast<float>(native_mips.range.hi);
  const auto suffix=std::to_string(slot);
  auto* resource=bindings->GetVariableByName(Stage(stage),((cube?"HulkTextureCube_s":one_dimensional?"HulkTexture1D_s":"HulkTexture2D_s")+suffix).c_str());
  auto* sampler=bindings->GetVariableByName(Stage(stage),("HulkSampler_s"+suffix).c_str());
  if(!resource || !sampler)
    throw std::invalid_argument("Original pixel image or sampler descriptor missing");
  auto native=AcquireOriginalSampler(device,desc,sampler_cache);
  // The guest's active base may be a smaller original streamed level.
  // Preserve normalized coordinates and explicit relative LOD using a
  // view of the verified suffix, not a rescaled or fabricated image.
  auto* resident_view=texture.MipSuffixSRV(native_mips.window.base,native_mips.window.count);
  if(!resident_view)throw std::runtime_error("Original streamed mip view unavailable");
  if(verified_pc_prompt) {
    const auto* replacement=verified_pc_prompt->GetTexture();
    if(!replacement || cube || one_dimensional)
      throw std::invalid_argument("PC glyph replacement differs from original UI sampling contract");
    const auto& art=replacement->GetDesc();
    // Replacement is an independent immutable image containing the exact
    // guest-visible suffix. Its default view has the same relative LODs
    // as the original resident suffix; it is not a scaled larger image.
    if(art.Width!=guest_width || art.Height!=guest_height ||
       art.ArraySize!=1u || art.SampleCount!=1u || art.MipLevels!=window->count ||
       hi>=art.MipLevels ||
       (art.Format!=TEX_FORMAT_RGBA8_UNORM && art.Format!=TEX_FORMAT_BGRA8_UNORM))
      throw std::invalid_argument("PC glyph mip chain differs from original UI sampling contract");
  }
  resource->Set(verified_pc_prompt?verified_pc_prompt:resident_view);
  sampler->Set(native);
}

void BindOriginalPixelImage2D(Diligent::IRenderDevice* device,
    Diligent::IShaderResourceBinding* bindings,const UploadedEorTexture& texture,
    uint32_t slot,const std::array<uint32_t,6>& fetch,bool force_point,bool xbox_gamma_lowered,
    int32_t world_anisotropy,Diligent::ITextureView* verified_pc_prompt,bool full_world_mips,
    OriginalSamplerCache* sampler_cache) {
  BindOriginalScalarImage2D(OriginalSamplerStage::Pixel,device,bindings,texture,slot,fetch,
      force_point,xbox_gamma_lowered,world_anisotropy,verified_pc_prompt,full_world_mips,sampler_cache);
}
void BindOriginalVertexImage2D(Diligent::IRenderDevice* device,
    Diligent::IShaderResourceBinding* bindings,const UploadedEorTexture& texture,
    uint32_t slot,const std::array<uint32_t,6>& fetch,OriginalSamplerCache* sampler_cache) {
  BindOriginalScalarImage2D(OriginalSamplerStage::Vertex,device,bindings,texture,slot,fetch,
      false,false,-1,nullptr,false,sampler_cache);
}

static void PrepareOriginalResolvedSampler(OriginalSamplerStage stage,Diligent::IRenderDevice* device,
    Diligent::IShaderResourceBinding* bindings,uint32_t slot,
    const std::array<uint32_t,6>& fetch,bool force_point,
    uint32_t width,uint32_t height,bool fp16,bool depth24,bool float24,
    bool xbox_gamma_lowered,OriginalSamplerCache* sampler_cache) {
  using namespace Diligent;
  if(!device || !bindings || slot>=16 || !width || !height ||
     (stage==OriginalSamplerStage::Vertex && (slot>=4u || force_point)) ||
     ((fetch[0]&1023u)!=2u &&
      !(stage==OriginalSamplerStage::Pixel && xbox_gamma_lowered &&
        (fetch[0]&1023u)==254u)) || (fetch[1]&(1u<<10)) ||
     ClassifyOriginalResolvedView(fetch[1]&63u,fetch[3],fp16,depth24,float24)==OriginalResolvedView::Invalid ||
     (fetch[5]>>9&3u)!=1u || (fetch[2]>>26) ||
     (fetch[2]&8191u)+1u!=width || ((fetch[2]>>13)&8191u)+1u!=height ||
     (fetch[4]>>2&255u) || (fetch[3]>>28) ||
     !(fetch[1]>>12&0xfffffu))
    throw std::invalid_argument("Original full Resolve texture fetch contract differs from native image");
  auto filter=[](uint32_t value) {
    if(value>1u)throw std::invalid_argument("Unsupported original Resolve filter");
    return value?FILTER_TYPE_LINEAR:FILTER_TYPE_POINT;
  };
  if((fetch[3]>>25&7u)>1u)throw std::invalid_argument("Original Resolve anisotropy unsupported");
  SamplerDesc desc{};
  desc.AddressU=OriginalAddressMode(fetch[0]>>10&7u);
  desc.AddressV=OriginalAddressMode(fetch[0]>>13&7u);
  desc.AddressW=TEXTURE_ADDRESS_CLAMP;
  ApplyOriginalBorder(desc,fetch[5]);
  desc.MinFilter=force_point?FILTER_TYPE_POINT:filter(fetch[3]>>21&3u);
  desc.MagFilter=force_point?FILTER_TYPE_POINT:filter(fetch[3]>>19&3u);
  desc.MipFilter=FILTER_TYPE_POINT;
  desc.MinLOD=desc.MaxLOD=0;
  const auto suffix=std::to_string(slot);
  auto* image=bindings->GetVariableByName(Stage(stage),("HulkTexture2D_s"+suffix).c_str());
  auto* sampler=bindings->GetVariableByName(Stage(stage),("HulkSampler_s"+suffix).c_str());
  if(!image || !sampler)throw std::invalid_argument("Missing native Resolve SRB variables");
  auto native=AcquireOriginalSampler(device,desc,sampler_cache);
  sampler->Set(native);
}
void PrepareOriginalResolvedPixelSampler(Diligent::IRenderDevice* device,
    Diligent::IShaderResourceBinding* bindings,uint32_t slot,
    const std::array<uint32_t,6>& fetch,bool force_point,
    uint32_t width,uint32_t height,bool fp16,bool depth24,bool float24,
    bool xbox_gamma_lowered,OriginalSamplerCache* sampler_cache) {
  PrepareOriginalResolvedSampler(OriginalSamplerStage::Pixel,device,bindings,slot,fetch,force_point,width,height,fp16,depth24,float24,xbox_gamma_lowered,sampler_cache);
}
void PrepareOriginalResolvedVertexSampler(Diligent::IRenderDevice* device,
    Diligent::IShaderResourceBinding* bindings,uint32_t slot,
    const std::array<uint32_t,6>& fetch,uint32_t width,uint32_t height,bool fp16,bool depth24,bool float24,OriginalSamplerCache* sampler_cache) {
  PrepareOriginalResolvedSampler(OriginalSamplerStage::Vertex,device,bindings,slot,fetch,false,width,height,fp16,depth24,float24,false,sampler_cache);
}
void BindVerifiedOriginalEorTextures(
    Diligent::IShaderResourceBinding* srb,
    std::span<const OriginalDiligentSampler> samplers,bool defer_runtime_scalar_images) {
  if(!srb) throw std::invalid_argument("Vulkan EoR SRB is missing");
  std::vector<VerifiedEorSampler> identities;
  identities.reserve(samplers.size());
  for(const auto& sampler:samplers) identities.push_back(sampler.identity);
  ValidateOriginalEorSamplers(identities);
  // Validate the COMPLETE batch before calling any Diligent Set().
  std::vector<Diligent::IShaderResourceVariable*> variables;
  variables.reserve(samplers.size());
  for(const auto& sampler:samplers) {
    if(!sampler.identity.original_resolved_guest_object &&
       (!sampler.uploaded ||
       sampler.uploaded->original_texture_hash!=sampler.identity.original_texture_hash ||
       sampler.uploaded->original_runtime_texture_guest_object!=sampler.identity.original_runtime_texture_guest_object ||
       sampler.uploaded->view_kind!=sampler.required_view ||
       !sampler.uploaded->original_mip_levels || !sampler.uploaded->SRV()))
      throw std::invalid_argument("Original EoR sampler has no matching resident GPU texture");
    auto* var=srb->GetVariableByName(
       Stage(sampler.identity.stage),
       sampler.identity.exact_shader_variable_name.c_str());
    if(!var) throw std::invalid_argument(
        "Original shader resource variable missing from the exact current Vulkan PSO");
    variables.push_back(var);
  }
  for(size_t i=0;i<samplers.size();++i) {
    const auto& identity=samplers[i].identity;
    if(identity.original_resolved_guest_object)continue;
    // A transient runtime scalar SRB belongs to one source frame/ordinal.
    // Its actual mip suffix or PC art is selected by the live TFETCH.
    // Do not initialize a mutable image variable with the full archive
    // SRV and then illegally overwrite it. Legacy/static and shared
    // archived material bindings retain their original prebind behavior.
    if(defer_runtime_scalar_images && identity.original_runtime_material &&
       aot::DecodeFixedAotImageSlot(identity.exact_shader_variable_name))continue;
    variables[i]->Set(samplers[i].uploaded->SRV());
  }
}
} // namespace hulk::eor::gpu
