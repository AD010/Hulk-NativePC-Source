#include "eor_diligent_texture.h"
#include <stdexcept>
#include <utility>
namespace hulk::eor::gpu {
namespace {
void ReplicateOriginalR8(Diligent::TextureViewDesc& desc) noexcept {
  using namespace Diligent;
  desc.Format=TEX_FORMAT_R8_UNORM;
  desc.Swizzle={TEXTURE_COMPONENT_SWIZZLE_R,TEXTURE_COMPONENT_SWIZZLE_R,
                TEXTURE_COMPONENT_SWIZZLE_R,TEXTURE_COMPONENT_SWIZZLE_R};
}
bool MatchesReplicatedOriginalR8(Diligent::ITextureView* view,
    const Diligent::ITexture* owner,uint32_t base,uint32_t count) noexcept {
  using namespace Diligent;
  if(!view || !owner || view->GetTexture()!=owner)return false;
  const auto& desc=view->GetDesc();
  const auto& swizzle=desc.Swizzle;
  return desc.ViewType==TEXTURE_VIEW_SHADER_RESOURCE &&
      desc.Format==TEX_FORMAT_R8_UNORM && desc.MostDetailedMip==base &&
      desc.NumMipLevels==count &&
      (swizzle.R==TEXTURE_COMPONENT_SWIZZLE_R || swizzle.R==TEXTURE_COMPONENT_SWIZZLE_IDENTITY) &&
      swizzle.G==TEXTURE_COMPONENT_SWIZZLE_R &&
      swizzle.B==TEXTURE_COMPONENT_SWIZZLE_R &&
      swizzle.A==TEXTURE_COMPONENT_SWIZZLE_R;
}
}
bool UploadedEorTexture::InitializeReplicatedR8View() {
  using namespace Diligent;
  if(!host_texture || host_texture->GetDesc().Format!=TEX_FORMAT_R8_UNORM ||
     !original_mip_levels || host_texture->GetDesc().MipLevels!=original_mip_levels)
    return false;
  TextureViewDesc desc{};
  desc.Name="Original EoR native R8 replicated shader view";
  desc.ViewType=TEXTURE_VIEW_SHADER_RESOURCE;
  desc.MostDetailedMip=0;
  desc.NumMipLevels=original_mip_levels;
  ReplicateOriginalR8(desc);
  RefCntAutoPtr<ITextureView> fresh;
  host_texture->CreateView(desc,&fresh);
  if(!MatchesReplicatedOriginalR8(fresh.RawPtr(),host_texture.RawPtr(),0,original_mip_levels))return false;
  replicated_r8_srv=std::move(fresh);
  return true;
}
Diligent::ITextureView* UploadedEorTexture::SRV() const noexcept {
  if(!host_texture)return nullptr;
  if(host_texture->GetDesc().Format==Diligent::TEX_FORMAT_R8_UNORM)
    return MatchesReplicatedOriginalR8(replicated_r8_srv.RawPtr(),host_texture.RawPtr(),0,original_mip_levels) ?
        replicated_r8_srv.RawPtr():nullptr;
  return host_texture->GetDefaultView(Diligent::TEXTURE_VIEW_SHADER_RESOURCE);
}
Diligent::ITextureView* UploadedEorTexture::MipSuffixSRV(uint32_t base,uint32_t count) const {
  if(!host_texture || !mip_views || base>=original_mip_levels ||
     count!=original_mip_levels-base ||
     host_texture->GetDesc().MipLevels!=original_mip_levels ||
     base>=mip_views->views.size())return nullptr;
  if(!base)return SRV();
  std::lock_guard lock(mip_views->mutex);
  auto& cached=mip_views->views[base];
  const bool r8=host_texture->GetDesc().Format==Diligent::TEX_FORMAT_R8_UNORM;
  if(r8 && !SRV())return nullptr;
  if(cached && cached->GetTexture()==host_texture.RawPtr() &&
     (!r8 || MatchesReplicatedOriginalR8(cached.RawPtr(),host_texture.RawPtr(),base,count)))return cached.RawPtr();
  Diligent::TextureViewDesc desc{};
  desc.Name="Original EoR streamed mip suffix";
  desc.ViewType=Diligent::TEXTURE_VIEW_SHADER_RESOURCE;
  desc.MostDetailedMip=base;desc.NumMipLevels=count;
  if(r8)ReplicateOriginalR8(desc);
  Diligent::RefCntAutoPtr<Diligent::ITextureView> fresh;
  host_texture->CreateView(desc,&fresh);
  if(!fresh || (r8 && !MatchesReplicatedOriginalR8(fresh.RawPtr(),host_texture.RawPtr(),base,count)))return nullptr;
  cached=std::move(fresh);
  return cached.RawPtr();
}
} // namespace hulk::eor::gpu
