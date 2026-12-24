#include "eor_diligent_texture_residency.h"
#include "eor_archive_texture_retention.h"
#include "eor_diligent_xenos_textures.h"
#include "RenderDevice.h"
#include "RefCntAutoPtr.hpp"
#include <stdexcept>
#include <algorithm>
#include <mutex>
#include <tuple>
#include <utility>

namespace hulk::eor::gpu {
struct DiligentOriginalTextureResidency::State {
  State(Diligent::IRenderDevice* d,
        const textures::OriginalXboxTextureAssets& owner)
      :device(d),assets(owner){}
  Diligent::RefCntAutoPtr<Diligent::IRenderDevice> device;
  const textures::OriginalXboxTextureAssets& assets;
  // Texture cache is shared by loading/UI and source Draw preparation.
  // Hold this across both lookup and allocation to prevent duplicate GPU
  // images and invalidated map iterators when different threads request
  // the same original atlas at once.
  mutable std::mutex residency_mutex;
  using Key=std::tuple<uint32_t,OriginalTextureColorSpace,OriginalTextureViewKind>;
  // Host images can remain bound in materials even after LOD cache eviction.
  // Retain a bounded recent working set. Weak entries still deduplicate
  // images kept alive by actual materials. No active SRB is invalidated.
  ArchiveTextureRetention<Key,UploadedEorTexture> textures{512u<<20,2048u};
  using RuntimeSource=std::weak_ptr<const xdk::RuntimePixelImage>;
  // Control-block identity, not a raw guest pointer, identifies a verified
  // immutable generation. Neither side of this index pins retired images.
  using RuntimeCache=std::map<RuntimeSource,std::weak_ptr<const UploadedEorTexture>,
           std::owner_less<RuntimeSource>>;
  // Same captured generation may be sampled as 1D and 2D. Native image
  // dimensionality is part of the identity; never share their SRVs.
  std::array<RuntimeCache,2> runtime_textures;
};
DiligentOriginalTextureResidency::DiligentOriginalTextureResidency(
    Diligent::IRenderDevice* device,
    const textures::OriginalXboxTextureAssets& pinned_usa_assets)
    :state_(device ? std::make_unique<State>(device,pinned_usa_assets) : nullptr) {
  if(!state_ || device->GetDeviceInfo().Type!=Diligent::RENDER_DEVICE_TYPE_VULKAN)
    throw std::invalid_argument("Only native Vulkan EoR original texture residency supported");
}
DiligentOriginalTextureResidency::~DiligentOriginalTextureResidency() noexcept = default;
std::shared_ptr<const UploadedEorTexture> DiligentOriginalTextureResidency::Acquire(
    uint32_t hash, OriginalTextureColorSpace space,OriginalTextureViewKind view) {
  if(!hash || space==OriginalTextureColorSpace::Unknown ||
     (view!=OriginalTextureViewKind::Native2D &&
      view!=OriginalTextureViewKind::NativeX2DArray &&
      view!=OriginalTextureViewKind::Native1D &&
      view!=OriginalTextureViewKind::NativeCube))
    throw std::invalid_argument("Original EoR material color space/image dimension not proven");
  const State::Key key{hash,space,view};
  std::lock_guard lock(state_->residency_mutex);
  if(auto old=state_->textures.Find(key))return old;
  // Direct original resource loader verifies the pinned USA IND, LFXT
  // inline extent, real TexStreams mip sizes and source/format layout.
  auto original=state_->assets.LoadHash(hash);
  if(!original || !original->pinned_usa_index ||
     (view==OriginalTextureViewKind::NativeCube ? !original->verified_cube :
       (!original->verified_gpu_mips || !original->original_mip_plan ||
        !original->original_mip_plan->absolute_source_offsets_proven)))
    throw std::invalid_argument("Original USA EoR texture lacks complete source-proven mip chain");
  auto image=UploadVerifiedOriginalTexture(state_->device.RawPtr(),
                                           *original,space,view);
  if(image.original_texture_hash!=hash || !image.SRV() ||
     !image.original_mip_levels || image.view_kind!=view)
    throw std::runtime_error("Original EoR texture upload produced incompatible host SRV");
  auto holder=std::make_shared<const UploadedEorTexture>(std::move(image));
  state_->textures.Remember(key,holder,holder->upload_payload_bytes);
  return holder;
}
// Runtime images are immutable for this Draw and pinned by its SRB.
// Never place them in the archive hash cache: an object may be updated
// in place by the next frontend/video frame.
std::shared_ptr<const UploadedEorTexture> UploadOriginalRuntimePixelImage(
    Diligent::IRenderDevice* device,const xdk::RuntimePixelImage& image,
    OriginalTextureViewKind view) {
  using namespace Diligent;
  const bool one_dimensional=view==OriginalTextureViewKind::Native1D;
  if(!device || (view!=OriginalTextureViewKind::Native2D && !one_dimensional) ||
     (one_dimensional && !xdk::IsOriginalRuntime1DRow(image.fetch)) ||
     !xdk::MatchesRuntimePixelImage(image,image.guest_object,image.fetch))
    throw std::invalid_argument("Runtime pixel image capture inconsistent");
  TEXTURE_FORMAT format=TEX_FORMAT_UNKNOWN;
  switch(image.format) {
    case 2:format=TEX_FORMAT_R8_UNORM;break;
    case 6:format=(image.fetch[3]&0x7ffffu)==0xd10u ? TEX_FORMAT_RGBA8_UNORM : TEX_FORMAT_BGRA8_UNORM;break;
    case 18:format=TEX_FORMAT_BC1_UNORM;break;
    case 19:format=TEX_FORMAT_BC2_UNORM;break;
    case 20:format=TEX_FORMAT_BC3_UNORM;break;
    case 29:format=TEX_FORMAT_RGBA16_FLOAT;break;
    default:throw std::invalid_argument("Runtime pixel format unsupported");
  }
  if(one_dimensional && !image.lower_mips.empty())
    throw std::invalid_argument("Original runtime 1D row unexpectedly has lower mip levels");
  // Every real guest level is uploaded separately. Do not synthesize a
  // lower mip from the base image: the XDK fetch has already supplied the
  // exact address/layout and CaptureRuntimePixelImage retained those bytes.
  std::vector<std::vector<std::byte>> expanded;
  std::vector<TextureSubResData> subresources;
  subresources.reserve(1u+image.lower_mips.size());
  const bool opaque_alpha=xdk::RuntimePixelOpaqueAlpha(image);
  const auto append=[&](const std::vector<std::byte>& pixels,uint32_t row_pitch) {
    TextureSubResData sub{};
    sub.pData=pixels.data();sub.Stride=row_pitch;
    if(opaque_alpha) {
      expanded.push_back(pixels);
      for(size_t i=3;i<expanded.back().size();i+=4)expanded.back()[i]=std::byte{255};
      sub.pData=expanded.back().data();
    }
    subresources.push_back(sub);
  };
  append(image.pixels,image.row_pitch);
  for(const auto& mip:image.lower_mips)append(mip.pixels,mip.row_pitch);
  TextureDesc desc{};
  desc.Name="Original EoR captured runtime pixel mip chain";
  desc.Type=one_dimensional?RESOURCE_DIM_TEX_1D:RESOURCE_DIM_TEX_2D;
  desc.Width=image.width;desc.Height=image.height;
  desc.Format=format;desc.ArraySize=1;
  desc.MipLevels=static_cast<Uint32>(subresources.size());desc.SampleCount=1;
  desc.Usage=USAGE_IMMUTABLE;desc.BindFlags=BIND_SHADER_RESOURCE;
  TextureData data{};data.pSubResources=subresources.data();
  data.NumSubresources=static_cast<Uint32>(subresources.size());
  UploadedEorTexture result;
  result.original_runtime_texture_guest_object=image.guest_object;
  result.original_runtime_fetch=image.fetch;result.original_mip_levels=desc.MipLevels;
  result.view_kind=view;
  device->CreateTexture(desc,&data,&result.host_texture);
  if(format==TEX_FORMAT_R8_UNORM && !result.InitializeReplicatedR8View())
    throw std::runtime_error("Native runtime R8 replicated view unavailable");
  if(!result.host_texture || !result.SRV())
    throw std::runtime_error("Cannot upload captured original runtime pixels");
  return std::make_shared<const UploadedEorTexture>(std::move(result));
}
std::vector<OriginalDiligentSampler>
DiligentOriginalTextureResidency::BindMaterial(
    std::span<const VerifiedNativeMaterialImage> declared) {
  std::vector<VerifiedEorSampler> identities;
  identities.reserve(declared.size());
  for(const auto& entry:declared) {
    if(!entry.original_binding.original_texture_format_and_mips_verified ||
       entry.source_proven_color_space==OriginalTextureColorSpace::Unknown)
      throw std::invalid_argument("EoR material has unverified shader texture declaration");
    identities.push_back(entry.original_binding);
  }
  ValidateOriginalEorSamplers(identities);
  // Fail-safe: no shader variables are mutated in this step. Uploads are
  // resident for reuse; actual SRB binding happens only after ALL images pass.
  std::vector<OriginalDiligentSampler> result;
  result.reserve(declared.size());
  for(const auto& entry:declared) {
    OriginalDiligentSampler sampler;
    sampler.identity=entry.original_binding;
    sampler.required_view=entry.shader_reflected_view;
    if(entry.original_binding.original_runtime_texture_guest_object) {
      if(!entry.runtime_image ||
         entry.runtime_image->guest_object!=entry.original_binding.original_runtime_texture_guest_object ||
         (entry.shader_reflected_view!=OriginalTextureViewKind::Native2D &&
          (entry.shader_reflected_view!=OriginalTextureViewKind::Native1D ||
           !xdk::IsOriginalRuntime1DRow(entry.runtime_image->fetch))) ||
         entry.source_proven_color_space!=OriginalTextureColorSpace::Linear)
        throw std::invalid_argument("Runtime pixel sampler ownership inconsistent");
      {
        std::lock_guard lock(state_->residency_mutex);
        const State::RuntimeSource source=entry.runtime_image;
        auto& cache=state_->runtime_textures[entry.shader_reflected_view==OriginalTextureViewKind::Native1D?1u:0u];
        if(const auto found=cache.find(source);found!=cache.end())
          sampler.uploaded=found->second.lock();
        if(!sampler.uploaded) {
          sampler.uploaded=UploadOriginalRuntimePixelImage(state_->device,*entry.runtime_image,entry.shader_reflected_view);
          if(cache.size()>=1024u)
            for(auto it=cache.begin();it!=cache.end();) {
              if(it->first.expired() || it->second.expired())it=cache.erase(it);
              else ++it;
            }
          if(cache.size()<1024u)
            cache.insert_or_assign(source,sampler.uploaded);
        }
      }
    } else if(entry.original_binding.original_resolved_guest_object) {
      if(entry.runtime_image || entry.shader_reflected_view!=OriginalTextureViewKind::Native2D ||
         entry.source_proven_color_space!=OriginalTextureColorSpace::Linear)
        throw std::invalid_argument("Original full Resolve must use native linear 2D SRV");
    } else {
      if(entry.runtime_image)throw std::invalid_argument("Archive sampler has unrelated runtime image");
      sampler.uploaded=Acquire(entry.original_binding.original_texture_hash,
                               entry.source_proven_color_space,
                               entry.shader_reflected_view);
    }
    result.push_back(std::move(sampler));
  }
  return result;
}
std::size_t DiligentOriginalTextureResidency::ResidentCount() const noexcept {
  if(!state_)return 0;
  std::lock_guard lock(state_->residency_mutex);
  return state_->textures.RetainedCount();
}
void DiligentOriginalTextureResidency::Clear() noexcept {
  if(!state_)return;
  std::lock_guard lock(state_->residency_mutex);
  state_->textures.Clear();
  for(auto& cache:state_->runtime_textures)cache.clear();
}
} // namespace hulk::eor::gpu
