#include "eor_native_pc_aot_shader_package.h"

#include <stdexcept>

namespace hulk::eor::world {

NativePcAotShaderPackage::NativePcAotShaderPackage(
    const std::filesystem::path& shader_bank) {
    bank_.Load(shader_bank);
    if(!bank_.HasFullUsaArchiveCoverage())
        throw std::invalid_argument(
            "NativePC requires the complete USA AOT shader bank: "
            "2597 vertex + 2597 pixel modules");
}

NativePcAotShaderPackage::~NativePcAotShaderPackage() noexcept = default;

void NativePcAotShaderPackage::AttachVulkanDevice(Diligent::IRenderDevice* device) {
    if(!device)throw std::invalid_argument("NativePC AOT shader package requires a live Diligent Vulkan device");
    if(modules_)
        throw std::logic_error("NativePC AOT shader package already owns a Vulkan device generation");
    modules_=std::make_unique<gpu::DiligentAotShaderModules>(device);
}

Diligent::IShader* NativePcAotShaderPackage::GetOrCreate(
    const aot::Digest& digest,aot::Stage stage) {
    if(!modules_)
        throw std::logic_error("NativePC AOT shader package has no Vulkan device");
    if(!bank_.Find(digest,stage))
        throw std::invalid_argument("NativePC original shader SHA/stage is absent from the full AOT bank");
    return modules_->GetOrCreate(bank_,digest,stage);
}

std::size_t NativePcAotShaderPackage::ResidentModuleCount() const noexcept {
    return modules_ ? modules_->ModuleCount() : 0u;
}

void NativePcAotShaderPackage::ClearAfterGpuCompletion() noexcept {
    if(modules_) {
        modules_->Clear();
        modules_.reset();
    }
    bank_.Clear();
}

} // namespace hulk::eor::world
