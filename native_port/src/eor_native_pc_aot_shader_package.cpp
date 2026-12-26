#include "eor_native_pc_aot_shader_package.h"

#include <stdexcept>

namespace hulk::eor::world {

NativePcAotShaderPackage::NativePcAotShaderPackage(
    const std::filesystem::path& shader_bank,
    const std::filesystem::path& effect_catalog,
    const std::filesystem::path& shader_reflection,
    const std::filesystem::path& original_sampler_catalog) {
    bank_.Load(shader_bank);
    if(!bank_.HasFullUsaArchiveCoverage())
        throw std::invalid_argument(
            "NativePC requires the complete USA AOT shader bank: "
            "2597 vertex + 2597 pixel modules");
    if(effect_catalog.empty() || shader_reflection.empty() ||
       original_sampler_catalog.empty())
        throw std::invalid_argument(
            "NativePC AOT package requires HEORMAT2, HEORREF1 and HEORSMP1 metadata");
    effects_.Load(effect_catalog);
    reflection_.Load(shader_reflection);
    samplers_.Load(original_sampler_catalog);

    if(effects_.EffectCount()!=231u || effects_.PairCount()!=2597u ||
       effects_.ShaderCount()!=bank_.size())
        throw std::invalid_argument("NativePC HEORMAT2 does not cover the complete USA shader pair census");
    if(reflection_.size()!=bank_.size())
        throw std::invalid_argument("NativePC HEORREF1 does not cover all USA shader sources");
    if(samplers_.ShaderCount()!=bank_.size())
        throw std::invalid_argument("NativePC HEORSMP1 does not cover all USA shader sources");

    // Cross-validate every source pair against the SPIR-V, reflection and
    // sampler indexes. Equal record counts alone are not proof that the four
    // catalogs describe the same USA shader identities and stages.
    std::size_t validated_pairs=0;
    effects_.ForEachPair([&](uint32_t,const uint32_t,
        const aot::Digest& vertex,const aot::Digest& pixel) {
        if(!bank_.Find(vertex,aot::Stage::Vertex) ||
           !bank_.Find(pixel,aot::Stage::Pixel) ||
           !reflection_.Find(vertex,aot::Stage::Vertex) ||
           !reflection_.Find(pixel,aot::Stage::Pixel) ||
           !samplers_.Find(vertex,aot::Stage::Vertex) ||
           !samplers_.Find(pixel,aot::Stage::Pixel))
            throw std::invalid_argument(
                "NativePC USA effect pair is missing a stage-matched AOT/reflection/sampler record");
        ++validated_pairs;
    });
    if(validated_pairs!=2597u)
        throw std::invalid_argument("NativePC HEORMAT2 source pair census changed");
}

NativePcAotShaderPackage::~NativePcAotShaderPackage() noexcept = default;

bool NativePcAotShaderPackage::HasEffectPassCandidate(
    uint32_t effect_hash,uint32_t pass_index,
    const aot::Digest& vertex,const aot::Digest& pixel) const noexcept {
    return effects_.HasPair(effect_hash,pass_index,vertex,pixel);
}

const aot::ReflectedShader* NativePcAotShaderPackage::FindOriginalReflection(
    const aot::Digest& source,aot::Stage stage) const noexcept {
    return reflection_.Find(source,stage);
}

const std::vector<aot::OriginalXdkShaderSampler>*
NativePcAotShaderPackage::FindOriginalXdkSamplerDeclarations(
    const aot::Digest& source,aot::Stage stage) const noexcept {
    return samplers_.Find(source,stage);
}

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
