#include "eor_diligent_pc_texture_residency.h"
#include "RenderDevice.h"
#include <mutex>
#include <stdexcept>
#include <tuple>
#include <utility>
namespace hulk::eor::gpu {
struct DiligentNativePcTextureResidency::State {
 State(Diligent::IRenderDevice* d,const textures::NativePcTexturePackage& p)
  :device(d),package(p){}
 Diligent::RefCntAutoPtr<Diligent::IRenderDevice> device;
 const textures::NativePcTexturePackage& package;
 mutable std::mutex mutex;
 using Key=std::tuple<uint32_t,OriginalTextureColorSpace,OriginalTextureViewKind>;
 ArchiveTextureRetention<Key,UploadedEorTexture> images{512u<<20,2048u};
};
DiligentNativePcTextureResidency::DiligentNativePcTextureResidency(
    Diligent::IRenderDevice* device,const textures::NativePcTexturePackage& package)
 :state_(device?std::make_unique<State>(device,package):nullptr) {
 if(!state_ || device->GetDeviceInfo().Type!=Diligent::RENDER_DEVICE_TYPE_VULKAN)
  throw std::invalid_argument("Native PC texture residency requires Vulkan device");
}
DiligentNativePcTextureResidency::~DiligentNativePcTextureResidency() noexcept=default;
std::shared_ptr<const UploadedEorTexture> DiligentNativePcTextureResidency::Acquire(
    uint32_t hash,OriginalTextureColorSpace color_space,OriginalTextureViewKind view) {
 if(!state_ || !hash || color_space==OriginalTextureColorSpace::Unknown ||
    (view!=OriginalTextureViewKind::Native2D && view!=OriginalTextureViewKind::NativeCube))
  throw std::invalid_argument("Native PC texture cache key invalid");
 const State::Key key{hash,color_space,view};
 std::lock_guard lock(state_->mutex);
 if(auto resident=state_->images.Find(key))return resident;
 auto image=state_->package.Load(hash);
 if(!image)throw std::out_of_range("Texture hash is absent from native PC package");
 auto uploaded=UploadNativePcDdsTexture(state_->device.RawPtr(),std::move(*image),color_space,view);
 if(uploaded.original_texture_hash!=hash || !uploaded.SRV() ||
    !uploaded.original_mip_levels || uploaded.view_kind!=view)
  throw std::runtime_error("Native PC texture cache upload identity mismatch");
 auto owner=std::make_shared<const UploadedEorTexture>(std::move(uploaded));
 state_->images.Remember(key,owner,owner->upload_payload_bytes);
 return owner;
}
size_t DiligentNativePcTextureResidency::ResidentCount() const noexcept {
 if(!state_)return 0;
 std::lock_guard lock(state_->mutex);
 return state_->images.RetainedCount();
}
void DiligentNativePcTextureResidency::Clear() noexcept {
 if(!state_)return;
 std::lock_guard lock(state_->mutex);
 state_->images.Clear();
}
} // namespace hulk::eor::gpu
