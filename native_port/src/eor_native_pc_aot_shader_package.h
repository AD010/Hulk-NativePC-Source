#pragma once

#include "eor_diligent_spirv_shaders.h"
#include "eor_spirv_bank.h"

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
    explicit NativePcAotShaderPackage(const std::filesystem::path& shader_bank);

    NativePcAotShaderPackage(const NativePcAotShaderPackage&)=delete;
    NativePcAotShaderPackage& operator=(const NativePcAotShaderPackage&)=delete;
    NativePcAotShaderPackage(NativePcAotShaderPackage&&)=delete;
    NativePcAotShaderPackage& operator=(NativePcAotShaderPackage&&)=delete;
    ~NativePcAotShaderPackage() noexcept;

    [[nodiscard]] std::size_t ShaderCount() const noexcept{return bank_.size();}
    [[nodiscard]] std::size_t VertexShaderCount() const noexcept{return bank_.vertex_count();}
    [[nodiscard]] std::size_t PixelShaderCount() const noexcept{return bank_.pixel_count();}
    [[nodiscard]] bool HasFullUsaCoverage() const noexcept{return bank_.HasFullUsaArchiveCoverage();}
    [[nodiscard]] const aot::ShaderBank& Bank() const noexcept{return bank_;}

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
    std::unique_ptr<gpu::DiligentAotShaderModules> modules_;
};

} // namespace hulk::eor::world
