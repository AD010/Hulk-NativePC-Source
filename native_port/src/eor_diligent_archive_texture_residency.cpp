#include "eor_diligent_archive_texture_residency.h"

#include "eor_archive_texture_retention.h"
#include "eor_diligent_xenos_textures.h"
#include "RenderDevice.h"
#include "RefCntAutoPtr.hpp"

#include <mutex>
#include <stdexcept>
#include <tuple>
#include <utility>

namespace hulk::eor::gpu {

bool IsVerifiedOriginalArchiveTextureRequest(
    const textures::OriginalTexture& original,
    OriginalTextureColorSpace color_space,
    OriginalTextureViewKind view) noexcept {
  if(!original.hash || original.source_record.hash!=original.hash ||
     !original.pinned_usa_index || color_space==OriginalTextureColorSpace::Unknown)
    return false;
  if(view==OriginalTextureViewKind::NativeCube)
    return color_space==OriginalTextureColorSpace::Linear &&
        original.verified_cube.has_value() &&
        original.original_inline_section.has_value() &&
        !original.original_stream.has_value();
  if(view!=OriginalTextureViewKind::Native2D &&
     view!=OriginalTextureViewKind::NativeX2DArray &&
     view!=OriginalTextureViewKind::Native1D)
    return false;
  return !original.verified_cube.has_value() &&
      original.original_mip_plan.has_value() &&
      original.original_mip_plan->absolute_source_offsets_proven &&
      original.verified_gpu_mips.has_value();
}

struct DiligentOriginalArchiveTextureResidency::State {
  State(Diligent::IRenderDevice* render_device,
        const textures::OriginalXboxTextureAssets& owner)
      :device(render_device),assets(owner){}

  Diligent::RefCntAutoPtr<Diligent::IRenderDevice> device;
  const textures::OriginalXboxTextureAssets& assets;
  mutable std::mutex mutex;
  using Key=std::tuple<std::uint32_t,OriginalTextureColorSpace,
                       OriginalTextureViewKind>;
  ArchiveTextureRetention<Key,UploadedEorTexture> textures{512u<<20,2048u};
};

DiligentOriginalArchiveTextureResidency::DiligentOriginalArchiveTextureResidency(
    Diligent::IRenderDevice* device,
    const textures::OriginalXboxTextureAssets& pinned_usa_assets)
    :state_(device?std::make_unique<State>(device,pinned_usa_assets):nullptr) {
  if(!state_ || device->GetDeviceInfo().Type!=Diligent::RENDER_DEVICE_TYPE_VULKAN)
    throw std::invalid_argument(
        "Original IND/ARC texture residency requires a native Vulkan device");
}

DiligentOriginalArchiveTextureResidency::~DiligentOriginalArchiveTextureResidency() noexcept=default;

std::shared_ptr<const UploadedEorTexture>
DiligentOriginalArchiveTextureResidency::Acquire(
    std::uint32_t hash,OriginalTextureColorSpace color_space,
    OriginalTextureViewKind view) {
  if(!hash || color_space==OriginalTextureColorSpace::Unknown ||
     (view!=OriginalTextureViewKind::Native2D &&
      view!=OriginalTextureViewKind::NativeX2DArray &&
      view!=OriginalTextureViewKind::Native1D &&
      view!=OriginalTextureViewKind::NativeCube))
    throw std::invalid_argument(
        "Original USA archive texture identity/color space/view is not proven");

  const State::Key key{hash,color_space,view};
  std::lock_guard lock(state_->mutex);
  if(auto resident=state_->textures.Find(key))return resident;

  auto original=state_->assets.LoadHash(hash);
  if(!original || !IsVerifiedOriginalArchiveTextureRequest(*original,color_space,view))
    throw std::invalid_argument(
        "Original USA texture lacks the source proof required by its Vulkan image view");

  auto uploaded=UploadVerifiedOriginalTexture(
      state_->device.RawPtr(),*original,color_space,view);
  if(uploaded.original_texture_hash!=hash || !uploaded.SRV() ||
     !uploaded.original_mip_levels || uploaded.view_kind!=view)
    throw std::runtime_error(
        "Original IND/ARC texture upload produced an incompatible Vulkan SRV");

  auto owner=std::make_shared<const UploadedEorTexture>(std::move(uploaded));
  state_->textures.Remember(key,owner,owner->upload_payload_bytes);
  return owner;
}

std::size_t DiligentOriginalArchiveTextureResidency::ResidentCount() const noexcept {
  if(!state_)return 0;
  std::lock_guard lock(state_->mutex);
  return state_->textures.RetainedCount();
}

void DiligentOriginalArchiveTextureResidency::Clear() noexcept {
  if(!state_)return;
  std::lock_guard lock(state_->mutex);
  state_->textures.Clear();
}

} // namespace hulk::eor::gpu
