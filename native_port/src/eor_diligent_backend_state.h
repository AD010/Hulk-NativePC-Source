#pragma once
#include "eor_diligent_aot_backend.h"
#include "eor_diligent_material_textures.h"
#include "eor_rectlist_raster_policy.h"
#include "volk.h"
#include "RenderDeviceVk.h"
#include "eor_resource_generation.h"
#include "eor_live_projection.h"
#include "eor_original_font_source.h"
#include "eor_host_vertex_layout.h"
#include "eor_spirv_texture_bindings.h"
#include "native_resolution.h"
#include "eor_native_ui_prompts.h"
#include "eor_original_sampler_mips.h"
#include "eor_ui_original_dds.h"
#include "eor_pc_prompt_bank.h"
#include "eor_archive.h"
#include <cstdlib>
#include <cstdio>
#include <filesystem>
#include "RenderDevice.h"
#include "DeviceContext.h"
#include "Buffer.h"
#include "PipelineState.h"
#include "ShaderResourceBinding.h"
#include "TextureView.h"
#include "RefCntAutoPtr.hpp"
#include "eor_original_resolve_reuse.h"
#include "eor_original_pipeline_state_key.h"
#include <algorithm>
#include <array>
#include <bit>
#include <set>
#include <tuple>
#include <limits>
#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>

#include "eor_diligent_backend_keys.h"
#include "eor_draw_srb_cache_key.h"
#include "eor_recent_variant_cache.h"
namespace hulk::eor::gpu {
using backend_detail::MaterialKey;
using backend_detail::PipelineVariantKey;
using backend_detail::PassKey;
using OriginalImageReflectionCache=std::map<std::pair<aot::Digest,aot::Stage>,std::shared_ptr<const std::vector<aot::SpirvImageResource>>>;
struct DiligentEorDirectBackend::State {
  State(Diligent::IRenderDevice* d,Diligent::IDeviceContext* c,
        DiligentSceneTargets& sc,DiligentMeshUploadBackend& ms,
        DiligentAotShaderModules& shaders,const aot::ShaderBank& bank,
        const aot::EffectCatalog& effects,native::FrameGeometry f,
        VerifiedSceneFormat formats,std::vector<NativeEorPassResources> source_passes,
        std::vector<NativeEorDrawBuffers> buffers,BindConstants bind,
        CompositeOutput present)
      :device(d),context(c),draw_srb_cache(512u),scene(sc),meshes(ms),shaders(shaders),
       bank(bank),effects(effects),frame(f),format(formats),
       passes(std::move(source_passes)),bind_constants(std::move(bind)),
       composite(std::move(present)) {
    // Pre-index exact source model/surface/effect/pass ownership ONCE at
    // asset load, not O(draws * all-materials) on every game frame.
    // Pointers remain stable: the resident pass vector is never reallocated.
    for(const auto& original:passes) {
      const auto key=PassKey(original);
      if(!material_lookup.emplace(key,&original).second)
        throw std::invalid_argument("Duplicate native EoR surface/material pass");
    }
    for(auto& entry:buffers)
      if(!draw_buffers.emplace(entry.position_handle,std::move(entry)).second)
        throw std::invalid_argument("Duplicate original EoR Draw buffer provenance");
  }
  Diligent::RefCntAutoPtr<Diligent::IRenderDevice> device;
  Diligent::RefCntAutoPtr<Diligent::IDeviceContext> context;
  OriginalSamplerCache sampler_cache;
  struct CachedDrawSrb {
    Diligent::RefCntAutoPtr<Diligent::IShaderResourceBinding> binding;
    // Retain source-proven texture owners for as long as cached SRBs live.
    std::vector<std::shared_ptr<const UploadedEorTexture>> images;
  };
  // Device-owner-thread LRU. Only immutable archive-image descriptors enter;
  // dynamic Resolve SRVs and per-frame runtime images always use private SRBs.
  RecentVariantCache<OriginalDrawSrbCacheKey,CachedDrawSrb> draw_srb_cache;
  std::optional<native::HostViewportLimits> viewport_limits;
  DiligentSceneTargets& scene;
  DiligentMeshUploadBackend& meshes;
  DiligentAotShaderModules& shaders;
  const aot::ShaderBank& bank;
  // Immutable for this backend's bank generation. Only shader reflection is
  // cached; each draw's actual material/SRV owner is still validated.
  OriginalImageReflectionCache original_image_reflection;
  const aot::EffectCatalog& effects;
  native::FrameGeometry frame;
  VerifiedSceneFormat format;
  std::vector<NativeEorPassResources> passes;
  std::map<MaterialKey,std::unique_ptr<NativeEorPassResources>> streamed_passes;
  std::map<uint64_t,NativeEorDrawBuffers> draw_buffers;
  BindConstants bind_constants;
  CompositeOutput composite;
  const NativeEorPassResources* selected=nullptr;
  uint32_t requested_model=0, requested_surface=UINT32_MAX;
  bool requested_runtime=false;
  bool surface_ready=false;
  aot::ReflectedShader vertex{},pixel{};
  OriginalVulkanPipeline active{};
  // Shader MODULES are cached by digest, but host PSOs are keyed by the
  // EXACT original model/surface/effect/pass: two materials may share a
  // ShaderEffect pair yet use different source-proven blend/depth/cull or
  // vertex input state. Sharing a PSO keyed by technique alone was unsafe.
  std::map<MaterialKey,const NativeEorPassResources*> material_lookup;
  using PromptKey=std::tuple<std::string,uint32_t,uint32_t,uint32_t,uint32_t,Diligent::TEXTURE_FORMAT>;
  std::map<PromptKey,Diligent::RefCntAutoPtr<Diligent::ITexture>> pc_prompt_images;
  int32_t world_anisotropy=-1;
  bool world_full_mips=false;
  ui::PcPromptBindings pc_bindings;
  OriginalResolveReuse resolve_reuse,depth_resolve_reuse;
  Diligent::ITextureView* AcquirePcPrompt(const UploadedEorTexture& source,
      const VerifiedEorSampler& sampler,const std::array<uint32_t,6>& fetch) noexcept {
    try {
      using namespace Diligent;
      // A source-owned controller button can appear in an offscreen UI
      // pass too. Authenticate its exact archived pixel resource rather
      // than requiring a particular camera/viewport classification.
      if(pc_bindings.empty() ||
         source.view_kind!=OriginalTextureViewKind::Native2D ||
         !source.host_texture || !source.original_mip_levels)return nullptr;
      const auto selection=ui::ResolvePcPrompt(sampler,source.original_texture_hash,pc_bindings);
      if(!selection)return nullptr;
      auto prompt_identity=selection->Identity();
      if(prompt_identity.empty())return nullptr;
      const auto directional=selection->directional;
      const auto token=selection->token;
      const auto& directions=selection->directions;
      const auto& original=source.host_texture->GetDesc();
      // Build from the authenticated full art, then expose exactly the
      // same mip suffix as the original material. Relative LOD zero must
      // address the live guest base, never the largest replacement mip.
      const uint32_t guest_width=(fetch[2]&8191u)+1u;
      const uint32_t guest_height=((fetch[2]>>13)&8191u)+1u;
      const auto window=PlanOriginalMipWindow(original.Width,original.Height,
          original.MipLevels,guest_width,guest_height);
      if(!window || original.MipLevels!=source.original_mip_levels ||
         original.ArraySize!=1u || original.SampleCount!=1u ||
         original.Width<16 || original.Height<16 || original.Width>256 ||
         original.Height>256)
        return nullptr;
      // Preserve the original sampled color encoding, including BC2 and
      // sRGB variants already accepted by the native texture loader.
      auto prompt_format=original.Format;
      switch(original.Format) {
        case TEX_FORMAT_RGBA8_UNORM:
        case TEX_FORMAT_BGRA8_UNORM:
        case TEX_FORMAT_RGBA8_UNORM_SRGB:
        case TEX_FORMAT_BGRA8_UNORM_SRGB:break;
        case TEX_FORMAT_BC1_UNORM:
        case TEX_FORMAT_BC2_UNORM:
        case TEX_FORMAT_BC3_UNORM:prompt_format=TEX_FORMAT_RGBA8_UNORM;break;
        case TEX_FORMAT_BC1_UNORM_SRGB:
        case TEX_FORMAT_BC2_UNORM_SRGB:
        case TEX_FORMAT_BC3_UNORM_SRGB:prompt_format=TEX_FORMAT_RGBA8_UNORM_SRGB;break;
        default:return nullptr;
      }
      const bool srgb=prompt_format==TEX_FORMAT_RGBA8_UNORM_SRGB ||
          prompt_format==TEX_FORMAT_BGRA8_UNORM_SRGB;
      if(selection->mash && (original.Width!=256u || original.Height!=64u ||
         original.MipLevels!=1u ||
         (original.Format!=TEX_FORMAT_BC3_UNORM && original.Format!=TEX_FORMAT_BC3_UNORM_SRGB)))
        return nullptr;
      // PC art ownership is keyed by its actual native key or key group,
      // not by which legacy controller slot requested identical artwork.
      const PromptKey key{std::move(prompt_identity),
          original.Width,original.Height,original.MipLevels,window->base,original.Format};
      if(const auto it=pc_prompt_images.find(key);it!=pc_prompt_images.end())
        return it->second?it->second->GetDefaultView(TEXTURE_VIEW_SHADER_RESOURCE):nullptr;
      // Limit cache ownership. Current Draw SRBs retain their own references
      // independently; dropping a cache entry does not destroy a live image.
      if(pc_prompt_images.size()>=128u)pc_prompt_images.clear();
      std::vector<uint8_t> pixels;
      const auto fit=[&](const ui::OriginalPcUiImage& image,bool animated) {
        if(selection->mash) {
          if(animated)return ui::FitPcMashPromptImage(image.rgba,image.width,image.height,true,srgb);
          auto cell=ui::FitPcSingleKeyPromptImage(image.rgba,image.width,image.height,
                                                 64u,64u,token,srgb);
          return ui::FitPcMashPromptImage(cell,64u,64u,false,srgb);
        }
        if(!selection->directional && !selection->mouse_motion)
          return ui::FitPcSingleKeyPromptImage(image.rgba,image.width,image.height,
                                               original.Width,original.Height,token,srgb);
        return ui::FitPcPromptImage(image.rgba,image.width,image.height,
                                    original.Width,original.Height,srgb);
      };
      const auto asset=selection->asset;
      if(!asset.empty()) {
        // Prefer the private offline-decoded PC bank beside the EXE.
        const auto& bank=ui::InstalledPcPromptBank();
        if(const auto it=bank.find(ResourceHash(asset));it!=bank.end())
          pixels=fit(it->second,selection->mash);
        if(pixels.empty())try {
          const char* root=std::getenv("HULK_PC2008_UI_DIR");
          const auto folder=root&&*root?std::filesystem::path(root):std::filesystem::current_path();
          auto archive=folder/"textures(1).arc";
          if(!std::filesystem::is_regular_file(archive))archive=folder/"TEXTURES.ARC";
          const auto image=ui::LoadPcMenuArt(folder/"indexPC.ind",archive,asset);
          pixels=fit(image,selection->mash);
        } catch (...) {}
      }
      // Older HEORPCU1 installations contain the two mouse mash atlases
      // but not the F/Space ones. Use the actual static PC key art per
      // cell if necessary, never stretch a single image across all four.
      // Preserve the separate source ring and its shader unchanged.
      if(pixels.empty() && selection->mash) {
        const auto static_asset=ui::KnownPcPromptAsset(token);
        const auto& bank=ui::InstalledPcPromptBank();
        if(!static_asset.empty())
          if(const auto it=bank.find(ResourceHash(static_asset));it!=bank.end())
            pixels=fit(it->second,false);
        if(pixels.empty())
          pixels=ui::FitPcMashPromptImage(ui::RasterPcKeycap(token,64u,64u),64u,64u,false,srgb);
      }
      if(pixels.empty() && !selection->mouse_motion && !selection->mash)pixels=directional?
          ui::RasterPcDirectionalKeycaps(directions,original.Width,original.Height,srgb):
          ui::RasterPcKeycap(token,original.Width,original.Height);
      // Generic mouse motion has no keyboard equivalent. Do not generate
      // a fake LMB or MMB glyph if the authentic PC image is unavailable.
      if(pixels.empty())return nullptr;
      auto mips=ui::BuildPcPromptMips(std::move(pixels),original.Width,
                                        original.Height,original.MipLevels,srgb);
      if(mips.size()!=original.MipLevels)return nullptr;
      std::vector<TextureSubResData> data(window->count);
      for(size_t level=0;level<data.size();++level) {
        auto& mip=mips[window->base+level];
        if(prompt_format==TEX_FORMAT_BGRA8_UNORM || prompt_format==TEX_FORMAT_BGRA8_UNORM_SRGB)
          for(size_t i=0;i<mip.rgba.size();i+=4)std::swap(mip.rgba[i],mip.rgba[i+2]);
        data[level].pData=mip.rgba.data();data[level].Stride=mip.width*4u;
      }
      TextureDesc desc{};
      desc.Name="Native PC key in original EoR UI material";
      desc.Type=RESOURCE_DIM_TEX_2D;desc.Format=prompt_format;
      desc.Width=guest_width;desc.Height=guest_height;
      desc.ArraySize=1;desc.MipLevels=window->count;desc.SampleCount=1;
      desc.Usage=USAGE_IMMUTABLE;desc.BindFlags=BIND_SHADER_RESOURCE;
      TextureData initial{};initial.pSubResources=data.data();
      initial.NumSubresources=static_cast<uint32_t>(data.size());
      RefCntAutoPtr<ITexture> texture;
      device->CreateTexture(desc,&initial,&texture);
      auto view=texture?texture->GetDefaultView(TEXTURE_VIEW_SHADER_RESOURCE):nullptr;
      if(!view)return nullptr;
      pc_prompt_images.emplace(key,std::move(texture));
      return view;
    } catch (...) {return nullptr;}
  }
  std::map<MaterialKey,OriginalVulkanPipeline> pipeline_cache;
  std::optional<MaterialKey> prewarm_cursor;
  // The SAME authenticated surface/effect can legitimately change cull,
  // color write, depth and blend state between original Draw calls.
  std::map<PipelineVariantKey,OriginalVulkanPipeline> pipeline_variants;
  // Each original pass owns a unique mutable Vulkan descriptor binding.
  std::map<MaterialKey,Diligent::RefCntAutoPtr<Diligent::IShaderResourceBinding>>
      material_bindings;
  // Per actual guest frame/ordinal, with no shader remapping or inter-Draw
  // state inheritance. Only source-proven translator-used floats are packed.
  using DrawKey=std::pair<uint64_t,uint32_t>;
  // Original EFontShader writes a transient VB generation each frame.
  // Keep exact immutable native float4/index32 allocations until the
  // host GPU fence has COMPLETED, never while its Draw may be in flight.
  std::map<DrawKey,ui::UploadedLiveFontGeometry> font_uploads;
  struct RuntimeUpload {
    DiligentMeshUploadBackend* gpu=nullptr;
    std::vector<uint64_t> handles;
    MaterialKey material{};
    uint64_t position=0;
    ~RuntimeUpload(){if(gpu)for(uint64_t h:handles)if(h)gpu->ReleaseBuffer(h);}
  };
  std::map<DrawKey,std::unique_ptr<RuntimeUpload>> runtime_uploads;
  struct PackedConstants {
    std::vector<float> vertex,pixel;
    FloatRegisterAbi vs_abi=FloatRegisterAbi::External,ps_abi=FloatRegisterAbi::External;
    native::HostRasterWindow raster{};
    std::optional<uint32_t> stencil_reference;
    std::optional<std::array<float,4>> blend_constants;
    std::optional<PipelineVariantKey> variant;
    Diligent::RefCntAutoPtr<Diligent::IPipelineState> variant_pipeline;
    Diligent::RefCntAutoPtr<Diligent::IShaderResourceBinding> draw_bindings;
  };
  // Preflight admits a single source frame with consecutive zero-based
  // ordinals. Store constants in submission order instead of allocating
  // and searching a tree node for every Draw. The source frame is still
  // checked independently at consumption.
  std::vector<PackedConstants> packed_constants;
  size_t recorded_draws=0; // advance only after actual successful DrawIndexed
  std::array<char,512> preflight_failure{};
  // Last actual DrawIndexed rejection, consumed synchronously by the source replay bridge.
  std::array<char,512> draw_failure{};
  // Exact source-timeline rejection, kept separate from per-Draw preflight.
  std::array<char,512> timeline_failure{};
  OriginalTargetFailureWitness timeline_witness{};
  std::optional<OriginalOpenTargetPlan> armed_open_replay;
  std::optional<OriginalOpenTargetPlan> live_open_plan;
  bool CanStageLiveResources() const noexcept {
    return live_open_plan && scene_open && !finished && !source_resolve_recorded &&
        !frame_preflight_ready && recorded_draws==packed_constants.size() &&
        recorded_draws<live_open_plan->draws;
  }
  bool CanStageLiveDraw(uint64_t sequence,uint32_t ordinal) const noexcept {
    return CanStageLiveResources() && sequence==prepared_frame &&
        sequence==live_open_plan->sequence && ordinal>=recorded_draws && ordinal<live_open_plan->draws;
  }
  bool frame_preflight_ready=false;
  bool first_draw_depth_bound=false;
  uint64_t prepared_frame=0,last_composited_frame=0;
  bool scene_open=false,constants_ready=false,program_ready=false;
  bool textures_ready=false,finished=false;
  bool source_timeline_active=false;
  bool source_resolve_recorded=false;
  bool source_present_recorded=false;
  // One source frame can authorize at most one physical host Present attempt.
  bool composite_attempted=false;
};
} // namespace hulk::eor::gpu
