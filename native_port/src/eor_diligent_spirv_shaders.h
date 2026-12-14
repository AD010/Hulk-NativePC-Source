#pragma once
// Native EoR AOT shader modules: original Xenos shader SHA -> immutable
// host Vulkan SPIR-V module. Does not translate PM4, emulate EDRAM, invent
// fixed-function state or compile arbitrary guest GPU commands at runtime.
#include "eor_spirv_bank.h"
#include "eor_rectlist_spirv_builder.h"
#include "eor_depth20e4_mode.h"
#include "eor_resolve_texel_extents.h"
#include <cstddef>
#include <cstdint>
#include <memory>

namespace Diligent {
struct IRenderDevice;
struct IShader;
struct IPipelineState;
struct GraphicsPipelineDesc;
struct IDeviceContext;
struct IShaderResourceBinding;
}

namespace hulk::eor::gpu {
enum class FloatRegisterAbi { External, Unused, Direct256 };
// Depth20e4Mode is declared in eor_depth20e4_mode.h.
class DiligentAotShaderModules final {
 public:
  // Caller owns the Vulkan render thread; this cache keeps its own device ref.
  explicit DiligentAotShaderModules(Diligent::IRenderDevice* device);
  DiligentAotShaderModules(const DiligentAotShaderModules&) = delete;
  DiligentAotShaderModules& operator=(const DiligentAotShaderModules&) = delete;
  ~DiligentAotShaderModules() noexcept;

  // Returns a native GPU shader compiled from the *verified* owner's
  // original SPIR-V bank. Reused effects share the same shader object.
  // Failure never creates fallback, magenta or placeholder shaders.
  Diligent::IShader* GetOrCreate(const aot::ShaderBank& bank,
                                const aot::Digest& original_source_sha256,
                                aot::Stage stage,uint64_t xenos_gamma_component_mask=0,bool rect_nonpolygonal=false,
                                bool rect_perspective_disabled=false,Depth20e4Mode depth20e4=Depth20e4Mode::None,
                                uint8_t original_render_target_gamma_mask=0);
  // Immutable GPU PSOs may be shared by exact shader-module and graphics
  // state identity. The caller must allocate a fresh mutable SRB per owner.
  // An optional, already verified, resource-free post-VS geometry stage
  // is a separate PSO identity; ordinary VS/PS draws never use it.
  void CreateOrReuseOriginalGraphicsPipeline(Diligent::IShader* vertex,
      Diligent::IShader* pixel,const Diligent::GraphicsPipelineDesc& graphics,
      Diligent::IPipelineState** result,Diligent::IShader* geometry=nullptr);
  Diligent::IShader* GetPositionOnlyRectGeometry();
  Diligent::IShader* GetRectGeometry(std::span<const rectlist::SmoothVarying> signature);
  FloatRegisterAbi GetFloatRegisterAbi(const aot::ShaderBank& bank,
      const aot::Digest& digest,aot::Stage stage,uint64_t xenos_gamma_component_mask=0,
      bool rect_nonpolygonal=false,bool rect_perspective_disabled=false,Depth20e4Mode depth20e4=Depth20e4Mode::None,
      uint8_t original_render_target_gamma_mask=0);
  // Immediately before CommitShaderResources, rename the stage's dynamic
  // uniform allocation. Earlier draws retain their previous GPU contents.
  void BindDirectFloatRegisters(Diligent::IDeviceContext* context,
      Diligent::IShaderResourceBinding* resources,aot::Stage stage,
      std::span<const float> registers);
  // Stage-local logical texel extents for verified scaled Resolve inputs.
  // Old AOT modules without this optional reflected UBO remain unchanged.
  void BindResolveTexelExtents(Diligent::IDeviceContext* context,
      Diligent::IShaderResourceBinding* resources,aot::Stage stage,
      const ResolveTexelExtents& extents);
  // Only after successful native Present, on the owning render thread.
  void CheckpointDriverCache() noexcept;
  // Only the default (unspecialized) native module, not a PSO or Draw proof.
  bool HasBaseModule(const aot::Digest& digest,aot::Stage stage) const noexcept;
  std::size_t ModuleCount() const noexcept;
  void Clear() noexcept; // only after GPU completion fence
 private:
  struct State;
  std::unique_ptr<State> state_;
};
} // namespace hulk::eor::gpu
