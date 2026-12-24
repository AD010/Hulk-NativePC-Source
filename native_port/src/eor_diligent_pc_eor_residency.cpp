#include "eor_diligent_pc_eor_residency.h"

#include "RenderDevice.h"

#include <algorithm>
#include <mutex>
#include <stdexcept>
#include <tuple>
#include <utility>

namespace hulk::eor::gpu {

struct DiligentNativePcEorTextureResidency::State {
    State(Diligent::IRenderDevice* d,const textures::NativePcTexturePackage& p)
        :device(d),package(p) {}

    Diligent::RefCntAutoPtr<Diligent::IRenderDevice> device;
    const textures::NativePcTexturePackage& package;
    mutable std::mutex mutex;

    using Key=std::tuple<uint32_t,OriginalTextureColorSpace,OriginalTextureViewKind>;
    NativeTextureRetention<Key,UploadedEorTexture> textures{512u<<20,2048u};

    using RuntimeSource=std::weak_ptr<const xdk::RuntimePixelImage>;
    using RuntimeCache=std::map<RuntimeSource,
        std::weak_ptr<const UploadedEorTexture>,std::owner_less<RuntimeSource>>;
    // A single captured source generation can be used as 1D or 2D only
    // when the exact fetch contract allows it. Keep those SRVs disjoint.
    std::array<RuntimeCache,2> runtime_textures;
};

DiligentNativePcEorTextureResidency::DiligentNativePcEorTextureResidency(
    Diligent::IRenderDevice* device,
    const textures::NativePcTexturePackage& package)
    :state_(device?std::make_unique<State>(device,package):nullptr) {
    if(!state_ ||
       device->GetDeviceInfo().Type!=Diligent::RENDER_DEVICE_TYPE_VULKAN)
        throw std::invalid_argument(
            "NativePC EoR texture residency requires a Vulkan render device");
}

DiligentNativePcEorTextureResidency::~DiligentNativePcEorTextureResidency() noexcept=default;

std::shared_ptr<const UploadedEorTexture>
DiligentNativePcEorTextureResidency::Acquire(
    uint32_t hash,OriginalTextureColorSpace color_space,
    OriginalTextureViewKind view) {
    if(!state_ || !hash || color_space==OriginalTextureColorSpace::Unknown ||
       (view!=OriginalTextureViewKind::Native2D &&
        view!=OriginalTextureViewKind::NativeCube))
        throw std::invalid_argument(
            "NativePC EoR texture hash/color-space/view is not supported");

    const State::Key key{hash,color_space,view};
    std::lock_guard lock(state_->mutex);
    if(auto resident=state_->textures.Find(key))return resident;

    auto image=state_->package.Load(hash);
    if(!image)
        throw std::out_of_range(
            "Verified EoR texture hash is absent from textures.hpk");

    const auto pc_color=color_space==OriginalTextureColorSpace::SRGB
        ?NativePcTextureColorSpace::SRGB:NativePcTextureColorSpace::Linear;
    const auto pc_view=view==OriginalTextureViewKind::NativeCube
        ?NativePcTextureViewKind::Cube:NativePcTextureViewKind::Texture2D;
    auto uploaded=UploadNativePcDdsTexture(
        state_->device.RawPtr(),std::move(*image),pc_color,pc_view);

    if(uploaded.source_resource_hash!=hash || !uploaded.SRV() ||
       !uploaded.mip_levels || !uploaded.texture ||
       (view==OriginalTextureViewKind::NativeCube)!=
           (uploaded.view_kind==NativePcTextureViewKind::Cube))
        throw std::runtime_error(
            "NativePC DDS upload disagrees with verified original sampler identity");

    // The shared EoR binder consumes UploadedEorTexture. Preserve the exact
    // Vulkan allocation and format; do not reconstruct or resize the image.
    UploadedEorTexture eor{};
    eor.original_texture_hash=uploaded.source_resource_hash;
    eor.original_mip_levels=uploaded.mip_levels;
    eor.view_kind=view;
    eor.host_texture=uploaded.texture;
    eor.upload_payload_bytes=uploaded.upload_payload_bytes;
    if(eor.host_texture->GetDesc().Format==Diligent::TEX_FORMAT_R8_UNORM &&
       !eor.InitializeReplicatedR8View())
        throw std::runtime_error(
            "NativePC R8 DDS texture could not create its replicated shader view");
    if(!eor.SRV() ||
       eor.host_texture->GetDesc().MipLevels!=eor.original_mip_levels)
        throw std::runtime_error(
            "NativePC DDS upload did not retain its complete original mip chain");

    auto owner=std::make_shared<const UploadedEorTexture>(std::move(eor));
    state_->textures.Remember(key,owner,owner->upload_payload_bytes);
    return owner;
}

std::vector<OriginalDiligentSampler>
DiligentNativePcEorTextureResidency::BindMaterial(
    std::span<const VerifiedNativeMaterialImage> declared) {
    std::vector<VerifiedEorSampler> identities;
    identities.reserve(declared.size());
    for(const auto& entry:declared) {
        if(!entry.original_binding.original_texture_format_and_mips_verified ||
           entry.source_proven_color_space==OriginalTextureColorSpace::Unknown)
            throw std::invalid_argument(
                "NativePC EoR material has an unverified texture declaration");
        identities.push_back(entry.original_binding);
    }
    ValidateOriginalEorSamplers(identities);

    // Build the entire material residency set before the caller mutates any
    // shader binding. Failed or missing package images cannot leave a partial
    // SRB with some sampler variables already changed.
    std::vector<OriginalDiligentSampler> result;
    result.reserve(declared.size());
    for(const auto& entry:declared) {
        OriginalDiligentSampler sampler;
        sampler.identity=entry.original_binding;
        sampler.required_view=entry.shader_reflected_view;

        if(entry.original_binding.original_runtime_texture_guest_object) {
            const auto view=entry.shader_reflected_view;
            if(!entry.runtime_image ||
               entry.runtime_image->guest_object!=
                   entry.original_binding.original_runtime_texture_guest_object ||
               (view!=OriginalTextureViewKind::Native2D &&
                (view!=OriginalTextureViewKind::Native1D ||
                 !xdk::IsOriginalRuntime1DRow(entry.runtime_image->fetch))) ||
               entry.source_proven_color_space!=OriginalTextureColorSpace::Linear)
                throw std::invalid_argument(
                    "NativePC residency received inconsistent transient runtime image ownership");

            std::lock_guard lock(state_->mutex);
            const State::RuntimeSource source=entry.runtime_image;
            auto& cache=state_->runtime_textures[
                view==OriginalTextureViewKind::Native1D?1u:0u];
            if(const auto found=cache.find(source);found!=cache.end())
                sampler.uploaded=found->second.lock();
            if(!sampler.uploaded) {
                sampler.uploaded=UploadOriginalRuntimePixelImage(
                    state_->device.RawPtr(),*entry.runtime_image,view);
                if(cache.size()>=1024u) {
                    for(auto it=cache.begin();it!=cache.end();) {
                        if(it->first.expired() || it->second.expired())
                            it=cache.erase(it);
                        else ++it;
                    }
                }
                if(cache.size()<1024u)
                    cache.insert_or_assign(source,sampler.uploaded);
            }
        } else if(entry.original_binding.original_resolved_guest_object) {
            // A source Resolve is a render-target image with its own verified
            // scene graph. It is deliberately not looked up in textures.hpk.
            if(entry.runtime_image ||
               entry.shader_reflected_view!=OriginalTextureViewKind::Native2D ||
               entry.source_proven_color_space!=OriginalTextureColorSpace::Linear)
                throw std::invalid_argument(
                    "NativePC residency received an invalid source-Resolve sampler");
        } else {
            if(entry.runtime_image)
                throw std::invalid_argument(
                    "Archive material sampler unexpectedly owns a runtime image");
            sampler.uploaded=Acquire(
                entry.original_binding.original_texture_hash,
                entry.source_proven_color_space,
                entry.shader_reflected_view);
        }
        result.push_back(std::move(sampler));
    }
    return result;
}

std::size_t DiligentNativePcEorTextureResidency::ResidentCount() const noexcept {
    if(!state_)return 0;
    std::lock_guard lock(state_->mutex);
    return state_->textures.RetainedCount();
}

void DiligentNativePcEorTextureResidency::Clear() noexcept {
    if(!state_)return;
    std::lock_guard lock(state_->mutex);
    state_->textures.Clear();
    for(auto& cache:state_->runtime_textures)cache.clear();
}

} // namespace hulk::eor::gpu
