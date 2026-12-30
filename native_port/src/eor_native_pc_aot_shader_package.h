#pragma once

#include "eor_diligent_spirv_shaders.h"
#include "eor_spirv_bank.h"
#include "eor_effect_catalog.h"
#include "eor_shader_reflection.h"
#include "eor_original_shader_samplers.h"

#include <cstddef>
#include <filesystem>
#include <memory>

namespace Diligent {
struct IRenderDevice;
struct IShader;
}

namespace hulk::eor::world {

// Loads the complete, prevalidated USA EoR AOT bank as a NativePC runtime
// package. The bank is keyed only by original Xenos source SHA-256 + stage;
// it does not contain Xenos command streams or depend on guest shader objects.
class NativePcAotShaderPackage final {
public:
    NativePcAotShaderPackage(
        const std::filesystem::path& shader_bank,
        const std::filesystem::path& effect_catalog={},
        const std::filesystem::path& shader_reflection={},
        const std::filesystem::path& original_sampler_catalog={});

    NativePcAotShaderPackage(const NativePcAotShaderPackage&)=delete;
    NativePcAotShaderPackage& operator=(const NativePcAotShaderPackage&)=delete;
    NativePcAotShaderPackage(NativePcAotShaderPackage&&)=delete;
    NativePcAotShaderPackage& operator=(NativePcAotShaderPackage&&)=delete;
    ~NativePcAotShaderPackage() noexcept;

    [[nodiscard]] std::size_t ShaderCount() const noexcept{return bank_.size();}
    [[nodiscard]] std::size_t VertexShaderCount() const noexcept{return bank_.vertex_count();}
    [[nodiscard]] std::size_t PixelShaderCount() const noexcept{return bank_.pixel_count();}
    [[nodiscard]] bool HasFullUsaCoverage() const noexcept{return bank_.HasFullUsaArchiveCoverage();}
    [[nodiscard]] std::size_t EffectCount() const noexcept{return effects_.EffectCount();}
    [[nodiscard]] std::size_t EffectPassCandidateCount() const noexcept{return effects_.PairCount();}
    [[nodiscard]] std::size_t ReflectionShaderCount() const noexcept{return reflection_.size();}
    [[nodiscard]] std::size_t OriginalSamplerShaderCount() const noexcept{return samplers_.ShaderCount();}
    // This only validates an offline ordinal source candidate. It does not
    // establish that the live game Draw selected this effect/pass.
    [[nodiscard]] bool HasEffectPassCandidate(
        uint32_t effect_hash,uint32_t pass_index,
        const aot::Digest& vertex,const aot::Digest& pixel) const noexcept;
    [[nodiscard]] const aot::ReflectedShader* FindOriginalReflection(
        const aot::Digest& source,aot::Stage stage) const noexcept;
    [[nodiscard]] const std::vector<aot::OriginalXdkShaderSampler>*
        FindOriginalXdkSamplerDeclarations(
            const aot::Digest& source,aot::Stage stage) const noexcept;
    [[nodiscard]] const aot::ShaderBank& Bank() const noexcept{return bank_;}
    [[nodiscard]] const aot::EffectCatalog& Effects() const noexcept{return effects_;}
    [[nodiscard]] const aot::ReflectionBank& Reflection() const noexcept{return reflection_;}
    [[nodiscard]] const aot::OriginalXdkShaderSamplers& Samplers() const noexcept{return samplers_;}

    // Device attachment is explicit and must occur on the owning Vulkan
    // render thread after a native IRenderDevice exists.
    void AttachVulkanDevice(Diligent::IRenderDevice* device);
    [[nodiscard]] bool HasVulkanDevice() const noexcept{return modules_!=nullptr;}
    [[nodiscard]] Diligent::IShader* GetOrCreate(
        const aot::Digest& original_source_sha256,aot::Stage stage);
    [[nodiscard]] std::size_t ResidentModuleCount() const noexcept;

    // Call only after the device completion fence proves no cached module or
    // PSO can still reference the package's current device generation.
    void ClearAfterGpuCompletion() noexcept;

private:
    aot::ShaderBank bank_;
    aot::EffectCatalog effects_;
    aot::ReflectionBank reflection_;
    aot::OriginalXdkShaderSamplers samplers_;
    std::unique_ptr<gpu::DiligentAotShaderModules> modules_;
};

} // namespace hulk::eor::world
