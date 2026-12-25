#pragma once

// Optional DDS-cache-backed implementation of the shared verified EoR sampler
// residency interface. Archive image hashes resolve inside textures.hpk only
// when this optional cache provider is selected. The default original-asset
// provider is DiligentOriginalTextureResidency reading TEXTURES.ARC and
// TEXSTREAMS.ARC directly; draw/material/shader ownership remains source-verified.
#include "eor_diligent_pc_dds_upload.h"
#include "eor_diligent_texture_residency.h"
#include "eor_native_texture_retention.h"

#include <array>
#include <map>
#include <memory>
#include <tuple>

namespace Diligent { struct IRenderDevice; }

namespace hulk::eor::gpu {

class DiligentNativePcEorTextureResidency final
    : public DiligentEorTextureResidency {
public:
    DiligentNativePcEorTextureResidency(
        Diligent::IRenderDevice* device,
        const textures::NativePcTexturePackage& package);
    DiligentNativePcEorTextureResidency(
        const DiligentNativePcEorTextureResidency&)=delete;
    DiligentNativePcEorTextureResidency& operator=(
        const DiligentNativePcEorTextureResidency&)=delete;
    ~DiligentNativePcEorTextureResidency() noexcept override;

    // The only supported immutable package views are native 2D and cube.
    // Unsupported original dimensions fail closed rather than being sampled
    // through an incompatible host SRV.
    std::shared_ptr<const UploadedEorTexture> Acquire(
        uint32_t original_hash,
        OriginalTextureColorSpace source_proven_color_space,
        OriginalTextureViewKind shader_reflected_view);

    std::vector<OriginalDiligentSampler> BindMaterial(
        std::span<const VerifiedNativeMaterialImage> source_proven) override;
    std::size_t ResidentCount() const noexcept override;
    void Clear() noexcept override;

private:
    struct State;
    std::unique_ptr<State> state_;
};

} // namespace hulk::eor::gpu
