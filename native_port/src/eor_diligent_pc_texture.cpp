#include "eor_diligent_pc_texture.h"
#include <utility>
namespace hulk::eor::gpu {
namespace {
void ReplicateR8(Diligent::TextureViewDesc& desc) noexcept {
  using namespace Diligent;
  desc.Format=TEX_FORMAT_R8_UNORM;
  desc.Swizzle={TEXTURE_COMPONENT_SWIZZLE_R,TEXTURE_COMPONENT_SWIZZLE_R,
                TEXTURE_COMPONENT_SWIZZLE_R,TEXTURE_COMPONENT_SWIZZLE_R};
}
bool MatchesReplicatedR8(Diligent::ITextureView* view,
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
bool NativePcUploadedTexture::InitializeReplicatedR8View() {
  using namespace Diligent;
  if(!texture || texture->GetDesc().Format!=TEX_FORMAT_R8_UNORM ||
     !mip_levels || texture->GetDesc().MipLevels!=mip_levels)return false;
  TextureViewDesc desc{};
  desc.Name="NativePC R8 replicated shader view";
  desc.ViewType=TEXTURE_VIEW_SHADER_RESOURCE;
  desc.MostDetailedMip=0;desc.NumMipLevels=mip_levels;
  ReplicateR8(desc);
  RefCntAutoPtr<ITextureView> fresh;
  texture->CreateView(desc,&fresh);
  if(!MatchesReplicatedR8(fresh.RawPtr(),texture.RawPtr(),0,mip_levels))return false;
  replicated_r8_srv=std::move(fresh);
  return true;
}
Diligent::ITextureView* NativePcUploadedTexture::SRV() const noexcept {
  if(!texture)return nullptr;
  if(texture->GetDesc().Format==Diligent::TEX_FORMAT_R8_UNORM)
    return MatchesReplicatedR8(replicated_r8_srv.RawPtr(),texture.RawPtr(),0,mip_levels) ?
        replicated_r8_srv.RawPtr():nullptr;
  return texture->GetDefaultView(Diligent::TEXTURE_VIEW_SHADER_RESOURCE);
}
Diligent::ITextureView* NativePcUploadedTexture::MipSuffixSRV(uint32_t base,uint32_t count) const {
  if(!texture || !mip_views || base>=mip_levels ||
     count!=mip_levels-base || texture->GetDesc().MipLevels!=mip_levels ||
     base>=mip_views->views.size())return nullptr;
  if(!base)return SRV();
  std::lock_guard lock(mip_views->mutex);
  auto& cached=mip_views->views[base];
  const bool r8=texture->GetDesc().Format==Diligent::TEX_FORMAT_R8_UNORM;
  if(r8 && !SRV())return nullptr;
  if(cached && cached->GetTexture()==texture.RawPtr() &&
     (!r8 || MatchesReplicatedR8(cached.RawPtr(),texture.RawPtr(),base,count)))return cached.RawPtr();
  Diligent::TextureViewDesc desc{};
  desc.Name="NativePC streamed mip suffix";
  desc.ViewType=Diligent::TEXTURE_VIEW_SHADER_RESOURCE;
  desc.MostDetailedMip=base;desc.NumMipLevels=count;
  if(r8)ReplicateR8(desc);
  Diligent::RefCntAutoPtr<Diligent::ITextureView> fresh;
  texture->CreateView(desc,&fresh);
  if(!fresh || (r8 && !MatchesReplicatedR8(fresh.RawPtr(),texture.RawPtr(),base,count)))return nullptr;
  cached=std::move(fresh);
  return cached.RawPtr();
}
} // namespace hulk::eor::gpu
