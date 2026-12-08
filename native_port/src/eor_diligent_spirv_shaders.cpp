#include "eor_diligent_spirv_shaders.h"
#include "eor_spirv_cube_gamma.h"
#include "eor_spirv_rectlist_interface.h"
#include "eor_spirv_sample_depth20e4.h"
#include "eor_rectlist_front_facing.h"
#include "eor_original_pipeline_key.h"
#include "eor_native_pipeline_cache_file.h"
#include "PipelineStateCache.h"
#include <tuple>
#include "volk.h"
#include "RenderDeviceVk.h"
#include "RenderDevice.h"
#include "DeviceContext.h"
#include "ShaderResourceBinding.h"
#include "Buffer.h"
#include <cstring>
#include <string_view>
#include "Shader.h"
#include "RefCntAutoPtr.hpp"
#include <cstdint>
#include <map>
#include <optional>
#include <algorithm>
#include <stdexcept>
#include <string>
#include <utility>
#include <filesystem>
#include <fstream>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace hulk::eor::gpu {
namespace {
constexpr size_t kRegisterFileBytes=256*4*sizeof(float);
#ifdef _WIN32
std::filesystem::path NativePipelineCachePath(const Diligent::GraphicsAdapterInfo& adapter) {
  // Local user data, never a writable original game directory. Device
  // separation avoids replacing a discrete GPU's cache on an iGPU run.
  std::wstring local(32768,L'\0');
  const DWORD size=GetEnvironmentVariableW(L"LOCALAPPDATA",local.data(),static_cast<DWORD>(local.size()));
  if(!size || size>=local.size())return {};
  local.resize(size);
  std::filesystem::path root(local);
  if(!root.is_absolute())return {};
  return root/"SEGA"/"The Incredible Hulk"/"Cache"/
      ("eor-vulkan-v1-"+std::to_string(adapter.VendorId)+"-"+std::to_string(adapter.DeviceId)+".bin");
}
#endif
const char* FloatBufferName(aot::Stage stage) {
  return stage==aot::Stage::Vertex ? "HulkVertexConstants" : "HulkPixelConstants";
}
const char* ResolveExtentBufferName(aot::Stage stage) {
  return stage==aot::Stage::Vertex ? "HulkVertexResolveExtents" : "HulkPixelResolveExtents";
}
FloatRegisterAbi ReflectFloatAbi(Diligent::IShader& shader,aot::Stage stage,bool& resolve_extents) {
  using namespace Diligent;
  bool direct=false,external=false;
  for(Uint32 i=0;i<shader.GetResourceCount();++i) {
    ShaderResourceDesc resource{};
    shader.GetResourceDesc(i,resource);
    if(resource.Type!=SHADER_RESOURCE_TYPE_CONSTANT_BUFFER) {
      if(resource.Type!=SHADER_RESOURCE_TYPE_TEXTURE_SRV && resource.Type!=SHADER_RESOURCE_TYPE_SAMPLER)
        external=true;
      continue;
    }
    const std::string_view name=resource.Name ? resource.Name : "";
    if(name=="HulkSharedConstants")continue;
    if(name==ResolveExtentBufferName(stage)) {
      const auto* block=shader.GetConstantBufferDesc(i);
      if(resolve_extents || resource.ArraySize!=1 || !block ||
         block->Size!=sizeof(ResolveTexelExtents) || block->NumVariables!=1 || !block->pVariables)
        throw std::invalid_argument("Unexpected Resolve texel extent block");
      const auto& value=block->pVariables[0];
      if(!value.Name || std::string_view(value.Name)!="HulkResolveExtents" || value.Offset!=0 ||
         value.ArraySize!=16 || value.Class!=SHADER_CODE_VARIABLE_CLASS_VECTOR ||
         value.BasicType!=SHADER_CODE_BASIC_TYPE_FLOAT || value.NumRows*value.NumColumns!=4 ||
         value.NumMembers)
        throw std::invalid_argument("Resolve texel extent block must contain float4[16]");
      resolve_extents=true;continue;
    }
    if(name!=FloatBufferName(stage)) {
      external=true;
      continue;
    }
    auto* block=shader.GetConstantBufferDesc(i);
    if(direct || resource.ArraySize!=1 || !block || block->Size!=kRegisterFileBytes ||
       block->NumVariables!=1 || !block->pVariables)
      throw std::invalid_argument("Unexpected original stage float block");
    const auto& value=block->pVariables[0];
    const char* member=stage==aot::Stage::Vertex ? "HulkVertexFloats" : "HulkPixelFloats";
    if(!value.Name || std::string_view(value.Name)!=member || value.Offset!=0 ||
       value.ArraySize!=256 || value.Class!=SHADER_CODE_VARIABLE_CLASS_VECTOR ||
       value.BasicType!=SHADER_CODE_BASIC_TYPE_FLOAT || value.NumRows*value.NumColumns!=4 ||
       value.NumMembers)
      throw std::invalid_argument("Original stage register file must contain float4[256]");
    direct=true;
  }
  if(direct && external)throw std::invalid_argument("Ambiguous original shader constant ABI");
  return direct ? FloatRegisterAbi::Direct256 : external ? FloatRegisterAbi::External : FloatRegisterAbi::Unused;
}
} // namespace
struct DiligentAotShaderModules::State {
  explicit State(Diligent::IRenderDevice* p) : device{p} {}
  Diligent::RefCntAutoPtr<Diligent::IRenderDevice> device;
  struct Module { Diligent::RefCntAutoPtr<Diligent::IShader> shader; FloatRegisterAbi floats; };
  using ShaderKey=std::tuple<aot::Digest,aot::Stage,uint16_t,bool,bool,Depth20e4Mode>;
  std::map<ShaderKey,Module> modules;
  // No-op RECTLIST variants are aliases, not additional shader objects.
  // Both maps are owned by the same device generation.
  std::map<ShaderKey,ShaderKey> module_aliases;
  Diligent::RefCntAutoPtr<Diligent::IShader> rectangle_position;
  std::map<rectlist::SmoothInterface,Diligent::RefCntAutoPtr<Diligent::IShader>> rectangle_smooth;
  struct CachedGraphics {
    OriginalGraphicsPipelineKey key;
    Diligent::RefCntAutoPtr<Diligent::IPipelineState> pipeline;
    // The optional post-VS module is not owned by the original VS/PS bank.
    // Keep its identity alive as long as the corresponding PSO is cached.
    Diligent::RefCntAutoPtr<Diligent::IShader> geometry;
  };
  // The shader pointers are owned by modules for this whole GPU generation.
  // Never share a mutable SRB: texture/constant state remains per Draw.
  using GraphicsStages=std::tuple<Diligent::IShader*,Diligent::IShader*,Diligent::IShader*>;
  std::map<GraphicsStages,std::vector<CachedGraphics>> graphics;
  size_t graphics_count=0;
  // Keep one recent overflow PSO when the permanent cache is saturated.
  // Like the hot-path reuse in EdgeOfTimeRecomp, this avoids rebuilding
  // consecutive identical graphics state without sharing mutable SRBs.
  GraphicsStages overflow_stages{};
  std::optional<CachedGraphics> overflow_graphics;
  Diligent::RefCntAutoPtr<Diligent::IPipelineStateCache> driver_cache;
  std::filesystem::path cache_path;
  bool driver_cache_dirty=false;
  cache::CheckpointThrottle checkpoint;
  void OpenDriverCache() noexcept;
  void SaveDriverCache() noexcept;
  Diligent::RefCntAutoPtr<Diligent::IBuffer> vertex_floats,pixel_floats;
  Diligent::RefCntAutoPtr<Diligent::IBuffer> vertex_resolve_extents,pixel_resolve_extents;
};
void DiligentAotShaderModules::State::OpenDriverCache() noexcept {
  try {
    Diligent::PipelineStateCacheCreateInfo ci{};
    ci.Desc.Name="EoR native Vulkan pipeline cache";
    std::vector<std::byte> bytes;
#ifdef _WIN32
    const auto& adapter=device->GetAdapterInfo();
    cache_path=NativePipelineCachePath(adapter);
    bytes=cache::Read(cache_path,adapter.VendorId,adapter.DeviceId);
#endif
    // The pinned Vulkan implementation also validates the driver UUID.
    // This is only a hint to the driver, never a substitute for exact PSO
    // identity, source shader validation or material binding.
    if(!bytes.empty()) {
      ci.pCacheData=bytes.data();
      ci.CacheDataSize=static_cast<Diligent::Uint32>(bytes.size());
    }
    try {device->CreatePipelineStateCache(ci,&driver_cache);}
    catch (...) {driver_cache.Release();}
    if(!driver_cache && ci.pCacheData) {
      ci.pCacheData=nullptr;ci.CacheDataSize=0;
      device->CreatePipelineStateCache(ci,&driver_cache);
    }
  } catch (...) {driver_cache.Release();}
}
void DiligentAotShaderModules::State::SaveDriverCache() noexcept {
#ifdef _WIN32
  if(!driver_cache_dirty || !driver_cache || cache_path.empty())return;
  try {
    Diligent::RefCntAutoPtr<Diligent::IDataBlob> blob;
    driver_cache->GetData(&blob);
    if(!blob || !blob->GetConstDataPtr() ||
       blob->GetSize()>cache::kMaxBytes)return;
    const auto& adapter=device->GetAdapterInfo();
    const std::span<const std::byte> bytes{
        static_cast<const std::byte*>(blob->GetConstDataPtr()),blob->GetSize()};
    if(!cache::ValidHeader(bytes,adapter.VendorId,adapter.DeviceId))return;
    std::error_code error;
    std::filesystem::create_directories(cache_path.parent_path(),error);
    if(error)return;
    auto temporary=cache_path;
    temporary+=L".tmp."+std::to_wstring(GetCurrentProcessId())+L"."+
        std::to_wstring(reinterpret_cast<uintptr_t>(this));
    if(!cache::Write(temporary,bytes)) {
      std::filesystem::remove(temporary,error);
      return;
    }
    if(!MoveFileExW(temporary.c_str(),cache_path.c_str(),
                    MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)) {
      std::filesystem::remove(temporary,error);
      return;
    }
    driver_cache_dirty=false;
  } catch (...) { /* Cache I/O may not interfere with renderer shutdown. */ }
#endif
}
DiligentAotShaderModules::DiligentAotShaderModules(Diligent::IRenderDevice* device)
    : state_(device ? std::make_unique<State>(device) : nullptr) {
  if(!device || device->GetDeviceInfo().Type != Diligent::RENDER_DEVICE_TYPE_VULKAN)
    throw std::invalid_argument("Original EoR SPIR-V shader modules require Vulkan");
  state_->OpenDriverCache();
}
DiligentAotShaderModules::~DiligentAotShaderModules() noexcept {
  if(state_)state_->SaveDriverCache();
}
Diligent::IShader* DiligentAotShaderModules::GetOrCreate(
    const aot::ShaderBank& bank, const aot::Digest& digest, aot::Stage stage,uint16_t xbox_cube_gamma_mask,bool rect_nonpolygonal,
    bool rect_perspective_disabled,Depth20e4Mode depth20e4) {
  if(stage!=aot::Stage::Vertex && stage!=aot::Stage::Pixel)
    throw std::invalid_argument("Unsupported original EoR Vulkan shader stage");
  const bool implicit_sample=depth20e4==Depth20e4Mode::NearestEvenImplicitMSAA;
  if(depth20e4!=Depth20e4Mode::None && !implicit_sample &&
     (stage!=aot::Stage::Pixel || (depth20e4!=Depth20e4Mode::Truncate && depth20e4!=Depth20e4Mode::NearestEven &&
        depth20e4!=Depth20e4Mode::NearestEvenExplicitMSAA)))
    throw std::invalid_argument("20e4 depth conversion requires a supported compiled variant");
  if(implicit_sample && (rect_nonpolygonal || xbox_cube_gamma_mask))
    throw std::invalid_argument("Implicit D24FS8 sample variant unsupported");
  if(xbox_cube_gamma_mask && stage!=aot::Stage::Pixel)throw std::invalid_argument("Cube gamma requires a pixel program");
  if(rect_nonpolygonal && stage!=aot::Stage::Pixel)
    throw std::invalid_argument("RECTLIST face specialization requires pixel stage");
  if(rect_perspective_disabled && !rect_nonpolygonal)
    throw std::invalid_argument("Missing RECTLIST interpolation state");
  const auto key=std::make_tuple(digest,stage,xbox_cube_gamma_mask,rect_nonpolygonal,rect_perspective_disabled,depth20e4);
  if(const auto alias=state_->module_aliases.find(key);alias!=state_->module_aliases.end())
    return state_->modules.at(alias->second).shader.RawPtr();
  auto existing=state_->modules.find(key);
  if(existing!=state_->modules.end())return existing->second.shader.RawPtr();
  // Feature support belongs to the immutable physical device generation.
  // A published module has already passed this check; do not repeat a
  // Vulkan dispatch lookup and feature query on every shader cache hit.
  if(implicit_sample) {
    using namespace Diligent;
    RefCntAutoPtr<IRenderDeviceVk> vk_device(state_->device.RawPtr(),IID_RenderDeviceVk);
    if(!vk_device || !vkGetInstanceProcAddr)
      throw std::invalid_argument("Implicit D24FS8 sample variant unsupported");
    const auto get_features=reinterpret_cast<PFN_vkGetPhysicalDeviceFeatures>(
        vkGetInstanceProcAddr(vk_device->GetVkInstance(),"vkGetPhysicalDeviceFeatures"));
    VkPhysicalDeviceFeatures features{};
    if(!get_features)throw std::invalid_argument("D24FS8 sample feature query unavailable");
    get_features(vk_device->GetVkPhysicalDevice(),&features);
    if(!features.sampleRateShading)throw std::invalid_argument("D24FS8 sample shading unavailable");
  }
  // A real native frame needs exactly its source-proven VS/PS, not all
  // 5194 unrelated original shader variants. ReplayAotScene verifies the
  // requested shader identities and effect/technique before BeginScene.
  // Never synthesize or substitute an absent original shader.
  const auto* binary=bank.Find(digest,stage);
  if(!binary || binary->spirv.size()<5 || binary->spirv.front()!=0x07230203u)
    throw std::invalid_argument("Original EoR shader identity missing or wrong stage");
  // ShaderBank::Load already checked SPIR-V header, instruction extents
  // and vertex/fragment entry points. The Vulkan driver still validates
  // full module semantics; a driver rejection does not change the cache.
  std::string name=stage==aot::Stage::Vertex ?
       "EoR original Vulkan VS" : "EoR original Vulkan PS";
  Diligent::ShaderCreateInfo desc;
  desc.Desc.Name=name.c_str();
  desc.Desc.ShaderType=stage==aot::Stage::Vertex ?
       Diligent::SHADER_TYPE_VERTEX : Diligent::SHADER_TYPE_PIXEL;
  desc.Desc.UseCombinedTextureSamplers=false;
  desc.EntryPoint="main";
  desc.LoadConstantBufferReflection=true;
  std::optional<aot::RectStageInterface> signature;
  if(rect_nonpolygonal) {
    signature=aot::InspectRectStageInterface(binary->spirv,4u);
    if(!signature)throw std::invalid_argument("RECTLIST fragment interface unsupported");
    if(signature->sample) {
      using namespace Diligent;
      RefCntAutoPtr<IRenderDeviceVk> vk_device(state_->device.RawPtr(),IID_RenderDeviceVk);
      if(!vk_device || !vkGetInstanceProcAddr)
        throw std::invalid_argument("RECTLIST Sample feature query unavailable");
      const auto get_features=reinterpret_cast<PFN_vkGetPhysicalDeviceFeatures>(
          vkGetInstanceProcAddr(vk_device->GetVkInstance(),"vkGetPhysicalDeviceFeatures"));
      VkPhysicalDeviceFeatures features{};
      if(!get_features)throw std::invalid_argument("RECTLIST Sample feature query unavailable");
      get_features(vk_device->GetVkPhysicalDevice(),&features);
      // Reviewed Diligent patch 0012 enables this exact supported feature.
      if(!features.sampleRateShading)
        throw std::invalid_argument("RECTLIST Sample interpolation unsupported by device");
    }
    const bool needs_affine=rect_perspective_disabled && !signature->perspective_inputs.empty();
    const bool needs_rect=signature->front_facing || needs_affine;
    const auto canonical=std::make_tuple(digest,stage,xbox_cube_gamma_mask,needs_rect,needs_affine,depth20e4);
    if(canonical!=key) {
      // Check Sample support above even when the bytecode needs no change.
      // Canonical keys can only remove a flag; recursion therefore terminates.
      auto* shared=GetOrCreate(bank,digest,stage,xbox_cube_gamma_mask,needs_rect,needs_affine,depth20e4);
      if(!shared || !state_->modules.contains(canonical))
        throw std::logic_error("RECTLIST canonical module unavailable");
      state_->module_aliases.emplace(key,canonical);
      return shared;
    }
  }
  auto lowered=xbox_cube_gamma_mask ? aot::LowerOriginalCubeGamma(binary->spirv,xbox_cube_gamma_mask) : std::vector<uint32_t>{};
  if(signature) {
    if(signature->front_facing) {
      const auto specialized=aot::RectFrontFacingConstantTrue(
          xbox_cube_gamma_mask?std::span<const uint32_t>(lowered):std::span<const uint32_t>(binary->spirv));
      if(!specialized)throw std::invalid_argument("RECTLIST FrontFacing lowering unsupported");
      lowered=*specialized;
    }
    if(rect_perspective_disabled && !signature->perspective_inputs.empty()) {
      auto linear=aot::RectDisablePerspectiveInterpolation(lowered.empty() ? binary->spirv : lowered);
      if(!linear)throw std::invalid_argument("Unverified RECTLIST fragment interpolation interface");
      lowered=std::move(*linear);
    }
  }
  if(depth20e4!=Depth20e4Mode::None) {
    auto quantized=implicit_sample && stage==aot::Stage::Vertex ?
        aot::LowerVertexSampleDepth20e4(binary->spirv) :
        aot::LowerFragmentDepth20e4(lowered.empty()?binary->spirv:lowered,
          depth20e4!=Depth20e4Mode::Truncate,depth20e4==Depth20e4Mode::NearestEvenExplicitMSAA,implicit_sample);
    if(!quantized)throw std::invalid_argument(implicit_sample && stage==aot::Stage::Vertex ?
        "Unverified D24FS8 vertex sample-depth interface" :
        depth20e4==Depth20e4Mode::NearestEvenExplicitMSAA ?
        "D24FS8 MSAA explicit depth interface unverified" :
        "Unverified D24FS8 shader depth interface");
    lowered=std::move(*quantized);
  }
  const auto& code=!lowered.empty() ? lowered : binary->spirv;
  desc.ByteCode=code.data();
  desc.ByteCodeSize=code.size()*sizeof(uint32_t);
  Diligent::RefCntAutoPtr<Diligent::IShader> shader;
  state_->device->CreateShader(desc,&shader);
  if(!shader)
    throw std::runtime_error("Vulkan rejected original EoR shader SPIR-V");
  // A non-null object is not a readiness guarantee. Wait only on cache
  // misses, before reflection or publishing the module to the Draw path.
  if(shader->GetStatus(true)!=Diligent::SHADER_STATUS_READY)
    throw std::runtime_error("Original EoR shader did not compile successfully");
  bool resolve_extents=false;
  const auto abi=ReflectFloatAbi(*shader.RawPtr(),stage,resolve_extents);
  auto& extent_buffer=stage==aot::Stage::Vertex ? state_->vertex_resolve_extents : state_->pixel_resolve_extents;
  if(resolve_extents && !extent_buffer) {
    Diligent::BufferDesc descriptor{};
    descriptor.Name=ResolveExtentBufferName(stage);
    descriptor.BindFlags=Diligent::BIND_UNIFORM_BUFFER;
    descriptor.Size=sizeof(ResolveTexelExtents);
    descriptor.Usage=Diligent::USAGE_DYNAMIC;
    descriptor.CPUAccessFlags=Diligent::CPU_ACCESS_WRITE;
    state_->device->CreateBuffer(descriptor,nullptr,&extent_buffer);
    if(!extent_buffer)throw std::runtime_error("Resolve texel extent uniform allocation failed");
  }
  auto& buffer=stage==aot::Stage::Vertex ? state_->vertex_floats : state_->pixel_floats;
  if(abi==FloatRegisterAbi::Direct256 && !buffer) {
    Diligent::BufferDesc descriptor{};
    descriptor.Name=FloatBufferName(stage);
    descriptor.BindFlags=Diligent::BIND_UNIFORM_BUFFER;
    descriptor.Size=kRegisterFileBytes;
    descriptor.Usage=Diligent::USAGE_DYNAMIC;
    descriptor.CPUAccessFlags=Diligent::CPU_ACCESS_WRITE;
    state_->device->CreateBuffer(descriptor,nullptr,&buffer);
    if(!buffer)throw std::runtime_error("Original stage uniform allocation failed");
  }
  auto [it,added]=state_->modules.emplace(key,State::Module{std::move(shader),abi});
  if(!added)throw std::logic_error("Duplicate native EoR shader cache key");
  return it->second.shader.RawPtr();
}
Diligent::IShader* DiligentAotShaderModules::GetPositionOnlyRectGeometry() {
  using namespace Diligent;
  if(state_->rectangle_position)return state_->rectangle_position.RawPtr();
  if(state_->device->GetDeviceInfo().Features.GeometryShaders!=DEVICE_FEATURE_STATE_ENABLED)
    throw std::invalid_argument("Native RECTLIST geometry feature unavailable");
  ShaderCreateInfo desc{};
  desc.Desc.Name="EoR verified position-only rectangle";
  desc.Desc.ShaderType=SHADER_TYPE_GEOMETRY;
  desc.EntryPoint="main";
  const auto code=rectlist::BuildSmoothRectangleSpirv({});
  desc.ByteCode=code.data();
  desc.ByteCodeSize=code.size()*sizeof(uint32_t);
  RefCntAutoPtr<IShader> shader;
  state_->device->CreateShader(desc,&shader);
  if(!shader || shader->GetStatus(true)!=SHADER_STATUS_READY ||
     shader->GetResourceCount()!=0u)
    throw std::runtime_error("Native RECTLIST geometry module rejected");
  state_->rectangle_position=std::move(shader);
  return state_->rectangle_position.RawPtr();
}
Diligent::IShader* DiligentAotShaderModules::GetRectGeometry(
    std::span<const rectlist::SmoothVarying> signature) {
  using namespace Diligent;
  if(!rectlist::ValidSmoothInterface(signature))
    throw std::invalid_argument("Native RECTLIST smooth interface invalid");
  if(signature.empty())return GetPositionOnlyRectGeometry();
  if(state_->device->GetDeviceInfo().Features.GeometryShaders!=DEVICE_FEATURE_STATE_ENABLED)
    throw std::invalid_argument("Native RECTLIST geometry feature unavailable");
  rectlist::SmoothInterface key(signature.begin(),signature.end());
  if(const auto found=state_->rectangle_smooth.find(key);found!=state_->rectangle_smooth.end())
    return found->second.RawPtr();
  // The standalone device creation patch enables shaderClipDistance only
  // where the physical device supports it. Check feature and limit before
  // creating a geometry module with a ClipDistance capability.
  if(const auto clips=rectlist::RectClipDistanceCount(signature)) {
    RefCntAutoPtr<IRenderDeviceVk> vk_device(state_->device.RawPtr(),IID_RenderDeviceVk);
    if(!vk_device || !vkGetInstanceProcAddr)
      throw std::invalid_argument("Native RECTLIST clip feature unavailable");
    const auto get_features=reinterpret_cast<PFN_vkGetPhysicalDeviceFeatures>(
        vkGetInstanceProcAddr(vk_device->GetVkInstance(),"vkGetPhysicalDeviceFeatures"));
    const auto get_properties=reinterpret_cast<PFN_vkGetPhysicalDeviceProperties>(
        vkGetInstanceProcAddr(vk_device->GetVkInstance(),"vkGetPhysicalDeviceProperties"));
    if(!get_features || !get_properties)
      throw std::invalid_argument("Native RECTLIST clip feature query unavailable");
    VkPhysicalDeviceFeatures features{};
    VkPhysicalDeviceProperties properties{};
    get_features(vk_device->GetVkPhysicalDevice(),&features);
    get_properties(vk_device->GetVkPhysicalDevice(),&properties);
    if(!features.shaderClipDistance || clips>properties.limits.maxClipDistances ||
       clips>properties.limits.maxCombinedClipAndCullDistances)
      throw std::invalid_argument("Native RECTLIST clip feature or limit unsupported");
  }
  const auto code=rectlist::BuildSmoothRectangleSpirv(signature);
  ShaderCreateInfo desc{};
  desc.Desc.Name="EoR verified smooth rectangle";
  desc.Desc.ShaderType=SHADER_TYPE_GEOMETRY;
  desc.EntryPoint="main";
  desc.ByteCode=code.data();
  desc.ByteCodeSize=code.size()*sizeof(uint32_t);
  RefCntAutoPtr<IShader> shader;
  state_->device->CreateShader(desc,&shader);
  if(!shader || shader->GetStatus(true)!=SHADER_STATUS_READY ||
     shader->GetResourceCount()!=0u)
    throw std::runtime_error("Native RECTLIST smooth geometry module rejected");
  return state_->rectangle_smooth.emplace(std::move(key),std::move(shader)).first->second.RawPtr();
}
void DiligentAotShaderModules::CreateOrReuseOriginalGraphicsPipeline(
    Diligent::IShader* vertex,Diligent::IShader* pixel,
    const Diligent::GraphicsPipelineDesc& graphics,Diligent::IPipelineState** result,
    Diligent::IShader* geometry) {
  using namespace Diligent;
  if(!pixel) {
    // Vulkan permits a vertex-only raster pipeline, but never replace
    // a color-writing/alpha-tested pass with an absent fragment program.
    const auto& ds=graphics.DepthStencilDesc;
    // An absent fragment stage is valid only without color writes.
    // Execute the original vertex and raster work even without depth.
    if(graphics.NumRenderTargets>DILIGENT_MAX_RENDER_TARGETS ||
       ((ds.DepthEnable || ds.StencilEnable) && graphics.DSVFormat==TEX_FORMAT_UNKNOWN) ||
       (!ds.DepthEnable && ds.DepthWriteEnable) ||
       graphics.BlendDesc.AlphaToCoverageEnable)
      throw std::invalid_argument("Original vertex-only pipeline has invalid attachment state");
    for(Uint32 i=0;i<graphics.NumRenderTargets;++i)
      if(graphics.BlendDesc.RenderTargets[graphics.BlendDesc.IndependentBlendEnable?i:0].RenderTargetWriteMask!=COLOR_MASK_NONE)
        throw std::invalid_argument("Original vertex-only pipeline writes color");
  }
  if(!result || *result || !vertex || graphics.pRenderPass ||
     !graphics.InputLayout.NumElements || !graphics.InputLayout.LayoutElements ||
     graphics.InputLayout.NumElements>DILIGENT_MAX_LAYOUT_ELEMENTS)
    throw std::invalid_argument("Invalid original graphics pipeline request");
  // A post-VS rectangle stage consumes exactly three vertices. The
  // caller still has to prove the original draw and stage interface.
  if(geometry && (geometry->GetDesc().ShaderType!=SHADER_TYPE_GEOMETRY ||
       graphics.PrimitiveTopology!=PRIMITIVE_TOPOLOGY_TRIANGLE_LIST ||
       state_->device->GetDeviceInfo().Features.GeometryShaders!=DEVICE_FEATURE_STATE_ENABLED))
    throw std::invalid_argument("Invalid original post-VS geometry stage");
  const State::GraphicsStages stages{vertex,pixel,geometry};
  const auto found=state_->graphics.find(stages);
  if(found!=state_->graphics.end()) {
    auto& entries=found->second;
    for(size_t i=0;i<entries.size();++i) {
      if(!entries[i].key.Matches(graphics))continue;
      // Hot PSO first; reorder only owning cache records, never GPU state.
      if(i)std::swap(entries[0],entries[i]);
      *result=entries.front().pipeline.RawPtr();
      (*result)->AddRef();
      return;
    }
  }
  if(state_->overflow_graphics && state_->overflow_stages==stages &&
     state_->overflow_graphics->key.Matches(graphics)) {
    *result=state_->overflow_graphics->pipeline.RawPtr();
    (*result)->AddRef();
    return;
  }
  if(geometry && (geometry->GetStatus(true)!=SHADER_STATUS_READY || geometry->GetResourceCount()!=0))
    throw std::invalid_argument("Original post-VS stage must be ready and resource-free");
  GraphicsPipelineStateCreateInfo ci{};
  ci.PSODesc.Name="EoR original source-verified Vulkan effect";
  ci.PSODesc.PipelineType=PIPELINE_TYPE_GRAPHICS;
  ci.PSODesc.ResourceLayout.DefaultVariableType=SHADER_RESOURCE_VARIABLE_TYPE_MUTABLE;
  ci.pVS=vertex;ci.pPS=pixel;ci.pGS=geometry;ci.GraphicsPipeline=graphics;
  ci.pPSOCache=state_->driver_cache.RawPtr();
  RefCntAutoPtr<IPipelineState> pipeline;
  state_->device->CreateGraphicsPipelineState(ci,&pipeline);
  // Only publish a fully compiled PSO. A failed asynchronous creation
  // must not poison either cache or reach original Draw/SRB creation.
  // Cache hits still return without status polling or additional waits.
  if(!pipeline || pipeline->GetStatus(true)!=PIPELINE_STATE_STATUS_READY)return;
  if(state_->driver_cache)state_->driver_cache_dirty=true;
  // Bounded generation cache plus one hot overflow entry. Returned PSOs
  // keep their own reference; replacing the cache's reference does not
  // invalidate a material or variant already holding the pipeline.
  try {
    if(state_->graphics_count<4096u &&
       (found==state_->graphics.end() || found->second.size()<32u)) {
      // Construct the owning record before insertion; on allocation failure
      // do not leave an empty cache bucket with an unowned geometry pointer.
      State::CachedGraphics entry{OriginalGraphicsPipelineKey(graphics),pipeline,RefCntAutoPtr<IShader>{geometry}};
      if(found==state_->graphics.end()) {
        std::vector<State::CachedGraphics> entries;
        entries.push_back(std::move(entry));
        state_->graphics.emplace(stages,std::move(entries));
      } else {
        auto& entries=found->second;
        entries.push_back(std::move(entry));
        if(entries.size()>1)std::swap(entries.front(),entries.back());
      }
      ++state_->graphics_count;
    } else {
      State::CachedGraphics hot{OriginalGraphicsPipelineKey(graphics),pipeline,RefCntAutoPtr<IShader>{geometry}};
      state_->overflow_graphics.emplace(std::move(hot));
      state_->overflow_stages=stages;
    }
  } catch (...) { /* Optional cache allocation must not lose a valid PSO. */ }
  *result=pipeline.Detach();
}
FloatRegisterAbi DiligentAotShaderModules::GetFloatRegisterAbi(
    const aot::ShaderBank& bank,const aot::Digest& digest,aot::Stage stage,uint16_t xbox_cube_gamma_mask,
    bool rect_nonpolygonal,bool rect_perspective_disabled,Depth20e4Mode depth20e4) {
  GetOrCreate(bank,digest,stage,xbox_cube_gamma_mask,rect_nonpolygonal,rect_perspective_disabled,depth20e4);
  const auto key=std::make_tuple(digest,stage,xbox_cube_gamma_mask,rect_nonpolygonal,rect_perspective_disabled,depth20e4);
  const auto alias=state_->module_aliases.find(key);
  return state_->modules.at(alias==state_->module_aliases.end()?key:alias->second).floats;
}
void DiligentAotShaderModules::BindDirectFloatRegisters(Diligent::IDeviceContext* context,
    Diligent::IShaderResourceBinding* resources,aot::Stage stage,std::span<const float> registers) {
  using namespace Diligent;
  if(!context || !resources || (stage!=aot::Stage::Vertex && stage!=aot::Stage::Pixel) ||
     registers.size_bytes()!=kRegisterFileBytes)
    throw std::invalid_argument("Incomplete captured shader register file");
  auto* buffer=(stage==aot::Stage::Vertex ? state_->vertex_floats : state_->pixel_floats).RawPtr();
  auto* var=resources->GetVariableByName(
      stage==aot::Stage::Vertex ? SHADER_TYPE_VERTEX : SHADER_TYPE_PIXEL,FloatBufferName(stage));
  if(!buffer || !var)throw std::invalid_argument("Missing original float buffer binding");
  void* mapped=nullptr;
  context->MapBuffer(buffer,MAP_WRITE,MAP_FLAG_DISCARD,mapped);
  if(!mapped)throw std::runtime_error("Could not map original float register file");
  std::memcpy(mapped,registers.data(),registers.size_bytes());
  context->UnmapBuffer(buffer,MAP_WRITE);
  if(var->Get()!=buffer)var->Set(buffer,SET_SHADER_RESOURCE_FLAG_ALLOW_OVERWRITE);
}
void DiligentAotShaderModules::BindResolveTexelExtents(Diligent::IDeviceContext* context,
    Diligent::IShaderResourceBinding* resources,aot::Stage stage,const ResolveTexelExtents& extents) {
  using namespace Diligent;
  if(!context || !resources || (stage!=aot::Stage::Vertex && stage!=aot::Stage::Pixel))
    throw std::invalid_argument("Invalid Resolve texel extent binding");
  auto* buffer=(stage==aot::Stage::Vertex ? state_->vertex_resolve_extents : state_->pixel_resolve_extents).RawPtr();
  auto* var=resources->GetVariableByName(
      stage==aot::Stage::Vertex ? SHADER_TYPE_VERTEX : SHADER_TYPE_PIXEL,ResolveExtentBufferName(stage));
  if(!var)return;
  if(!buffer)throw std::runtime_error("Missing reflected Resolve extent uniform");
  void* mapped=nullptr;
  context->MapBuffer(buffer,MAP_WRITE,MAP_FLAG_DISCARD,mapped);
  if(!mapped)throw std::runtime_error("Could not map Resolve texel extents");
  std::memcpy(mapped,extents.data(),sizeof(extents));
  context->UnmapBuffer(buffer,MAP_WRITE);
  if(var->Get()!=buffer)var->Set(buffer,SET_SHADER_RESOURCE_FLAG_ALLOW_OVERWRITE);
}
void DiligentAotShaderModules::CheckpointDriverCache() noexcept {
#ifdef _WIN32
  if(state_ && state_->driver_cache_dirty && state_->driver_cache &&
     !state_->cache_path.empty() &&
     state_->checkpoint.Due(cache::CheckpointThrottle::Clock::now(),true))
    state_->SaveDriverCache();
#endif
}
bool DiligentAotShaderModules::HasBaseModule(const aot::Digest& digest,aot::Stage stage) const noexcept {
  return state_ && state_->modules.contains(std::make_tuple(
      digest,stage,uint16_t{0},false,false,Depth20e4Mode::None));
}
std::size_t DiligentAotShaderModules::ModuleCount() const noexcept {
  return state_ ? state_->modules.size() : 0;
}
void DiligentAotShaderModules::Clear() noexcept {
  if(state_) {
    state_->SaveDriverCache();
    state_->overflow_graphics.reset();
    state_->overflow_stages={};
    state_->graphics.clear();
    state_->graphics_count=0;
    state_->module_aliases.clear();
    state_->modules.clear();
    state_->rectangle_position.Release();
    state_->rectangle_smooth.clear();
    state_->vertex_floats.Release();
    state_->pixel_floats.Release();
    state_->vertex_resolve_extents.Release();
    state_->pixel_resolve_extents.Release();
  }
}
} // namespace hulk::eor::gpu
