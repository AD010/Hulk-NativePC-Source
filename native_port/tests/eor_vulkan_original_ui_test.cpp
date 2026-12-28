// Offscreen Vulkan integration. Supply the original USA INDEX.IND and TEXTURES.ARC.
#include "eor_vulkan_color_transfer.h"
#include "eor_native_sample_relayout_spirv.h"
#include "eor_physical_depth_attachment.h"
#include "eor_diligent_original_texture_residency.h"
#include "eor_original_texture_assets.h"
#include "eor_diligent_original_pipeline.h"
#include "eor_original_model_assets.h"
#include "eor_original_model_upload.h"
#include "eor_diligent_aot_backend.h"
#include "eor_diligent_material_textures.h"
#include "eor_effect_catalog.h"
#include "eor_original_font_source.h"
#include "eor_native_font_geometry.h"
#include "eor_live_material_producer.h"
#include "eor_spirv_clip_position.h"
#include "eor_rectlist_depth_bias.h"
#include "eor_depth20e4.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <functional>
#include <array>
#include "Buffer.h"
#include "PipelineState.h"
#include "Sampler.h"
#include "Shader.h"
#include "ShaderResourceBinding.h"
#include "TextureView.h"
#include "DeviceContext.h"
#include "EngineFactoryVk.h"
#include "RenderDevice.h"
#include <cstring>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string_view>

using namespace Diligent;
namespace eor = hulk::eor;

static std::vector<std::byte> ReadPixels(IRenderDevice* device, IDeviceContext* context, ITexture* image) {
  if(!image)throw std::runtime_error("Vulkan readback image missing");
  auto desc=image->GetDesc();
  // Reject unsupported copy/mapping layouts before issuing GPU work.
  if(desc.Type!=RESOURCE_DIM_TEX_2D || desc.SampleCount!=1 || desc.MipLevels!=1 ||
     desc.ArraySize!=1 || !desc.Width || !desc.Height ||
     (desc.Format!=TEX_FORMAT_RGBA16_FLOAT && desc.Format!=TEX_FORMAT_RGBA8_UNORM &&
      desc.Format!=TEX_FORMAT_BGRA8_UNORM && desc.Format!=TEX_FORMAT_R32_FLOAT))
    throw std::runtime_error("Unsupported integration-test readback format");
  const size_t bytes_per_pixel=desc.Format==TEX_FORMAT_RGBA16_FLOAT?8u:4u;
  if(size_t(desc.Width)>std::numeric_limits<size_t>::max()/bytes_per_pixel)
    throw std::runtime_error("Vulkan readback row size overflow");
  const size_t pitch=size_t(desc.Width)*bytes_per_pixel;
  if(size_t(desc.Height)>std::numeric_limits<size_t>::max()/pitch)
    throw std::runtime_error("Vulkan readback image size overflow");
  desc.Name="Original USA atlas readback";
  desc.Usage=USAGE_STAGING;
  desc.BindFlags=BIND_NONE;
  desc.CPUAccessFlags=CPU_ACCESS_READ;
  RefCntAutoPtr<ITexture> staging;
  device->CreateTexture(desc,nullptr,&staging);
  if (!staging) throw std::runtime_error("Vulkan staging texture unavailable");
  CopyTextureAttribs copy{image,RESOURCE_STATE_TRANSITION_MODE_TRANSITION,
                          staging,RESOURCE_STATE_TRANSITION_MODE_TRANSITION};
  context->CopyTexture(copy);
  context->WaitForIdle();
  std::vector<std::byte> pixels(pitch*desc.Height);
  MappedTextureSubresource mapped{};
  context->MapTextureSubresource(staging,0,0,MAP_READ,MAP_FLAG_DO_NOT_WAIT,nullptr,mapped);
  if (!mapped.pData) throw std::runtime_error("Vulkan atlas readback failed");
  const bool valid_stride=mapped.Stride>=pitch &&
      mapped.Stride<=std::numeric_limits<size_t>::max() &&
      (desc.Height==1 || size_t(mapped.Stride)<=(std::numeric_limits<size_t>::max()-pitch)/(desc.Height-1u));
  if(valid_stride) {
    for(Uint32 y=0;y<desc.Height;++y)
      std::memcpy(pixels.data()+size_t(y)*pitch,
                  static_cast<const std::byte*>(mapped.pData)+size_t(y)*size_t(mapped.Stride),pitch);
  }
  context->UnmapTextureSubresource(staging,0,0);
  if(!valid_stride)throw std::runtime_error("Invalid Vulkan readback row stride");
  return pixels;
}

static void CheckPixels(IRenderDevice* device, IDeviceContext* context, ITexture* image,
                        const auto& mip) {
  if(mip.row_pitch_bytes!=size_t(image->GetDesc().Width)*4 ||
     ReadPixels(device,context,image)!=mip.blocks)
    throw std::runtime_error("Vulkan readback differs from expected pixels");
}

static void VerifyAtlas(IRenderDevice* device, IDeviceContext* context,
                        const eor::textures::OriginalXboxTextureAssets& assets,
                        eor::gpu::DiligentOriginalTextureResidency& residency, uint32_t hash) {
  const auto original=assets.LoadHash(hash);
  if (!original || !original->verified_gpu_mips || original->original_stream)
    throw std::runtime_error("Expected an original resident UI texture");
  const auto& gpu=*original->verified_gpu_mips;
  const auto source=eor::textures::PrepareExplicitOriginalMips(
      gpu.format,gpu.layouts,original->original_bytes,{});
  const auto uploaded=residency.Acquire(
      hash,eor::gpu::OriginalTextureColorSpace::Linear,
      eor::gpu::OriginalTextureViewKind::Native2D);
  auto desc=uploaded->host_texture->GetDesc();
  if (!uploaded->SRV() || desc.Format!=TEX_FORMAT_BGRA8_UNORM || desc.Width!=512 ||
      desc.Height!=256 || desc.MipLevels!=1 || source.mips.size()!=1)
    throw std::runtime_error("Unexpected native UI view or mip layout");

  CheckPixels(device,context,uploaded->host_texture,source.mips.front());
  const auto& mip=source.mips.front();
  std::cout<<std::hex<<hash<<std::dec<<" matched "<<mip.blocks.size()<<" bytes\n";
}

static RefCntAutoPtr<IBuffer> BufferOf(IRenderDevice* device, BIND_FLAGS flags, const auto& values) {
  BufferDesc desc{};
  desc.Name="Font shader test data";
  const auto bytes=std::as_bytes(std::span{values});
  desc.Size=bytes.size();
  desc.Usage=USAGE_IMMUTABLE;
  desc.BindFlags=flags;
  BufferData data{bytes.data(),bytes.size()};
  RefCntAutoPtr<IBuffer> buffer;
  device->CreateBuffer(desc,&data,&buffer);
  if (!buffer) throw std::runtime_error("Test buffer creation failed");
  return buffer;
}

static eor::gpu::VerifiedOriginalGraphicsPass FillRectPass() {
  eor::gpu::VerifiedOriginalGraphicsPass pass;
  pass.original_effect_hash=0x1edd5adf;
  pass.original_pass_index=2;
  pass.original_vertex_shader_sha256={
      0xf8,0x84,0x51,0x83,0x86,0xe3,0x64,0xce,0x02,0xf3,0x02,0x86,0x76,0xcc,0xde,0xd8,
      0xce,0x4d,0xa0,0x8b,0x49,0xba,0x31,0x74,0x60,0x3c,0x1c,0x57,0xaa,0x81,0x88,0x4e};
  pass.original_pixel_shader_sha256={
      0xfb,0xdf,0x6c,0x11,0x54,0x9d,0x17,0x82,0xb1,0x2b,0x72,0xef,0x03,0x64,0xdd,0x74,
      0xc0,0x2c,0x42,0x43,0x6b,0xd6,0x52,0x55,0x08,0x7f,0x6e,0xb3,0x51,0xf0,0x9e,0x81};
  pass.material_pass_verified=pass.original_render_state_verified=pass.original_host_vertex_layout_verified=true;
  pass.exact_host_input_layout={{0,0,4,VT_FLOAT32,False}};
  auto& gpu=pass.exact_render_state;
  gpu.NumRenderTargets=1;
  gpu.RTVFormats[0]=TEX_FORMAT_RGBA8_UNORM;
  gpu.DSVFormat=TEX_FORMAT_D32_FLOAT;
  gpu.DepthStencilDesc.DepthEnable=False;
  gpu.RasterizerDesc.ScissorEnable=True;
  gpu.RasterizerDesc.CullMode=CULL_MODE_NONE;
  gpu.PrimitiveTopology=PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
  return pass;
}

// Controlled fixture registers, never used as proof of a live game Draw.
static eor::xdk::OriginalXdkFixedGraphicsState FixtureFixedState(
    uint32_t device,uint32_t color_mask,uint32_t samples,
    uint32_t pitch,uint32_t depth_control,uint32_t stencil_ref_mask);

// Test the production shader variant using the authenticated USA FillRect
// pair. Write encoded depth, then compare the native stored depth against
// the independent CPU 20e4 reference and its adjacent binary32 value.
static void VerifyOriginalDepth20e4(IRenderDevice* device,IDeviceContext* context,
    eor::gpu::DiligentAotShaderModules& modules,const eor::aot::ShaderBank& bank,
    const eor::aot::EffectCatalog& effects) {
  using eor::gpu::Depth20e4Mode;
  using eor::xdk::Depth20e4Rounding;
  constexpr Uint32 width=8,height=4;
  TextureDesc desc{};desc.Type=RESOURCE_DIM_TEX_2D;desc.Width=width;desc.Height=height;
  desc.Format=TEX_FORMAT_RGBA8_UNORM;desc.BindFlags=BIND_RENDER_TARGET;
  RefCntAutoPtr<ITexture> color,depth;
  device->CreateTexture(desc,nullptr,&color);
  desc.Format=TEX_FORMAT_D32_FLOAT_S8X24_UINT;desc.BindFlags=BIND_DEPTH_STENCIL;
  device->CreateTexture(desc,nullptr,&depth);
  if(!color || !depth)throw std::runtime_error("20e4 readback attachments unavailable");
  auto* rtv=color->GetDefaultView(TEXTURE_VIEW_RENDER_TARGET);
  auto* dsv=depth->GetDefaultView(TEXTURE_VIEW_DEPTH_STENCIL);
  if(!rtv || !dsv)throw std::runtime_error("20e4 readback views unavailable");
  auto pass=FillRectPass();
  pass.exact_render_state.DSVFormat=TEX_FORMAT_D32_FLOAT_S8X24_UINT;
  pass.exact_render_state.DepthStencilDesc.DepthEnable=True;
  pass.exact_render_state.DepthStencilDesc.DepthWriteEnable=False;
  pass.exact_render_state.DepthStencilDesc.DepthFunc=COMPARISON_FUNC_EQUAL;
  auto reader=eor::gpu::CreateOriginalVulkanPipeline(device,modules,bank,effects,pass);
  auto shared=BufferOf(device,BIND_UNIFORM_BUFFER,std::array<uint32_t,8>{});
  auto index=BufferOf(device,BIND_INDEX_BUFFER,std::array<uint32_t,3>{0,1,2});
  const auto bind=[&](const eor::gpu::OriginalVulkanPipeline& pipe) {
    for(auto stage:{SHADER_TYPE_VERTEX,SHADER_TYPE_PIXEL}) {
      auto* var=pipe.bindings->GetVariableByName(stage,"HulkSharedConstants");
      if(!var)throw std::runtime_error("20e4 variant changed original shared ABI");
      var->Set(shared);
    }
  };
  bind(reader);
  const float blue[]={0,0,1,1};
  const std::array<std::byte,4> green{std::byte{0},std::byte{255},std::byte{0},std::byte{255}};
  const std::array<std::byte,4> untouched{std::byte{0},std::byte{0},std::byte{255},std::byte{255}};
  const auto draw=[&](const eor::gpu::OriginalVulkanPipeline& pipe,float z,bool is_reader) {
    const std::array<float,12> triangle{-1,-1,z,1,3,-1,z,1,-1,3,z,1};
    auto vb=BufferOf(device,BIND_VERTEX_BUFFER,triangle);
    IBuffer* stream=vb.RawPtr();Uint64 offset=0;
    const Viewport viewport{0,0,float(width),float(height),0,1};
    const Rect scissor{0,0,int(width),int(height)};
    context->SetPipelineState(pipe.pipeline);
    context->SetViewports(1,&viewport,width,height);
    context->SetScissorRects(1,&scissor,width,height);
    context->SetVertexBuffers(0,1,&stream,&offset,RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
    context->SetIndexBuffer(index,0,RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
    std::array<float,1024> constants{};
    constants[21*4+(is_reader?1:0)]=1;constants[21*4+3]=1;
    modules.BindDirectFloatRegisters(context,pipe.bindings,eor::aot::Stage::Pixel,constants);
    context->CommitShaderResources(pipe.bindings,RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
    context->DrawIndexed({3,VT_UINT32,DRAW_FLAG_VERIFY_ALL});
    context->WaitForIdle(); // fixture only: keep the immutable buffer alive
  };
  for(const auto mode:{Depth20e4Mode::Truncate,Depth20e4Mode::NearestEven}) {
    auto writer_pass=pass;
    writer_pass.original_depth20e4_mode=mode;
    writer_pass.exact_render_state.DepthStencilDesc.DepthWriteEnable=True;
    writer_pass.exact_render_state.DepthStencilDesc.DepthFunc=COMPARISON_FUNC_LESS;
    auto writer=eor::gpu::CreateOriginalVulkanPipeline(device,modules,bank,effects,writer_pass);
    bind(writer);
    const auto rounding=mode==Depth20e4Mode::NearestEven?Depth20e4Rounding::NearestEven:Depth20e4Rounding::TowardZero;
    for(const uint32_t raw:{0x3f000004u,0x3f00000cu,0x38800004u,0x387ffffcu,0x2ec00000u,0x3f800000u}) {
      const float guest=std::bit_cast<float>(raw);
      const float encoded=eor::xdk::Depth20e4ToHostD32(eor::xdk::EncodeDepth20e4(guest,rounding));
      context->SetRenderTargets(1,&rtv,dsv,RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
      context->ClearDepthStencil(dsv,CLEAR_DEPTH_FLAG,0.75f,0,RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
      draw(writer,guest,false);
      for(bool correct:{true,false}) {
        context->ClearRenderTarget(rtv,blue,RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
        draw(reader,correct?encoded:std::nextafter(encoded,1.f),true);
        context->SetRenderTargets(0,nullptr,nullptr,RESOURCE_STATE_TRANSITION_MODE_NONE);
        const auto pixels=ReadPixels(device,context,color);
        const auto& expected=correct?green:untouched;
        for(size_t i=0;i<pixels.size();i+=4u)
          if(!std::equal(expected.begin(),expected.end(),pixels.begin()+i))
            throw std::runtime_error("Original shader 20e4 quantization depth compare mismatch");
        context->SetRenderTargets(1,&rtv,dsv,RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
      }
    }
  }
  context->SetRenderTargets(0,nullptr,nullptr,RESOURCE_STATE_TRANSITION_MODE_NONE);
  // A real color-only original Draw can retain the D24FS8 attachment.
  // It must use the unmodified original pixel program, including at 4x,
  // because the depth comparison and writes are disabled. The explicit
  // MSAA lowering would otherwise reject this implicit-depth program.
  auto inactive=pass;
  inactive.original_depth20e4_mode=Depth20e4Mode::NearestEvenExplicitMSAA;
  inactive.exact_render_state.SmplDesc.Count=4;
  inactive.exact_render_state.DepthStencilDesc.DepthEnable=False;
  inactive.exact_render_state.DepthStencilDesc.DepthWriteEnable=False;
  auto no_depth=eor::gpu::CreateOriginalVulkanPipeline(device,modules,bank,effects,inactive);
  bind(no_depth);
  auto ms_color_desc=color->GetDesc();ms_color_desc.SampleCount=4;
  auto ms_depth_desc=depth->GetDesc();ms_depth_desc.SampleCount=4;
  RefCntAutoPtr<ITexture> ms_color,ms_depth;
  device->CreateTexture(ms_color_desc,nullptr,&ms_color);
  device->CreateTexture(ms_depth_desc,nullptr,&ms_depth);
  if(!ms_color || !ms_depth)throw std::runtime_error("D24FS8 inactive 4x attachments unavailable");
  auto* ms_rtv=ms_color->GetDefaultView(TEXTURE_VIEW_RENDER_TARGET);
  auto* ms_dsv=ms_depth->GetDefaultView(TEXTURE_VIEW_DEPTH_STENCIL);
  if(!ms_rtv || !ms_dsv)throw std::runtime_error("D24FS8 inactive 4x attachment views unavailable");
  context->SetRenderTargets(1,&ms_rtv,ms_dsv,RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
  context->ClearRenderTarget(ms_rtv,blue,RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
  context->ClearDepthStencil(ms_dsv,CLEAR_DEPTH_FLAG,0.f,0,RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
  draw(no_depth,0.25f,true);
  context->SetRenderTargets(0,nullptr,nullptr,RESOURCE_STATE_TRANSITION_MODE_NONE);
  ResolveTextureSubresourceAttribs resolve{};
  resolve.Format=TEX_FORMAT_RGBA8_UNORM;
  resolve.SrcTextureTransitionMode=RESOURCE_STATE_TRANSITION_MODE_TRANSITION;
  resolve.DstTextureTransitionMode=RESOURCE_STATE_TRANSITION_MODE_TRANSITION;
  context->ResolveTextureSubresource(ms_color,color,resolve);
  const auto inactive_pixels=ReadPixels(device,context,color);
  for(size_t i=0;i<inactive_pixels.size();i+=4u)
    if(!std::equal(green.begin(),green.end(),inactive_pixels.begin()+i))
      throw std::runtime_error("Inactive D24FS8 MSAA depth incorrectly blocked original color Draw");
  std::cout<<"D24FS8 bound but inactive 4x depth preserves original color Draw readback passed\n";
  std::cout<<"Original USA fragment shader 20e4 quantization and D32S8 depth comparisons passed\n";
}

// USA FillRect pass 2 forwards clip-space position and outputs PS c21.
// Draw twice on one command list to check addressing and descriptor lifetime.
static void VerifyFillRectRegisters(IRenderDevice* device,IDeviceContext* context,
    eor::gpu::DiligentAotShaderModules& modules,const eor::aot::ShaderBank& bank,
    const eor::aot::EffectCatalog& effects) {
  using eor::aot::Stage;
  using eor::gpu::FloatRegisterAbi;
  auto pass=FillRectPass();
  const auto& gpu=pass.exact_render_state;
  if(modules.GetFloatRegisterAbi(bank,pass.original_vertex_shader_sha256,Stage::Vertex)!=FloatRegisterAbi::Unused ||
     modules.GetFloatRegisterAbi(bank,pass.original_pixel_shader_sha256,Stage::Pixel)!=FloatRegisterAbi::Direct256)
    throw std::runtime_error("Original FillRect register ABI mismatch");
  auto pso=eor::gpu::CreateOriginalVulkanPipeline(device,modules,bank,effects,pass);
  auto repeated=eor::gpu::CreateOriginalVulkanPipeline(device,modules,bank,effects,pass);
  if(pso.pipeline.RawPtr()!=repeated.pipeline.RawPtr() ||
     pso.bindings.RawPtr()==repeated.bindings.RawPtr())
    throw std::runtime_error("Immutable PSO reuse lost independent mutable SRBs");
  // A wrong shader stage must never alias the already cached VS/PS PSO.
  auto* vertex_shader=modules.GetOrCreate(bank,pass.original_vertex_shader_sha256,Stage::Vertex);
  auto* pixel=modules.GetOrCreate(bank,pass.original_pixel_shader_sha256,Stage::Pixel);
  // Original FillRect pass 2 has no fragment inputs. Both RECTLIST
  // flags are no-ops for this exact program, even if perspective is disabled.
  const auto original_modules=modules.ModuleCount();
  for(bool affine:{false,true}) {
    if(modules.GetOrCreate(bank,pass.original_pixel_shader_sha256,Stage::Pixel,0,true,affine)!=pixel ||
       modules.GetFloatRegisterAbi(bank,pass.original_pixel_shader_sha256,Stage::Pixel,0,true,affine)!=FloatRegisterAbi::Direct256 ||
       modules.ModuleCount()!=original_modules)
      throw std::runtime_error("RECTLIST no-op specialization duplicated the original FillRect module");
  }
  auto exact=gpu;
  exact.InputLayout.NumElements=static_cast<Uint32>(pass.exact_host_input_layout.size());
  exact.InputLayout.LayoutElements=pass.exact_host_input_layout.data();
  RefCntAutoPtr<IPipelineState> invalid;
  bool rejected=false;
  try {modules.CreateOrReuseOriginalGraphicsPipeline(vertex_shader,pixel,exact,&invalid,vertex_shader);}
  catch(const std::invalid_argument&) {rejected=true;}
  if(!rejected || invalid)throw std::runtime_error("Non-geometry module accepted as post-VS stage");
  auto still_original=eor::gpu::CreateOriginalVulkanPipeline(device,modules,bank,effects,pass);
  if(still_original.pipeline.RawPtr()!=pso.pipeline.RawPtr())
    throw std::runtime_error("Rejected post-VS stage damaged ordinary PSO cache");
  TextureDesc desc{};
  desc.Type=RESOURCE_DIM_TEX_2D;
  desc.Width=64;desc.Height=32;
  desc.Format=gpu.RTVFormats[0];
  desc.BindFlags=BIND_RENDER_TARGET;
  RefCntAutoPtr<ITexture> color,depth;
  device->CreateTexture(desc,nullptr,&color);
  desc.Format=gpu.DSVFormat;desc.BindFlags=BIND_DEPTH_STENCIL;
  device->CreateTexture(desc,nullptr,&depth);
  if(!color || !depth)throw std::runtime_error("Register test attachments unavailable");
  ITextureView* rtv=color->GetDefaultView(TEXTURE_VIEW_RENDER_TARGET);
  context->SetRenderTargets(1,&rtv,depth->GetDefaultView(TEXTURE_VIEW_DEPTH_STENCIL),
                            RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
  const float bg[]={0,0,1,1};
  context->ClearRenderTarget(rtv,bg,RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
  context->SetPipelineState(pso.pipeline);
  const std::array<float,12> triangle{-1,-1,0,1,3,-1,0,1,-1,3,0,1};
  auto vertex=BufferOf(device,BIND_VERTEX_BUFFER,triangle);
  auto index=BufferOf(device,BIND_INDEX_BUFFER,std::array<uint32_t,3>{0,1,2});
  IBuffer* stream=vertex;
  Uint64 offset=0;
  context->SetVertexBuffers(0,1,&stream,&offset,RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
  context->SetIndexBuffer(index,0,RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
  auto shared=BufferOf(device,BIND_UNIFORM_BUFFER,std::array<uint32_t,8>{});
  for(auto stage:{SHADER_TYPE_VERTEX,SHADER_TYPE_PIXEL}) {
    pso.bindings->GetVariableByName(stage,"HulkSharedConstants")->Set(shared);
    repeated.bindings->GetVariableByName(stage,"HulkSharedConstants")->Set(shared);
  }
  auto paint=[&](const eor::gpu::OriginalVulkanPipeline& active,int half) {
    context->SetPipelineState(active.pipeline);
    // RECTLIST and depth-bias fixtures overwrite the bound vertex stream.
    // Every ordinary FillRect draw must rebind its OWN full-screen triangle
    // and raster state, including when called after DSV detach/reattach.
    IBuffer* draw_stream=vertex.RawPtr();
    const Uint64 draw_offset=0;
    context->SetVertexBuffers(0,1,&draw_stream,&draw_offset,RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
    context->SetIndexBuffer(index,0,RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
    const Viewport viewport{0,0,64,32,0,1};
    context->SetViewports(1,&viewport,64,32);
    Rect scissor{half*32,0,(half+1)*32,32};
    context->SetScissorRects(1,&scissor,64,32);
    std::array<float,1024> registers{};
    registers[21*4+half]=1;
    registers[21*4+3]=1;
    modules.BindDirectFloatRegisters(context,active.bindings,Stage::Pixel,registers);
    context->CommitShaderResources(active.bindings,RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
    context->DrawIndexed({3,VT_UINT32,DRAW_FLAG_VERIFY_ALL});
  };
  paint(pso,0);
  paint(repeated,1);
  context->SetRenderTargets(0,nullptr,nullptr,RESOURCE_STATE_TRANSITION_MODE_NONE);
  const auto pixels=ReadPixels(device,context,color);
  for(size_t i=0;i<pixels.size();i+=4) {
    const bool left=(i/4)%64<32;
    const std::array<std::byte,4> expected{std::byte(left?255:0),std::byte(left?0:255),
                                           std::byte{0},std::byte{255}};
    if(!std::equal(expected.begin(),expected.end(),pixels.begin()+i))
      throw std::runtime_error("Original FillRect PS c21 lost its draw-specific value");
  }
  // A real Vulkan pixel check using the original FillRect VS/PS and a
  // post-VS position-only rectangle stage. This is a fixture, not evidence
  // that the game actually issues RECTLIST for this original material.
  if(device->GetDeviceInfo().Features.GeometryShaders==DEVICE_FEATURE_STATE_ENABLED) {
    auto* gs=modules.GetPositionOnlyRectGeometry();
    if(!gs || gs!=modules.GetRectGeometry({}) || gs->GetStatus(true)!=SHADER_STATUS_READY)
      throw std::runtime_error("Position-only RECTLIST module rejected");
    auto graphics=pso.pipeline->GetGraphicsPipelineDesc();
    RefCntAutoPtr<IPipelineState> rectangle,rectangle_repeat;
    modules.CreateOrReuseOriginalGraphicsPipeline(vertex_shader,pixel,graphics,&rectangle,gs);
    modules.CreateOrReuseOriginalGraphicsPipeline(vertex_shader,pixel,graphics,&rectangle_repeat,gs);
    if(!rectangle || rectangle.RawPtr()==pso.pipeline.RawPtr() ||
       rectangle.RawPtr()!=rectangle_repeat.RawPtr())
      throw std::runtime_error("RECTLIST geometry PSO identity mismatch");
    RefCntAutoPtr<IShaderResourceBinding> bindings;
    rectangle->CreateShaderResourceBinding(&bindings,true);
    if(!bindings)throw std::runtime_error("RECTLIST resource binding unavailable");
    for(auto stage:{SHADER_TYPE_VERTEX,SHADER_TYPE_PIXEL})
      bindings->GetVariableByName(stage,"HulkSharedConstants")->Set(shared);
    const std::array<float,12> input{-1,-1,0,1,1,-1,0,1,-1,1,0,1};
    auto rect_vb=BufferOf(device,BIND_VERTEX_BUFFER,input);
    IBuffer* rect_stream=rect_vb;
    context->SetRenderTargets(1,&rtv,depth->GetDefaultView(TEXTURE_VIEW_DEPTH_STENCIL),
                              RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
    context->ClearRenderTarget(rtv,bg,RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
    context->SetPipelineState(rectangle);
    context->SetVertexBuffers(0,1,&rect_stream,&offset,RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
    context->SetIndexBuffer(index,0,RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
    Rect full{0,0,64,32};
    context->SetScissorRects(1,&full,64,32);
    std::array<float,1024> constants{};
    constants[21*4]=constants[21*4+3]=1.f;
    modules.BindDirectFloatRegisters(context,bindings,Stage::Pixel,constants);
    context->CommitShaderResources(bindings,RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
    context->DrawIndexed({3,VT_UINT32,DRAW_FLAG_VERIFY_ALL});
    context->SetRenderTargets(0,nullptr,nullptr,RESOURCE_STATE_TRANSITION_MODE_NONE);
    const auto rectangle_pixels=ReadPixels(device,context,color);
    const std::array<std::byte,4> red{std::byte{255},std::byte{0},std::byte{0},std::byte{255}};
    for(size_t i=0;i<rectangle_pixels.size();i+=4)
      if(!std::equal(red.begin(),red.end(),rectangle_pixels.begin()+i))
        throw std::runtime_error("RECTLIST did not cover the original FillRect output");
    // The same production stage must preserve clipped ordinary draws,
    // not only the exact full-target geometry used by the coverage gate.
    const std::array<float,12> clipped{-2,-1,0,1,0,-1,0,1,-2,1,0,1};
    auto clipped_vb=BufferOf(device,BIND_VERTEX_BUFFER,clipped);
    IBuffer* clipped_stream=clipped_vb;
    context->SetRenderTargets(1,&rtv,depth->GetDefaultView(TEXTURE_VIEW_DEPTH_STENCIL),
                              RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
    context->ClearRenderTarget(rtv,bg,RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
    context->SetPipelineState(rectangle);
    context->SetVertexBuffers(0,1,&clipped_stream,&offset,RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
    context->SetIndexBuffer(index,0,RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
    context->SetScissorRects(1,&full,64,32);
    modules.BindDirectFloatRegisters(context,bindings,Stage::Pixel,constants);
    context->CommitShaderResources(bindings,RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
    context->DrawIndexed({3,VT_UINT32,DRAW_FLAG_VERIFY_ALL});
    context->SetRenderTargets(0,nullptr,nullptr,RESOURCE_STATE_TRANSITION_MODE_NONE);
    const auto clipped_pixels=ReadPixels(device,context,color);
    const std::array<std::byte,4> blue{std::byte{0},std::byte{0},std::byte{255},std::byte{255}};
    for(size_t i=0;i<clipped_pixels.size();i+=4) {
      const auto& expected=(i/4)%64<32?red:blue;
      if(!std::equal(expected.begin(),expected.end(),clipped_pixels.begin()+i))
        throw std::runtime_error("RECTLIST clipped FillRect output mismatch");
    }
    std::cout<<"RECTLIST original FillRect full and clipped VS/PS pixel fixtures passed\n";
    // Use the real original FillRect shaders, the production geometry
    // stage and a D24S8 attachment. Read back color after depth comparison,
    // so a driver which ignores the bias cannot pass both cases.
    // Both packed host formats must preserve the original absolute offset.
    // D32 storage has different quantization; it is NOT guest D24FS8.
    for(const auto host_format:{TEX_FORMAT_D24_UNORM_S8_UINT,TEX_FORMAT_D32_FLOAT_S8X24_UINT}) {
      const auto& caps=device->GetTextureFormatInfoExt(host_format);
      const bool float_depth=host_format==TEX_FORMAT_D32_FLOAT_S8X24_UINT;
      if(!(caps.BindFlags&BIND_DEPTH_STENCIL) || !(caps.SampleCounts&1u))continue;
      auto depth_desc=depth->GetDesc();
      depth_desc.Format=host_format;
      RefCntAutoPtr<ITexture> biased_depth;
      device->CreateTexture(depth_desc,nullptr,&biased_depth);
      if(!biased_depth)throw std::runtime_error("RECTLIST D24 bias test allocation failed");
      auto* dsv=biased_depth->GetDefaultView(TEXTURE_VIEW_DEPTH_STENCIL);
      const std::array<float,12> constant_z{-1,-1,0.5f,1,1,-1,0.5f,1,-1,1,0.5f,1};
      const std::array<float,12> varying_z{-1,-1,0.375f,1,1,-1,0.625f,1,-1,1,0.375f,1};
      auto constant_vb=BufferOf(device,BIND_VERTEX_BUFFER,constant_z);
      auto varying_vb=BufferOf(device,BIND_VERTEX_BUFFER,varying_z);
      std::array<RefCntAutoPtr<IPipelineState>,6> bias_pipelines{};
      for(size_t i=0;i<(float_depth?6u:4u);++i) {
        const bool slope=i>=2u && i<4u;
        const bool fractional=i>=4u;
        const float sign=(i&1u)?1.f:-1.f;
        // Exercise the actual register -> derived state -> native PSO
        // path, including its host scaling. Do not hand-author a PSO
        // that could pass while production still rejects these registers.
        auto fixed=FixtureFixedState(1,15,0,64,2u|(1u<<4u),0);
        const auto set=[&](uint32_t reg,uint32_t value) {
          using State=eor::xdk::OriginalXdkFixedGraphicsState;
          size_t base=0;
          for(size_t group=0;group<State::kCounts.size();++group) {
            const auto first=State::kRegisterBases[group];
            if(reg>=first && reg-first<State::kCounts[group]) {
              fixed.original_register_values[base+reg-first]=value;
              return;
            }
            base+=State::kCounts[group];
          }
          throw std::runtime_error("RECTLIST fixture register outside captured groups");
        };
        const float ratio=slope?2.f:1.f;
        set(0x2205u,1u<<13u);
        set(0x2380u,std::bit_cast<uint32_t>(slope?sign*512.f:0.f));
        const float absolute=slope?0.f:sign*(fractional?0x1p-25f:0.001f);
        set(0x2381u,std::bit_cast<uint32_t>(absolute));
        auto exact=pass;
        exact.original_rect_list=true;
        exact.original_rect_flat_source=1;
        exact.original_runtime_draw_verified=true;
        exact.original_runtime_frame=1;
        exact.exact_render_state.DSVFormat=TEX_FORMAT_D24_UNORM_S8_UINT;
        const auto derived=eor::gpu::DeriveOriginalXdkGraphicsPipelineState(
            fixed,exact.exact_render_state,true);
        if(!derived)throw std::runtime_error("RECTLIST production state rejected valid D24 fixture");
        exact.exact_render_state=*derived;
        if(!eor::gpu::MatchesOriginalXdkGraphicsState(exact,fixed))
          throw std::runtime_error("RECTLIST production state failed round-trip");
        // Guest D24FS8 cannot silently pass as D24 UNORM.
        set(0x2002u,1u<<16u);
        if(eor::gpu::DeriveOriginalXdkGraphicsPipelineState(fixed,exact.exact_render_state,true))
          throw std::runtime_error("RECTLIST D24FS8 incorrectly accepted as D24 UNORM");
        set(0x2002u,0);
        // Explicitly exercise the physical D32S8 fallback on devices that
        // would normally choose native D24S8. Source validation above stays D24.
        exact.exact_render_state.DSVFormat=host_format;
        auto native=eor::gpu::CreateOriginalVulkanPipeline(device,modules,bank,effects,exact,ratio);
        auto& biased=bias_pipelines[i];
        biased=native.pipeline;
        if(biased && (biased->GetGraphicsPipelineDesc().RasterizerDesc.SlopeScaledDepthBias!=
                      (slope?sign*64.f:0.f) ||
                      biased->GetGraphicsPipelineDesc().RasterizerDesc.DepthBias!=
                      absolute ||
                      bool(biased->GetGraphicsPipelineDesc().RasterizerDesc.DepthBiasAbsolute)!=!slope))
          throw std::runtime_error("RECTLIST production PSO lost constant bias or host scale");
        if(!biased)throw std::runtime_error("RECTLIST biased PSO unavailable");
        for(size_t j=0;j<i;++j)
          if(biased.RawPtr()==bias_pipelines[j].RawPtr())
            throw std::runtime_error("RECTLIST distinct depth bias states aliased");
        auto biased_bindings=native.bindings;
        if(!biased_bindings)throw std::runtime_error("RECTLIST biased SRB unavailable");
        for(auto stage:{SHADER_TYPE_VERTEX,SHADER_TYPE_PIXEL})
          biased_bindings->GetVariableByName(stage,"HulkSharedConstants")->Set(shared);
        IBuffer* bias_stream=slope?varying_vb.RawPtr():constant_vb.RawPtr();
        context->SetRenderTargets(1,&rtv,dsv,RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
        context->ClearRenderTarget(rtv,bg,RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
        context->ClearDepthStencil(dsv,CLEAR_DEPTH_FLAG,0.5f,0,RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
        context->SetPipelineState(biased);
        context->SetVertexBuffers(0,1,&bias_stream,&offset,RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
        context->SetIndexBuffer(index,0,RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
        context->SetScissorRects(1,&full,64,32);
        modules.BindDirectFloatRegisters(context,biased_bindings,Stage::Pixel,constants);
        context->CommitShaderResources(biased_bindings,RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
        context->DrawIndexed({3,VT_UINT32,DRAW_FLAG_VERIFY_ALL});
        context->SetRenderTargets(0,nullptr,nullptr,RESOURCE_STATE_TRANSITION_MODE_NONE);
        const auto biased_pixels=ReadPixels(device,context,color);
        const auto& expected=(i&1u)?blue:red;
        for(size_t j=0;j<biased_pixels.size();j+=4u)
          if(!std::equal(expected.begin(),expected.end(),biased_pixels.begin()+j))
            throw std::runtime_error("RECTLIST constant or slope depth bias pixel mismatch");
      }
      if(float_depth)std::cout<<"RECTLIST D32S8 constant, slope and sub-D24-LSB bias readbacks passed\n";
      else std::cout<<"RECTLIST D24 constant and slope bias readbacks passed\n";
    }
  } else std::cout<<"RECTLIST GPU fixture skipped: geometry shaders unsupported\n";
  auto without_depth=pass;
  without_depth.exact_render_state.DSVFormat=TEX_FORMAT_UNKNOWN;
  without_depth.exact_render_state.DepthStencilDesc.DepthWriteEnable=False;
  auto expect_rejected=[&](const eor::gpu::VerifiedOriginalGraphicsPass& invalid) {
    try {
      eor::gpu::CreateOriginalVulkanPipeline(device,modules,bank,effects,invalid);
    } catch(const std::invalid_argument&) {return;}
    throw std::runtime_error("Accepted an unverified color-only PSO");
  };
  expect_rejected(without_depth);
  without_depth.original_depth_unbound=true;
  auto depth_writing=without_depth;
  depth_writing.exact_render_state.DepthStencilDesc.DepthWriteEnable=True;
  expect_rejected(depth_writing);
  auto color_only=eor::gpu::CreateOriginalVulkanPipeline(device,modules,bank,effects,without_depth);
  if(color_only.pipeline.RawPtr()==pso.pipeline.RawPtr())
    throw std::runtime_error("Distinct depth attachment state incorrectly reused a PSO");
  for(auto stage:{SHADER_TYPE_VERTEX,SHADER_TYPE_PIXEL})
    color_only.bindings->GetVariableByName(stage,"HulkSharedConstants")->Set(shared);

  eor::gpu::DiligentSceneTargets scene(device,context);
  eor::native::FrameGeometry frame{};
  frame.direct_engine_path_ready=true;
  frame.world={64,32}; frame.backbuffer=frame.world; frame.composite={0,0,64,32}; frame.samples=1;
  eor::gpu::VerifiedSceneFormat formats{eor::gpu::NativeColorFormat::Rgba8,
      eor::gpu::NativeDepthFormat::D32Float,true,true,{}};
  formats.original_screen={1,2,3,0,true,false,false}; // Controlled attachment identities.
  eor::xdk::OriginalXdkClearF clear{};
  clear.flags=1; clear.has_color=true; clear.color={0,0,1,1};
  if(!scene.Prepare(frame,formats) || !scene.BeginScene() || !scene.ClearVerifiedOriginalXdk(clear,frame.world))
    throw std::runtime_error("Failed to initialize the depth-bound test scene");
  paint(pso,0);
  if(!scene.SetDepthBound(false))throw std::runtime_error("Failed to detach DSV");
  clear.flags=0x11;
  if(scene.ClearVerifiedOriginalXdk(clear,frame.world))
    throw std::runtime_error("Accepted a combined clear without a DSV");
  paint(color_only,1);
  clear.flags=0x10;
  if(!scene.SetDepthBound(true) || !scene.ClearVerifiedOriginalXdk(clear,frame.world) ||
     !scene.ResolveScene() || ReadPixels(device,context,scene.ResolvedColorSRV()->GetTexture())!=pixels)
    throw std::runtime_error("Detaching or restoring the DSV changed color pixels");

  formats.depth=eor::gpu::NativeDepthFormat::None;
  if(scene.Prepare(frame,formats))throw std::runtime_error("Accepted contradictory depth owner");
  formats.original_screen.guest_depth=0;
  clear.flags=1;
  if(!scene.Prepare(frame,formats) || !scene.BeginScene() || scene.SetDepthBound(true) ||
     !scene.ClearVerifiedOriginalXdk(clear,frame.world))
    throw std::runtime_error("Failed to initialize the color-only scene");
  paint(color_only,0);
  paint(color_only,1);
  if(!scene.ResolveScene() || ReadPixels(device,context,scene.ResolvedColorSRV()->GetTexture())!=pixels)
    throw std::runtime_error("Color-only rendering differs from the original two draws");
  std::cout<<"Original FillRect preserved 2048 pixels through DSV detach/reattach and color-only rendering\n";
  std::cout<<"Original FillRect PS c21 matched both draws and all 2048 pixels\n";
}

// Channel order, row orientation, physical edges and alpha must survive
// presentation with the production bytecode-only Vulkan build.
static void VerifyNativeColorTransfer(IRenderDevice* device,IDeviceContext* context) {
  eor::gpu::VulkanColorTransfer transfer;
  if(!transfer.Initialize(device,context))throw std::runtime_error("Native color transfer unavailable");
  TextureDesc desc{};
  desc.Type=RESOURCE_DIM_TEX_2D;
  desc.Width=31;desc.Height=17;
  desc.MipLevels=1;desc.Format=TEX_FORMAT_RGBA8_UNORM;
  desc.BindFlags=BIND_SHADER_RESOURCE;
  std::vector<uint8_t> rgba(desc.Width*desc.Height*4);
  for(size_t i=0;i<rgba.size();++i)rgba[i]=uint8_t(i*73u+i/11u);
  TextureSubResData pixels{rgba.data(),desc.Width*4};
  TextureData initial{&pixels,1};
  RefCntAutoPtr<ITexture> source,converted;
  device->CreateTexture(desc,&initial,&source);
  desc.Format=TEX_FORMAT_BGRA8_UNORM;
  desc.BindFlags=BIND_RENDER_TARGET|BIND_SHADER_RESOURCE;
  device->CreateTexture(desc,nullptr,&converted);
  if(!source || !converted ||
     !transfer.Copy(source->GetDefaultView(TEXTURE_VIEW_SHADER_RESOURCE),
                    converted->GetDefaultView(TEXTURE_VIEW_RENDER_TARGET)))
    throw std::runtime_error("Native RGBA8 to BGRA8 conversion failed");
  const auto result=ReadPixels(device,context,converted);
  for(size_t i=0;i<rgba.size();i+=4)std::swap(rgba[i],rgba[i+2]);
  if(result.size()!=rgba.size() || std::memcmp(result.data(),rgba.data(),rgba.size())!=0)
    throw std::runtime_error("Native color transfer changed physical pixel values");
  // Actual production shader and PSO, not an analytic-only AA test.
  // Restore CPU source RGBA, compare the whole asymmetric fixture against
  // an independent double precision edge-curvature reference.
  for(size_t i=0;i<rgba.size();i+=4)std::swap(rgba[i],rgba[i+2]);
  if(!transfer.Copy(source->GetDefaultView(TEXTURE_VIEW_SHADER_RESOURCE),
                    converted->GetDefaultView(TEXTURE_VIEW_RENDER_TARGET),true) ||
     !transfer.SpatialAaApplied())
    throw std::runtime_error("Native spatial AA pipeline failed");
  const auto filtered=ReadPixels(device,context,converted);
  if(filtered.size()!=rgba.size())throw std::runtime_error("Spatial AA readback size mismatch");
  const int width=int(desc.Width),height=int(desc.Height);
  const auto get=[&](int x,int y,size_t channel) {
    return double(rgba[(size_t(std::clamp(y,0,height-1))*width+
        std::clamp(x,0,width-1))*4u+channel])/255.0;
  };
  size_t changed=0;
  for(int y=0;y<height;++y)for(int x=0;x<width;++x) {
    const auto lum=[&](int px,int py) {
      return .2126*get(px,py,0)+.7152*get(px,py,1)+.0722*get(px,py,2);
    };
    const auto c=lum(x,y),l=lum(x-1,y),r=lum(x+1,y),u=lum(x,y-1),d=lum(x,y+1);
    const auto hx=std::abs(2*c-l-r),hy=std::abs(2*c-u-d);
    const auto curvature=(std::max)(hx,hy),peak=(std::max)({c,l,r,u,d});
    const auto a=.5*std::clamp((curvature-(std::max)(.0625,.125*peak))/
        (std::max)(curvature,.000001),0.,1.);
    const auto wx=hx/(std::max)(hx+hy,.000001);
    const size_t pixel=(size_t(y)*width+x)*4u;
    for(size_t channel=0;channel<3;++channel) {
      const auto neighbor=.5*((get(x-1,y,channel)+get(x+1,y,channel))*wx+
          (get(x,y-1,channel)+get(x,y+1,channel))*(1-wx));
      const auto expected=std::lround(255.*((1-a)*get(x,y,channel)+a*neighbor));
      const auto actual=std::to_integer<int>(filtered[pixel+2u-channel]);
      if(std::abs(expected-actual)>1)throw std::runtime_error("Spatial AA pixel mismatch");
      if(actual!=rgba[pixel+channel])++changed;
    }
    if(filtered[pixel+3u]!=std::byte(rgba[pixel+3u]))
      throw std::runtime_error("Spatial AA modified center alpha");
  }
  if(!changed)throw std::runtime_error("Spatial AA performed no edge filtering");
  // An already-rendered backbuffer cannot sample itself. That frame is
  // skipped, not a permanent failure of the optional shader pipeline.
  if(!transfer.Copy(converted->GetDefaultView(TEXTURE_VIEW_SHADER_RESOURCE),
                    converted->GetDefaultView(TEXTURE_VIEW_RENDER_TARGET),true) ||
     transfer.SpatialAaApplied() || transfer.SpatialAaUnavailable() ||
     ReadPixels(device,context,converted)!=filtered)
    throw std::runtime_error("Aliased native frame incorrectly reported AA failure");
  if(!transfer.Copy(source->GetDefaultView(TEXTURE_VIEW_SHADER_RESOURCE),
                    converted->GetDefaultView(TEXTURE_VIEW_RENDER_TARGET),true) ||
     !transfer.SpatialAaApplied() || transfer.SpatialAaUnavailable() ||
     ReadPixels(device,context,converted)!=filtered)
    throw std::runtime_error("Native spatial AA did not resume after skipped frame");
  // Turning the option off must again preserve exact unfiltered pixels.
  if(!transfer.Copy(source->GetDefaultView(TEXTURE_VIEW_SHADER_RESOURCE),
                    converted->GetDefaultView(TEXTURE_VIEW_RENDER_TARGET)) ||
     transfer.SpatialAaApplied() || ReadPixels(device,context,converted)!=result)
    throw std::runtime_error("Spatial AA option leaked into exact transfer");
  std::cout<<"Native spatial AA GPU reference, preserved alpha and exact off mode passed\n";
}

// Real GPU readback of the production target graph. Separate owner IDs
// must retain distinct contents across intermediate Resolve and final output.
static void VerifySequentialTargets(IRenderDevice* device,IDeviceContext* context) {
  {
    eor::gpu::DiligentMeshUploadBackend meshes(device);
    const std::array<uint32_t,3> indices{0,1,2},changed{0,2,1};
    const auto first=meshes.UploadIndices(indices);
    const auto second=meshes.UploadIndices(indices);
    const auto different=meshes.UploadIndices(changed);
    if(!first || !second || !different || first==second ||
       meshes.FindBuffer(first)!=meshes.FindBuffer(second) ||
       meshes.FindBuffer(first)==meshes.FindBuffer(different) ||
       !meshes.IndexWindowInRange(second,0,3,0,3))
      throw std::runtime_error("Immutable Vulkan mesh cache identity mismatch");
    meshes.ReleaseBuffer(first);
    if(meshes.FindBuffer(first) || !meshes.FindBuffer(second))
      throw std::runtime_error("Releasing one Draw lost another GPU owner");
    meshes.ReleaseBuffer(second);
    const auto next=meshes.UploadIndices(indices);
    if(!next || next==second || !meshes.IndexWindowInRange(next,0,3,0,3))
      throw std::runtime_error("Reacquired GPU index buffer lost source provenance");
  }
  namespace gpu=eor::gpu;
  constexpr uint32_t w=64,h=32;
  const eor::native::Size size{w,h};
  eor::native::FrameGeometry frame{size,size,{0,0,w,h},1,false,true,size};
  gpu::VerifiedSceneFormat format{gpu::NativeColorFormat::Rgba8,
      gpu::NativeDepthFormat::D24S8,true,true,{1,3,6,5,true,true,false}};
  auto& graph=format.original_graph;
  graph.colors={2,3,7};graph.resolves={4};graph.depths={6};
  graph.color_resolve_sources={{4,{2}}};
  graph.extents={{2,{w/2,h/2}},{3,{w,h}},{4,{w/2,h/2}},{6,{w,h}},{7,{w/2,h/2}}};
  graph.color_formats={{2,gpu::NativeColorFormat::Rgba16Float},{3,gpu::NativeColorFormat::Rgba8},{4,gpu::NativeColorFormat::Rgba16Float},{7,gpu::NativeColorFormat::Rgba16Float}};
  graph.sample_counts={{2,4},{3,1},{4,1},{6,1},{7,4}};
  graph.partial_msaa_sources.insert(2);
  graph.unused_color_bindings.insert(42);
  graph.first_color=2;graph.final_color=3;graph.front_buffer=5;
  gpu::DiligentSceneTargets scene(device,context);
  const auto& depth_caps=device->GetTextureFormatInfoExt(TEX_FORMAT_D24_UNORM_S8_UINT);
  const auto& float_depth_caps=device->GetTextureFormatInfoExt(TEX_FORMAT_D32_FLOAT_S8X24_UINT);
  const bool has_depth=((depth_caps.BindFlags&BIND_DEPTH_STENCIL) && (depth_caps.SampleCounts&1u)) ||
      ((float_depth_caps.BindFlags&BIND_DEPTH_STENCIL) && (float_depth_caps.SampleCounts&1u));
  if(!has_depth) {
    if(scene.Prepare(frame,format) || scene.BeginScene())
      throw std::runtime_error("Accepted depth without a supported physical depth/stencil format");
    // The FP16 MSAA and RGBA8 color-only sequence is valid on this device.
    format.depth=gpu::NativeDepthFormat::None;
    format.original_screen.guest_depth=0;
    graph.depths.clear();graph.extents.erase(6);graph.sample_counts.erase(6);
    std::cout<<"Verified rejection of unavailable depth/stencil storage before replay\n";
  }
  eor::xdk::OriginalXdkClearF clear{};
  clear.flags=1;clear.has_color=true;clear.color={1,0,0,1};
  if(!scene.Prepare(frame,format) || !scene.BeginScene() ||
     scene.IntermediateColorSRV(4) ||
     !scene.ClearVerifiedOriginalXdk(clear,{w/2,h/2}) ||
     scene.ResolveOriginalIntermediate(99) ||
     !scene.ResolveOriginalIntermediate(4) ||
     !scene.IntermediateColorSRV(4))
    throw std::runtime_error("Sequential native target initialization failed");
  // A second FP16 MSAA owner with identical physical dimensions is not
  // the source authorized by this snapshot's original timeline.
  auto foreign=clear;foreign.color={0,1,0,1};
  if(!scene.SetOriginalColorTarget(7) ||
     !scene.ClearVerifiedOriginalXdk(foreign,{w/2,h/2}) ||
     scene.ResolveOriginalIntermediate(4) || !scene.IntermediateColorSRV(4) ||
     !scene.SetOriginalColorTarget(2))
    throw std::runtime_error("Unobserved compatible color owner supplied a Resolve");
  // Actual direct regional FP16 4x MSAA Resolves, no whole-image scratch.
  // Preserve red outside both destination regions; the already initialized
  // destination remains sampleable and every FP16 pixel is checked below.
  clear.color={0,0,1,1};
  const eor::xdk::OriginalResolveRegion region{{0,0,16,8},{16,8}};
  const eor::xdk::OriginalResolveRegion second_region{{16,0,32,8},{0,8}};
  auto combined=clear;
  combined.flags=0x11;
  combined.color={0,1,0,1};
  auto rect_clear=clear;
  rect_clear.has_rect=true;
  rect_clear.rect={4,2,12,6};
  rect_clear.color={0,1,0,1};
  if(!scene.SetOriginalDepthTarget(has_depth?6u:0u) ||
     !scene.ClearVerifiedOriginalXdk(clear,{w/2,h/2}) ||
     scene.ClearVerifiedOriginalXdk(combined,{w/2,h/2}) ||
     !scene.ClearVerifiedOriginalXdk(rect_clear,{w/2,h/2}) ||
     !scene.ResolveOriginalIntermediate(4,region) ||
     !scene.IntermediateColorSRV(4) ||
     !scene.ResolveOriginalIntermediate(4,second_region) ||
     !scene.IntermediateColorSRV(4))
    throw std::runtime_error("Partial FP16 MSAA Resolve failed");
  // A nonzero logical-only RT0 has no image. Only an explicit null RT0
  // can consume the separately authenticated depth surface for a ClearF.
  eor::xdk::OriginalXdkClearF depth_clear{};
  depth_clear.flags=0x30u;depth_clear.depth=.75f;depth_clear.stencil=7;
  for(const uint32_t logical:{42u,0u}) {
    const bool dsv_only=logical==0u && has_depth;
    if(!scene.SetOriginalColorTarget(logical) || scene.ActiveOriginalColor()!=logical ||
       scene.ActiveHostExtent().width!=(dsv_only?w:0u) || scene.DepthBound()!=dsv_only ||
       scene.ClearVerifiedOriginalXdk(clear,size) ||
       scene.ClearVerifiedOriginalXdk(depth_clear,size)!=dsv_only ||
       scene.ResolveOriginalIntermediate(4) || scene.ResolveScene() ||
       scene.SetDepthBound(true))
      throw std::runtime_error("Detached RT0 used an unowned attachment");
    if(dsv_only) {
      auto rect_depth=depth_clear;
      rect_depth.has_rect=true;rect_depth.rect={2,2,8,6};
      if(!scene.ClearVerifiedOriginalXdk(rect_depth,size))
        throw std::runtime_error("Rectangular depth-only ClearF failed");
    }
    if(!scene.SetOriginalDepthTarget(0) || scene.ActiveHostExtent().width || scene.DepthBound() ||
       scene.ClearVerifiedOriginalXdk(depth_clear,size) ||
       !scene.SetOriginalDepthTarget(has_depth?6u:0u) ||
       !scene.SetOriginalColorTarget(3) || scene.ActiveOriginalColor()!=3 ||
       scene.ActiveHostExtent().width!=w || scene.DepthBound()!=has_depth)
      throw std::runtime_error("Reattaching RT0 lost its original depth selection");
  }
  clear.color={0,0,1,1};
  if(!scene.ClearVerifiedOriginalXdk(clear,size) || !scene.ClearVerifiedOriginalXdk(rect_clear,size))
    throw std::runtime_error("Partial RGBA8 clear failed");
  rect_clear.rect={8,4,17,11};
  rect_clear.color={1,0,0,1};
  if(!scene.ClearVerifiedOriginalXdk(rect_clear,size) || !scene.ResolveScene())
    throw std::runtime_error("Sequential native target final resolve failed");
  const auto first=ReadPixels(device,context,scene.IntermediateColorSRV(4)->GetTexture());
  const auto final=ReadPixels(device,context,scene.ResolvedColorSRV()->GetTexture());
  if(first.size()!=(w/2)*(h/2)*8 || final.size()!=w*h*4)
    throw std::runtime_error("Sequential target readback size mismatch");
  // Native IEEE half floats {1,0,0,1} in little-endian host storage.
  const std::array red{std::byte{0},std::byte{0x3c},std::byte{0},std::byte{0},
                       std::byte{0},std::byte{0},std::byte{0},std::byte{0x3c}};
  const std::array blue{std::byte{0},std::byte{0},std::byte{255},std::byte{255}};
  const std::array blue16{std::byte{0},std::byte{0},std::byte{0},std::byte{0},
                          std::byte{0},std::byte{0x3c},std::byte{0},std::byte{0x3c}};
  for(uint32_t y=0;y<h/2;++y)for(uint32_t x=0;x<w/2;++x) {
    const std::array green16{std::byte{0},std::byte{0},std::byte{0},std::byte{0x3c},
                             std::byte{0},std::byte{0},std::byte{0},std::byte{0x3c}};
    const auto& expected=x>=20 && x<28 && y>=10 && y<14 ? green16 :
                         y>=8 ? blue16:red;
    if(!std::equal(expected.begin(),expected.end(),first.begin()+(size_t(y)*(w/2)+x)*8))
      throw std::runtime_error("Partial MSAA Resolve changed pixels outside exact region");
  }
  const std::array green8{std::byte{0},std::byte{255},std::byte{0},std::byte{255}};
  const std::array red8{std::byte{255},std::byte{0},std::byte{0},std::byte{255}};
  for(uint32_t y=0;y<h;++y)for(uint32_t x=0;x<w;++x) {
    const auto& expected=x>=8 && x<17 && y>=4 && y<11 ? red8 :
                         x>=4 && x<12 && y>=2 && y<6 ? green8 : blue;
    if(!std::equal(expected.begin(),expected.end(),final.begin()+(size_t(y)*w+x)*4))
      throw std::runtime_error("Overlapping partial clears lost pixels of the final RGBA8 target");
  }
  if(!scene.Prepare(frame,format) || !scene.BeginScene() || scene.IntermediateColorSRV(4))
    throw std::runtime_error("Stale intermediate target survived into the next frame");
  scene.AbortScene();
  // The intermediate FP16 4x half-size image cannot become the final
  // 1x RGBA8 Present attachment even when its allocation is cached.
  auto wrong_final=format;
  wrong_final.original_graph.final_color=2;
  wrong_final.original_screen.guest_rt0=2;
  if(scene.Prepare(frame,wrong_final) || scene.BeginScene())
    throw std::runtime_error("Cached intermediate accepted as incompatible final target");
  if(!scene.Prepare(frame,format) || !scene.BeginScene())
    throw std::runtime_error("Valid final target failed after incompatible cached target rejection");
  scene.AbortScene();
  std::cout<<"Native mixed RGBA16F 4x MSAA and RGBA8 1x sequential targets readback passed\n";
}

// Real offscreen Vulkan regression: grow a live native scene after a
// resolved image exists, retain that actual GPU image and its pixels,
// then seal the same scene without a second BeginScene.
static void VerifyOpenNativeTargets(IRenderDevice* device,IDeviceContext* context) {
  namespace gpu=eor::gpu;
  namespace xdk=eor::xdk;
  constexpr uint32_t w=320,h=200;
  const eor::native::Size screen{w,h},small{w/2,h/2};
  const eor::native::FrameGeometry frame{screen,screen,{0,0,w,h},1,false,true,screen};
  const auto make_state=[](uint32_t owner,eor::native::Size size) {
    xdk::OriginalVsMatrices state{};
    state.original_guest_device=1u;state.original_rt0_guest_object=owner;
    state.original_color_extent=xdk::OriginalSurfaceExtent{size.width,size.height};
    state.original_color_attachments.emplace();
    (*state.original_color_attachments)[0]={owner,state.original_color_extent};
    state.raster=xdk::OriginalRasterWindow{0,0,float(size.width),float(size.height),0,1,false,{}};
    return std::make_shared<const xdk::OriginalVsMatrices>(state);
  };
  const auto make_fixed=[](uint32_t pitch) {
    xdk::OriginalXdkFixedGraphicsState fixed{};
    fixed.original_guest_device=1u;
    fixed.original_register_values[0]=pitch;
    fixed.original_register_values[20]=15u;
    return std::make_shared<const xdk::OriginalXdkFixedGraphicsState>(fixed);
  };
  const auto make_clear=[&](uint32_t owner,eor::native::Size size,std::array<float,4> rgba) {
    xdk::RawCommand c{xdk::CommandKind::ClearF,0x82888C40u,0x8263A008u,{1u,1u,0u,0x1000u}};
    c.captured_clear.emplace();c.captured_clear->flags=1u;
    c.captured_clear->has_color=true;c.captured_clear->color=rgba;
    c.captured_clear_targets=make_state(owner,size);
    c.captured_clear_fixed=make_fixed(size.width);
    return c;
  };
  const auto make_resolve=[&](uint32_t owner,uint32_t dest,eor::native::Size size) {
    xdk::RawCommand c{xdk::CommandKind::Resolve,0x828897F8u,0x8263A014u,{1u,0u,0u,dest}};
    c.captured_resolve_color_owner=owner;
    c.captured_resolve_targets=make_state(owner,size);
    c.captured_resolve_fixed=make_fixed(size.width);
    return c;
  };
  const auto red=make_clear(2u,small,{1,0,0,1});
  const auto blue=make_clear(4u,screen,{0,0,1,1});
  xdk::Frame full{};
  full.sequence=1u;
  full.commands={
    {xdk::CommandKind::SetRenderTarget,0x8287F2C0u,0x8263A000u,{1u,0u,2u}},
    red,make_resolve(2u,3u,small),
    {xdk::CommandKind::SetRenderTarget,0x8287F2C0u,0x8263A000u,{1u,0u,4u}},
    blue,make_resolve(4u,5u,screen),
    {xdk::CommandKind::Present,0x82880778u,0x8263A018u,{1u,5u}}
  };
  auto prefix=full;prefix.commands.resize(3u);
  auto extended=full;extended.commands.resize(5u);
  const auto first=gpu::PlanOriginalNativeTargetPrefix(prefix,1u,5u,screen,screen);
  const auto next=gpu::PlanOriginalNativeTargetPrefix(extended,1u,5u,screen,screen);
  if(!first || !next || !gpu::CanExtendOriginalOpenTargetStorage(*first,*next))
    throw std::runtime_error("Open native GPU test source graph rejected");
  gpu::DiligentSceneTargets scene(device,context);
  if(!scene.PrepareOpen(frame,*first) || !scene.BeginScene() ||
     scene.ResolvedColorSRV() || scene.ResolveScene() ||
     !scene.ClearVerifiedOriginalXdk(*red.captured_clear,small) ||
     !scene.ResolveOriginalIntermediate(3u))
    throw std::runtime_error("First open native scene recording failed");
  auto* before=scene.IntermediateColorSRV(3u);
  if(!before || !before->GetTexture())throw std::runtime_error("First open native Resolve unavailable");
  RefCntAutoPtr<ITexture> retained(before->GetTexture());
  auto incompatible=*next;
  incompatible.graph.extents[2u]={16u,8u};
  if(scene.PrepareOpen(frame,incompatible) || scene.ActiveOriginalColor()!=2u ||
     !scene.IntermediateColorSRV(3u) || scene.IntermediateColorSRV(3u)->GetTexture()!=retained.RawPtr())
    throw std::runtime_error("Rejected open extension disturbed the live image store");
  if(!scene.PrepareOpen(frame,*next) || scene.ActiveOriginalColor()!=2u ||
     !scene.IntermediateColorSRV(3u) || scene.IntermediateColorSRV(3u)->GetTexture()!=retained.RawPtr() ||
     !scene.SetOriginalColorTarget(4u) ||
     !scene.ClearVerifiedOriginalXdk(*blue.captured_clear,screen) ||
     scene.ResolvedColorSRV() || scene.ResolveScene())
    throw std::runtime_error("Open native image extension lost previous GPU contents or authority");
  auto wrong=full;wrong.commands.back().gpr[1]=7u;
  if(scene.SealOpen(frame,wrong) || scene.ResolvedColorSRV() ||
     !scene.SealOpen(frame,full) || scene.ResolvedColorSRV() ||
     !scene.ResolveScene())
    throw std::runtime_error("Open scene terminal sealing failed");
  if(!scene.IntermediateColorSRV(3u) ||
     scene.IntermediateColorSRV(3u)->GetTexture()!=retained.RawPtr() ||
     !scene.ResolvedColorSRV())
    throw std::runtime_error("Terminal sealing replaced a recorded image");
  const auto red_pixels=ReadPixels(device,context,retained);
  const auto blue_pixels=ReadPixels(device,context,scene.ResolvedColorSRV()->GetTexture());
  const auto solid=[](const std::vector<std::byte>& bytes,size_t count,
                      const std::array<std::byte,4>& rgba) {
    if(bytes.size()!=count*4u)return false;
    for(size_t i=0;i<bytes.size();i+=4u)
      if(!std::equal(rgba.begin(),rgba.end(),bytes.begin()+i))return false;
    return true;
  };
  if(!solid(red_pixels,size_t(small.width)*small.height,
           {std::byte{255},std::byte{0},std::byte{0},std::byte{255}}) ||
     !solid(blue_pixels,size_t(w)*h,
           {std::byte{0},std::byte{0},std::byte{255},std::byte{255}}))
    throw std::runtime_error("Open Vulkan scene did not preserve exact prior/final pixels");
  // The game can begin with a depth-only shadow pass, before a color
  // allocation is known. Keep the real depth snapshot across the extension.
  auto depth_clear=make_clear(0u,small,{0,0,0,0});
  auto depth_live=*depth_clear.captured_clear_targets;
  depth_live.original_color_extent.reset();
  (*depth_live.original_color_attachments)[0]={};
  depth_live.original_depth_guest_object=8u;
  depth_live.original_depth_extent=xdk::OriginalSurfaceExtent{small.width,small.height};
  depth_clear.gpr[1]=depth_clear.captured_clear->flags=0x30u;
  depth_clear.captured_clear->has_color=false;
  depth_clear.captured_clear->depth=1.0f;
  depth_clear.captured_clear_targets=std::make_shared<const xdk::OriginalVsMatrices>(depth_live);
  xdk::RawCommand depth_copy{xdk::CommandKind::Resolve,0x828897F8u,0x8263A014u,{1u,4u,0u,12u}};
  depth_copy.captured_resolve_targets=depth_clear.captured_clear_targets;
  depth_copy.captured_resolve_fixed=depth_clear.captured_clear_fixed;
  depth_copy.captured_resolve_destination=xdk::OriginalResolveDestination{12u,small.width,small.height,22u};
  auto depth_full=full;depth_full.sequence=2u;
  depth_full.commands.insert(depth_full.commands.begin(),{
      xdk::RawCommand{xdk::CommandKind::SetRenderTarget,0x8287F2C0u,0x8263A000u,{1u,0u,0u}},
      xdk::RawCommand{xdk::CommandKind::SetDepthStencilSurface,0x8287F628u,0x8263A010u,{1u,8u}},
      depth_clear,depth_copy,
      xdk::RawCommand{xdk::CommandKind::SetDepthStencilSurface,0x8287F628u,0x8263A010u,{1u,0u}}});
  auto depth_first=depth_full;depth_first.commands.resize(4u);
  auto depth_next=depth_full;depth_next.commands.resize(depth_next.commands.size()-2u);
  // No final front is supplied while the initial depth image is recorded.
  const auto shadow=gpu::PlanOriginalNativeTargetPrefix(depth_first,1u,0u,screen,screen);
  const auto growth=gpu::PlanOriginalNativeTargetPrefix(depth_next,1u,5u,screen,screen);
  gpu::DiligentSceneTargets depth_scene(device,context);
  // Open bookkeeping cannot be interpreted as the unknown final MSAA.
  // The graph still allocates every real owner using its observed count.
  auto open_frame=frame;open_frame.samples=4u;
  if(!shadow || !growth || shadow->front || !gpu::IsFrontAgnosticOpenDepthPlan(*shadow) ||
     !shadow->graph.colors.empty() ||
     !depth_scene.PrepareOpen(open_frame,*shadow) || !depth_scene.BeginScene() ||
     depth_scene.ActiveOriginalColor()!=0u || depth_scene.ActiveOriginalDepth()!=8u ||
     !depth_scene.DepthBound() || depth_scene.ResolvedColorSRV() ||
     !depth_scene.ClearVerifiedOriginalXdk(*depth_clear.captured_clear,small) ||
     !depth_scene.ResolveOriginalDepthIntermediate(12u,8u))
    throw std::runtime_error("Depth-only open native shadow pass failed");
  RefCntAutoPtr<ITexture> shadow_image(depth_scene.IntermediatePackedDepthTexture(12u));
  if(!shadow_image || !depth_scene.PrepareOpen(open_frame,*growth) ||
     depth_scene.IntermediatePackedDepthTexture(12u)!=shadow_image.RawPtr() ||
     !depth_scene.SetOriginalDepthTarget(0u) || !depth_scene.SetOriginalColorTarget(2u) ||
     !depth_scene.ClearVerifiedOriginalXdk(*red.captured_clear,small) ||
     !depth_scene.ResolveOriginalIntermediate(3u) ||
     !depth_scene.SetOriginalColorTarget(4u) ||
     !depth_scene.ClearVerifiedOriginalXdk(*blue.captured_clear,screen) ||
     !depth_scene.SealOpen(frame,depth_full) || !depth_scene.ResolveScene() ||
     depth_scene.IntermediatePackedDepthTexture(12u)!=shadow_image.RawPtr() ||
     !depth_scene.ResolvedColorSRV() ||
     !solid(ReadPixels(device,context,depth_scene.ResolvedColorSRV()->GetTexture()),size_t(w)*h,
           {std::byte{0},std::byte{0},std::byte{255},std::byte{255}}))
    throw std::runtime_error("Depth-first scene extension lost its shadow allocation or final pixels");
  std::cout<<"Open native Vulkan image extension and terminal sealing readback passed\n";
}

// Exercise the real Diligent/Vulkan simultaneous binding boundary.
// The fixture owns separate RGBA8/FP16 images; it is not a game-frame proof.
static void VerifyNativeMrtAttachmentBinding(IRenderDevice* device,IDeviceContext* context) {
  namespace gpu=eor::gpu;
  constexpr uint32_t w=64,h=32;
  const eor::native::Size size{w,h};
  const eor::native::FrameGeometry frame{size,size,{0,0,w,h},1,false,true,size};
  gpu::VerifiedSceneFormat format{gpu::NativeColorFormat::Rgba8,gpu::NativeDepthFormat::None,
      true,true,{1,0x100,0,0x900,true,true,false}};
  auto& graph=format.original_graph;
  graph.first_color=graph.final_color=0x100;graph.front_buffer=0x900;
  eor::xdk::OriginalVsMatrices live{};
  live.original_guest_device=1;live.original_rt0_guest_object=0x100;
  live.original_color_extent=eor::xdk::OriginalSurfaceExtent{w,h};
  live.original_color_attachments.emplace();
  GraphicsPipelineDesc pipeline{};
  pipeline.NumRenderTargets=4;pipeline.SmplDesc.Count=1;
  pipeline.DSVFormat=TEX_FORMAT_UNKNOWN;
  for(uint32_t slot=0;slot<4;++slot) {
    const auto id=(slot+1)*0x100u;
    graph.colors.push_back(id);graph.extents.emplace(id,*live.original_color_extent);
    graph.sample_counts.emplace(id,1);
    graph.color_formats.emplace(id,slot%2?gpu::NativeColorFormat::Rgba16Float:gpu::NativeColorFormat::Rgba8);
    (*live.original_color_attachments)[slot]={id,live.original_color_extent};
    pipeline.RTVFormats[slot]=slot%2?TEX_FORMAT_RGBA16_FLOAT:TEX_FORMAT_RGBA8_UNORM;
  }
  const auto plan=gpu::PlanOriginalNativeMrtAttachments(graph,live,4);
  if(!plan || plan->owners[3]!=0x400u)
    throw std::runtime_error("MRT ownership plan failed");
  gpu::DiligentSceneTargets scene(device,context);
  if(!scene.Prepare(frame,format) || !scene.BeginScene())
    throw std::runtime_error("MRT physical image allocation failed");
  auto wrong=pipeline;wrong.RTVFormats[1]=TEX_FORMAT_RGBA8_UNORM;
  if(scene.BindOriginalDrawColorTargets(live,wrong) ||
     !scene.BindOriginalDrawColorTargets(live,pipeline) ||
     scene.SetOriginalColorTarget(0x200) ||
     scene.ResolveScene() ||
     !scene.RestoreOriginalDrawColorTargets() ||
     !scene.SetOriginalColorTarget(0x200) ||
     !scene.SetOriginalColorTarget(0x100))
    throw std::runtime_error("MRT attachment binding or RT0 restoration failed");
  eor::xdk::OriginalXdkClearF clear{};
  clear.flags=1;clear.has_color=true;clear.color={0,1,0,1};
  if(!scene.ClearVerifiedOriginalXdk(clear,size) || !scene.ResolveScene())
    throw std::runtime_error("MRT restoration failed actual RT0 clear/Resolve");
  const auto pixels=ReadPixels(device,context,scene.ResolvedColorSRV()->GetTexture());
  const std::array green{std::byte{0},std::byte{255},std::byte{0},std::byte{255}};
  if(pixels.size()!=w*h*4u)throw std::runtime_error("MRT restored RT0 extent changed");
  for(size_t i=0;i<pixels.size();i+=4)
    if(!std::equal(green.begin(),green.end(),pixels.begin()+i))
      throw std::runtime_error("MRT restoration changed RT0 output");
}

// Controlled XDK state for the original shader integration fixture only.
// Production Draws read these words from the real USA device shadow.
static eor::xdk::OriginalXdkFixedGraphicsState FixtureFixedState(
    uint32_t device,uint32_t color_mask=15,uint32_t samples=0,
    uint32_t pitch=0,uint32_t depth_control=0,uint32_t stencil_ref_mask=0) {
  using State=eor::xdk::OriginalXdkFixedGraphicsState;
  State result{};
  result.original_guest_device=device;
  const auto set=[&](uint32_t reg,uint32_t value) {
    size_t base=0;
    for(size_t g=0;g<State::kCounts.size();++g) {
      const auto first=State::kRegisterBases[g];
      if(reg>=first && reg-first<State::kCounts[g]) {
        result.original_register_values[base+reg-first]=value;
        return;
      }
      base+=State::kCounts[g];
    }
    throw std::runtime_error("Fixture XDK register outside captured groups");
  };
  set(0x2200,depth_control);
  set(0x210d,stencil_ref_mask);
  set(0x2000,(samples<<16)|pitch); // RGBA8/D24S8, exact sample count
  set(0x2104,color_mask);
  set(0x2201,1u|(1u<<16)); // opaque: ONE/ZERO, ADD for color and alpha
  return result;
}

// Independently owned MRT attachments require separate formats, masks and
// blend state. This verifies the production PSO translator, not a
// synthetic substitute for an original game Draw or target graph.
static void VerifyOriginalMrtPipelineState() {
  using namespace eor;
  using State=xdk::OriginalXdkFixedGraphicsState;
  auto fixed=FixtureFixedState(1,0x05afu);
  const auto set=[&](uint32_t reg,uint32_t value) {
    size_t base=0;
    for(size_t g=0;g<State::kCounts.size();++g) {
      const auto first=State::kRegisterBases[g];
      if(reg>=first && reg-first<State::kCounts[g]) {
        fixed.original_register_values[base+reg-first]=value;
        return;
      }
      base+=State::kCounts[g];
    }
    throw std::runtime_error("MRT fixture register outside captured groups");
  };
  set(0x2003,7u<<16);set(0x2004,0);set(0x2005,7u<<16);
  set(0x2209,6u|(7u<<8)|(1u<<16));
  set(0x220a,0x00010001u);
  set(0x220b,0xffffffffu); // masked-off slot: stale blend state has no effect
  auto pass=FillRectPass();
  auto& attachments=pass.exact_render_state;
  attachments.NumRenderTargets=4;
  attachments.RTVFormats[1]=TEX_FORMAT_RGBA16_FLOAT;
  attachments.RTVFormats[2]=TEX_FORMAT_RGBA8_UNORM;
  attachments.RTVFormats[3]=TEX_FORMAT_RGBA16_FLOAT;
  attachments.DSVFormat=TEX_FORMAT_UNKNOWN;
  pass.original_depth_unbound=true;
  const auto derived=gpu::DeriveOriginalXdkGraphicsPipelineState(fixed,attachments);
  if(!derived || !derived->BlendDesc.IndependentBlendEnable ||
     derived->BlendDesc.RenderTargets[0].BlendEnable ||
     !derived->BlendDesc.RenderTargets[1].BlendEnable ||
     derived->BlendDesc.RenderTargets[1].SrcBlend!=BLEND_FACTOR_SRC_ALPHA ||
     derived->BlendDesc.RenderTargets[1].DestBlend!=BLEND_FACTOR_INV_SRC_ALPHA ||
     derived->BlendDesc.RenderTargets[2].BlendEnable ||
     derived->BlendDesc.RenderTargets[3].BlendEnable)
    throw std::runtime_error("Original independent MRT blending rejected or conflated");
  constexpr uint32_t masks[]{15u,10u,5u,0u};
  for(uint32_t i=0;i<4;++i)
    if(static_cast<uint32_t>(derived->BlendDesc.RenderTargets[i].RenderTargetWriteMask)!=masks[i])
      throw std::runtime_error("MRT component mask routed to wrong attachment");
  pass.exact_render_state=*derived;
  if(!gpu::MatchesOriginalXdkGraphicsState(pass,fixed))
    throw std::runtime_error("Exact MRT state failed validation");
  auto wrong=pass;
  wrong.exact_render_state.BlendDesc.RenderTargets[2].RenderTargetWriteMask=static_cast<COLOR_MASK>(0u);
  if(gpu::MatchesOriginalXdkGraphicsState(wrong,fixed))
    throw std::runtime_error("RT2 mask mismatch escaped validation");
  wrong=pass;wrong.exact_render_state.BlendDesc.IndependentBlendEnable=false;
  if(gpu::MatchesOriginalXdkGraphicsState(wrong,fixed))
    throw std::runtime_error("Shared blending accepted for independent MRT");
  wrong=pass;wrong.exact_render_state.RTVFormats[1]=TEX_FORMAT_RGBA8_UNORM;
  if(gpu::DeriveOriginalXdkGraphicsPipelineState(fixed,wrong.exact_render_state))
    throw std::runtime_error("FP16 RT1 silently lowered to RGBA8");
  set(0x2104,0x15afu); // activate unsupported blend encoding in RT3
  if(gpu::DeriveOriginalXdkGraphicsPipelineState(fixed,pass.exact_render_state))
    throw std::runtime_error("Unsupported active RT3 blend silently accepted");
}

// Original FillRect programs and reflection, controlled XDK commands and mesh.
// Drive the production material lookup, scene preflight, DrawIndexed and Resolve.
static void VerifyMaterialReplay(IRenderDevice* device,IDeviceContext* context,
    const char* bank_path,const char* effects_path,const char* reflection_path) {
  namespace gpu=eor::gpu;
  namespace xdk=eor::xdk;
  eor::aot::ShaderBank bank; bank.Load(bank_path);
  eor::aot::EffectCatalog effects; effects.Load(effects_path);
  eor::aot::ReflectionBank reflection; reflection.Load(reflection_path);
  gpu::DiligentAotShaderModules shaders(device);
  gpu::DiligentSceneTargets scene(device,context);
  gpu::DiligentMeshUploadBackend meshes(device);
  constexpr uint32_t width=320,height=200;
  const eor::native::Size size{width,height};
  eor::native::FrameGeometry frame{size,size,{0,0,width,height},1,false,true,size};
  gpu::VerifiedSceneFormat format{gpu::NativeColorFormat::Rgba8,gpu::NativeDepthFormat::D24S8,
      true,true,{1,2,3,4,true,true,false}};
  const auto& screen=format.original_screen;
  const std::array<eor::model::NativePosition,3> triangle{{{-1,-1,0},{3,-1,0},{-1,3,0}}};
  const auto pos=meshes.UploadPositions(triangle);
  const auto ib=meshes.UploadIndices(std::array<uint32_t,3>{0,1,2});
  constexpr uint32_t model=1; // Fixture owner, never an archive model identity.
  gpu::NativeEorDrawBuffers buffers{pos,ib,3,3,{pos},model,0};
  auto pass=FillRectPass();
  pass.exact_host_input_layout={{0,0,3,VT_FLOAT32,False}};
  pass.exact_render_state.DSVFormat=TEX_FORMAT_D24_UNORM_S8_UINT;
  const auto base_state=gpu::DeriveOriginalXdkGraphicsPipelineState(
      FixtureFixedState(screen.guest_device),pass.exact_render_state);
  if(!base_state)throw std::runtime_error("Fixture base XDK state was rejected");
  pass.exact_render_state=*base_state;
  auto overlay=pass;
  overlay.original_depth_unbound=true;
  overlay.exact_render_state.DSVFormat=TEX_FORMAT_UNKNOWN;
  overlay.exact_render_state.DepthStencilDesc.DepthWriteEnable=False;
  auto shared=BufferOf(device,BIND_UNIFORM_BUFFER,std::array<uint32_t,8>{});
  auto constants=[&](IShaderResourceBinding* binding,const auto&...) {
    for(auto stage:{SHADER_TYPE_VERTEX,SHADER_TYPE_PIXEL})
      binding->GetVariableByName(stage,"HulkSharedConstants")->Set(shared);
    return true;
  };
  unsigned composites=0;
  std::vector<std::byte> pixels;
  auto output=[&](ITextureView* image,eor::native::Rect,eor::native::Size) {
    pixels=ReadPixels(device,context,image->GetTexture()); ++composites; return true;
  };
  gpu::DiligentEorDirectBackend backend(device,context,scene,meshes,shaders,bank,effects,frame,format,
      {{model,0,pass,{}},{model,1,overlay,{}},{model,0,overlay,{}}},{buffers},constants,output);

  xdk::FrameCapture capture;
  using Kind=xdk::CommandKind;
  xdk::RawCommand clear{Kind::ClearF,0x82888c40,0,{screen.guest_device,1}};
  clear.captured_clear=xdk::OriginalXdkClearF{};
  clear.captured_clear->flags=1;
  clear.captured_clear->has_color=true;
  clear.captured_clear->color={0,0,1,1};
  capture.RecordCommand(clear);
  std::array<eor::aot::BoundIndexedDraw,2> draws{};
  for(uint32_t i=0;i<draws.size();++i) {
    if(i)capture.RecordCommand({Kind::SetDepthStencilSurface,0x8287f628,0,{screen.guest_device,0}});
    xdk::RawDraw call;
    call.kind=xdk::Kind::DrawIndexedVertices;
    call.function=0x8288e318; call.lr=0x8265b53c; call.gpr={screen.guest_device,4,0,0,3};
    xdk::OriginalVsMatrices live;
    live.original_guest_device=screen.guest_device;
    live.original_rt0_guest_object=screen.guest_rt0;
    live.original_depth_guest_object=i ? 0 : screen.guest_depth;
    live.original_vertex_declaration_guest_object=5;
    live.original_vs_guest_object=6; live.original_ps_guest_object=7;
    const int left=int(i)*int(width/2);
    live.raster=xdk::OriginalRasterWindow{0,0,width,height,0,1,true,
        {left,0,left+int(width/2),int(height)}};
    auto regs=std::make_shared<xdk::OriginalShaderRegisters>();
    regs->complete_float_banks=true;
    regs->fixed_graphics_state=FixtureFixedState(screen.guest_device);
    regs->pixel[21*4+i]=regs->pixel[21*4+3]=1;
    call.observed_vs_matrices=live; call.observed_shader_constants=regs;
    auto& item=draws[i];
    item.original_model_hash=model; item.original_mesh_header_offset=0; item.original_surface_ordinal=i;
    item.effect_hash=pass.original_effect_hash; item.pass_index=pass.original_pass_index;
    item.vertex_source_sha256=pass.original_vertex_shader_sha256;
    item.pixel_source_sha256=pass.original_pixel_shader_sha256;
    item.draw={pos,ib,6,7,3,0,0,capture.NextFrameSequence(),capture.NextDrawOrdinal(),live,regs};
    capture.Record(call);
  }
  capture.RecordCommand({Kind::Resolve,0x828897f8,0,{screen.guest_device,0,0,screen.guest_front_buffer}});
  capture.RecordCommand({Kind::Present,0x82880778,0,{screen.guest_device,screen.guest_front_buffer}});
  const auto timeline=capture.Finish();
  auto wrong=draws;
  wrong.back().original_surface_ordinal=2;
  if(backend.PreflightOriginalScene(wrong))
    throw std::runtime_error("Material replay accepted an unregistered surface");
  eor::aot::ReplayAotScene(frame,draws,bank,effects,reflection,backend,&timeline);
  if(composites!=1 || pixels.size()!=width*height*4)
    throw std::runtime_error("Expected one complete offscreen composite");
  for(size_t i=0;i<pixels.size();i+=4) {
    const bool left=(i/4)%width<width/2;
    const std::array expected{std::byte(left?255:0),std::byte(left?0:255),std::byte{0},std::byte{255}};
    if(!std::equal(expected.begin(),expected.end(),pixels.begin()+i))
      throw std::runtime_error("Two-surface replay changed the expected pixel colors");
  }
  const auto separate_surfaces=pixels;
  draws[1].original_surface_ordinal=0;
  auto wrong_depth=draws;
  wrong_depth[1].draw.guest_vs_matrices->original_depth_guest_object=screen.guest_depth;
  bool rejected=false, scene_started=false;
  try {
    eor::aot::ReplayAotScene(frame,wrong_depth,bank,effects,reflection,backend,&timeline,&scene_started);
  } catch(const std::invalid_argument&) { rejected=true; }
  if(!rejected || scene_started || composites!=1)
    throw std::runtime_error("Accepted a registered depth variant from a different XDK draw");
  eor::aot::ReplayAotScene(frame,draws,bank,effects,reflection,backend,&timeline);
  if(composites!=2 || pixels!=separate_surfaces)
    throw std::runtime_error("Depth switch changed output when both draws shared one surface and effect");
  // The same model/surface/effect and attachment now uses a different
  // live color-write mask. Only green is writable on the second Draw,
  // leaving the blue clear channel intact; a stale PSO would write green.
  auto changed=draws;
  auto changed_regs=std::make_shared<xdk::OriginalShaderRegisters>(
      *changed[1].draw.guest_shader_constants);
  changed_regs->fixed_graphics_state=FixtureFixedState(screen.guest_device,2);
  changed[1].draw.guest_shader_constants=changed_regs;
  auto changed_timeline=timeline;
  changed_timeline.calls[1].observed_shader_constants=changed_regs;
  auto invalid=changed;
  auto invalid_regs=std::make_shared<xdk::OriginalShaderRegisters>(*changed_regs);
  invalid_regs->fixed_graphics_state=FixtureFixedState(screen.guest_device,2,1);
  invalid[1].draw.guest_shader_constants=invalid_regs;
  if(backend.PreflightOriginalScene(invalid))
    throw std::runtime_error("PSO variant changed the scene MSAA contract");
  eor::aot::ReplayAotScene(frame,changed,bank,effects,reflection,backend,&changed_timeline);
  if(composites!=3 || pixels.size()!=width*height*4)
    throw std::runtime_error("Live PSO variant failed to composite");
  for(size_t i=0;i<pixels.size();i+=4) {
    const bool left=(i/4)%width<width/2;
    const std::array expected{std::byte(left?255:0),std::byte(left?0:255),
                              std::byte(left?0:255),std::byte{255}};
    if(!std::equal(expected.begin(),expected.end(),pixels.begin()+i))
      throw std::runtime_error("Live PSO variant failed to preserve masked blue channel");
  }
  // Switching back must not reuse the last variant's pipeline/SRB.
  eor::aot::ReplayAotScene(frame,draws,bank,effects,reflection,backend,&timeline);
  if(composites!=4 || pixels!=separate_surfaces)
    throw std::runtime_error("Base PSO was contaminated by the live state variant");
  // Keep the real FillRect VS/PS and geometry. A strict LESS test (z=0)
  // and stencil EQUAL 7 reveal both cleared planes through the color output.
  auto planes=timeline;
  auto plane_draws=draws;
  for(size_t i=0;i<planes.calls.size();++i) {
    auto& call=planes.calls[i];
    auto& live=*call.observed_vs_matrices;
    live.original_color_extent=xdk::OriginalSurfaceExtent{width,height};
    if(i==0)live.original_depth_extent=live.original_color_extent;
    auto regs=std::make_shared<xdk::OriginalShaderRegisters>(*call.observed_shader_constants);
    regs->fixed_graphics_state=FixtureFixedState(screen.guest_device,15,0,width,
        i==0 ? 3u|(1u<<4)|(2u<<8) : 0u,0xff07u);
    call.observed_shader_constants=regs;
    plane_draws[i].draw.guest_vs_matrices=live;
    plane_draws[i].draw.guest_shader_constants=regs;
  }
  auto& full=*planes.commands[0].captured_clear;
  full.flags=planes.commands[0].gpr[1]=0x31;
  full.depth=1;full.stencil=7;
  auto depth_rect=planes.commands[0];
  depth_rect.gpr[1]=depth_rect.captured_clear->flags=0x10;
  depth_rect.gpr[2]=0x1000;
  depth_rect.captured_clear->has_rect=true;
  depth_rect.captured_clear->rect={10,30,70,120};
  depth_rect.captured_clear->depth=0;
  auto stencil_rect=depth_rect;
  stencil_rect.gpr[1]=stencil_rect.captured_clear->flags=0x20;
  stencil_rect.captured_clear->rect={50,70,110,155};
  stencil_rect.captured_clear->stencil=2;
  planes.commands.insert(planes.commands.begin()+1,{depth_rect,stencil_rect});
  const auto graph=gpu::PlanOriginalNativeTargets(planes,width,height);
  if(!graph)throw std::runtime_error("Graph rejected first full clear followed by depth/stencil rectangles");
  pass.original_color_owner=overlay.original_color_owner=screen.guest_rt0;
  gpu::DiligentEorDirectBackend plane_backend(device,context,scene,meshes,shaders,bank,effects,
      frame,graph->format,{{model,0,pass,{}},{model,0,overlay,{}}},{buffers},constants,output);
  eor::aot::ReplayAotScene(frame,plane_draws,bank,effects,reflection,plane_backend,&planes);
  if(composites!=5 || pixels.size()!=width*height*4)
    throw std::runtime_error("Depth/stencil rectangle replay failed to composite");
  for(uint32_t y=0;y<height;++y)for(uint32_t x=0;x<width;++x) {
    const bool blocked=(x>=10 && x<70 && y>=30 && y<120) ||
                       (x>=50 && x<110 && y>=70 && y<155);
    const bool green=x>=width/2;
    const std::array expected{std::byte(!green && !blocked?255:0),std::byte(green?255:0),
                              std::byte(blocked?255:0),std::byte{255}};
    if(!std::equal(expected.begin(),expected.end(),pixels.begin()+(size_t(y)*width+x)*4))
      throw std::runtime_error("Selective D24S8 clear mismatch at "+std::to_string(x)+","+std::to_string(y)+
          " rgb="+std::to_string(int(pixels[(size_t(y)*width+x)*4]))+","+
          std::to_string(int(pixels[(size_t(y)*width+x)*4+1]))+","+
          std::to_string(int(pixels[(size_t(y)*width+x)*4+2])));
  }
  std::cout<<"Depth-bound and color-only draws shared the same material, all 64000 pixels matched\n";
  std::cout<<"Direct EoR backend replayed two fixture surfaces with original FillRect shaders, "
             "64000 pixels matched in one offscreen composite\n";
}

// Write depth with an authenticated USA vertex program, no fragment program
// and zero RTVs. A later EQUAL color draw exposes the written half by readback.
static void VerifyDetachedDepthDraw(IRenderDevice* device,IDeviceContext* context,
    eor::gpu::DiligentAotShaderModules& modules,const eor::aot::ShaderBank& bank,
    const eor::aot::EffectCatalog& effects,const eor::aot::OriginalVirtualShaderIdentity& ids,
    const eor::aot::OriginalLiveXdkShaderHeaderWitness& witness,uint64_t epoch,
    uint32_t ordinal,IBuffer* shared) {
  namespace gpu=eor::gpu;
  namespace xdk=eor::xdk;
  constexpr uint32_t w=64,h=32;
  auto pass=FillRectPass();
  auto state=pass.exact_render_state;
  state.NumRenderTargets=0;state.RTVFormats[0]=TEX_FORMAT_UNKNOWN;
  state.DSVFormat=TEX_FORMAT_D24_UNORM_S8_UINT;
  state.InputLayout={pass.exact_host_input_layout.data(),1};
  xdk::OriginalVsMatrices live;
  live.original_guest_device=1;live.original_vs_guest_object=0x100;
  live.original_depth_guest_object=8;live.original_depth_extent=xdk::OriginalSurfaceExtent{w,h};
  live.original_color_attachments.emplace();
  auto fixed=FixtureFixedState(1,0,0,w,6u|(7u<<4));
  auto writer=gpu::CreateOriginalVertexOnlyVulkanPipeline(device,modules,bank,ids,witness,
      live,fixed,epoch,ordinal,state);
  const auto& physical=writer.pipeline->GetGraphicsPipelineDesc();
  if(physical.NumRenderTargets || !physical.DepthStencilDesc.DepthWriteEnable)
    throw std::runtime_error("Detached depth PSO lost original write state");
  writer.bindings->GetVariableByName(SHADER_TYPE_VERTEX,"HulkSharedConstants")->Set(shared);
  pass.exact_render_state.DSVFormat=TEX_FORMAT_D24_UNORM_S8_UINT;
  pass.exact_render_state.DepthStencilDesc.DepthEnable=true;
  pass.exact_render_state.DepthStencilDesc.DepthWriteEnable=false;
  pass.exact_render_state.DepthStencilDesc.DepthFunc=COMPARISON_FUNC_EQUAL;
  auto reader=gpu::CreateOriginalVulkanPipeline(device,modules,bank,effects,pass);
  for(auto stage:{SHADER_TYPE_VERTEX,SHADER_TYPE_PIXEL})
    reader.bindings->GetVariableByName(stage,"HulkSharedConstants")->Set(shared);
  std::array<float,1024> registers{};
  registers[21*4]=registers[21*4+3]=1;
  modules.BindDirectFloatRegisters(context,reader.bindings,eor::aot::Stage::Pixel,registers);
  gpu::DiligentSceneTargets scene(device,context);
  eor::native::Size size{w,h};
  eor::native::FrameGeometry frame{size,size,{0,0,w,h},1,false,true,size};
  gpu::VerifiedSceneFormat format{gpu::NativeColorFormat::Rgba8,gpu::NativeDepthFormat::D24S8,
      true,true,{1,4,8,12,true,true,false}};
  auto& graph=format.original_graph;
  graph.colors={4};graph.depths={8};graph.first_depth=8;graph.final_color=4;graph.front_buffer=12;
  graph.extents={{4,{w,h}},{8,{w,h}},{12,{w,h}}};graph.sample_counts={{4,1},{8,1},{12,1}};
  graph.color_formats={{4,gpu::NativeColorFormat::Rgba8},{12,gpu::NativeColorFormat::Rgba8}};
  xdk::OriginalXdkClearF clear{};
  clear.flags=0x10u;clear.depth=1;
  if(!scene.Prepare(frame,format) || !scene.BeginScene() || !scene.DepthBound() ||
     !scene.ClearVerifiedOriginalXdk(clear,size))
    throw std::runtime_error("Depth-only render pass could not initialize its DSV");
  const std::array<float,12> triangle{-1,-1,0,1,3,-1,0,1,-1,3,0,1};
  auto vertex=BufferOf(device,BIND_VERTEX_BUFFER,triangle);
  auto index=BufferOf(device,BIND_INDEX_BUFFER,std::array<uint32_t,3>{0,1,2});
  IBuffer* stream=vertex;Uint64 offset=0;
  context->SetVertexBuffers(0,1,&stream,&offset,RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
  context->SetIndexBuffer(index,0,RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
  const auto draw=[&](const gpu::OriginalVulkanPipeline& pso,int right) {
    context->SetPipelineState(pso.pipeline);
    const Viewport viewport{0.f,0.f,float(w),float(h),0.f,1.f};
    const Rect scissor{0,0,right,int(h)};
    context->SetViewports(1,&viewport,w,h);context->SetScissorRects(1,&scissor,w,h);
    context->CommitShaderResources(pso.bindings,RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
    context->DrawIndexed({3,VT_UINT32,DRAW_FLAG_VERIFY_ALL});
  };
  // Exercise the production attachment gate, not only a manually bound
  // DSV. Reject bad ownership/format/sample count before any actual Draw.
  if(!scene.BindOriginalDepthOnlyDrawTarget(live,physical))
    throw std::runtime_error("Production DSV-only draw gate rejected its exact target");
  auto wrong_live=live;
  wrong_live.original_depth_guest_object=9;
  auto wrong_samples=physical;
  wrong_samples.SmplDesc.Count=2;
  auto wrong_format=physical;
  wrong_format.DSVFormat=TEX_FORMAT_UNKNOWN;
  auto wrong_color=physical;
  wrong_color.NumRenderTargets=1;
  wrong_color.RTVFormats[0]=TEX_FORMAT_RGBA8_UNORM;
  if(scene.BindOriginalDepthOnlyDrawTarget(wrong_live,physical) ||
     scene.BindOriginalDepthOnlyDrawTarget(live,wrong_samples) ||
     scene.BindOriginalDepthOnlyDrawTarget(live,wrong_format) ||
     scene.BindOriginalDepthOnlyDrawTarget(live,wrong_color))
    throw std::runtime_error("Production DSV-only gate accepted a mismatched attachment");
  draw(writer,w/2);
  clear.flags=1;clear.has_color=true;clear.color={0,0,1,1};
  if(!scene.SetOriginalColorTarget(4) || !scene.DepthBound() ||
     !scene.ClearVerifiedOriginalXdk(clear,size))
    throw std::runtime_error("Reattaching color lost the preceding DSV-only draw");
  if(scene.BindOriginalDepthOnlyDrawTarget(live,physical))
    throw std::runtime_error("DSV-only draw gate accepted a reattached color target");
  draw(reader,w);
  if(!scene.ResolveScene())throw std::runtime_error("Depth comparison resolve failed");
  const auto pixels=ReadPixels(device,context,scene.ResolvedColorSRV()->GetTexture());
  for(uint32_t i=0;i<w*h;++i) {
    const bool hit=(i%w)<w/2;
    const std::array expected{std::byte(hit?255:0),std::byte{0},std::byte(hit?0:255),std::byte{255}};
    if(!std::equal(expected.begin(),expected.end(),pixels.begin()+4*i))
      throw std::runtime_error("Depth-only indexed draw failed physical depth comparison");
  }
  // A later source frame can fail while only its DSV is bound. The
  // image store remains valid, even though the current color pointer is
  // null. Hold a strong reference so pointer reuse cannot fake this test.
  RefCntAutoPtr<ITexture> prior_color{scene.ResolvedColorSRV()->GetTexture()};
  if(!scene.Prepare(frame,format) || !scene.BeginScene() ||
     !scene.BindOriginalDepthOnlyDrawTarget(live,physical))
    throw std::runtime_error("Repeated detached depth scene failed");
  scene.AbortScene();
  if(scene.ResolvedColorSRV())
    throw std::runtime_error("Aborted depth-only scene exposed stale pixels");
  if(!scene.Prepare(frame,format) || !scene.BeginScene() ||
     !scene.SetOriginalColorTarget(4) ||
     !scene.ClearVerifiedOriginalXdk(clear,size) || !scene.ResolveScene() ||
     !scene.ResolvedColorSRV() ||
     scene.ResolvedColorSRV()->GetTexture()!=prior_color.RawPtr())
    throw std::runtime_error("Detached depth rollback recreated the native image store");
  const auto restored=ReadPixels(device,context,scene.ResolvedColorSRV()->GetTexture());
  for(size_t i=0;i<restored.size();i+=4) {
    const std::array blue{std::byte{0},std::byte{0},std::byte{255},std::byte{255}};
    if(!std::equal(blue.begin(),blue.end(),restored.begin()+i))
      throw std::runtime_error("Reused depth rollback color retained stale pixels");
  }
  std::cout<<"Vertex-only DSV write preserved depth for 2048 verified color pixels\n";
}

// Shader objects and the command timeline below belong to the test. The glyph
// stream, shader containers, atlas and texture fetch are supplied privately.
static void VerifyStagedGlyphReplay(IRenderDevice* device,IDeviceContext* context,
    eor::gpu::DiligentAotShaderModules& modules,const eor::aot::ShaderBank& bank,
    const eor::aot::EffectCatalog& effects,eor::gpu::VerifiedOriginalGraphicsPass pass,
    eor::gpu::DiligentOriginalTextureResidency& residency,IBuffer* shared,
    const std::vector<std::byte>& glyphs,const std::array<uint32_t,6>& fetch,
    eor::native::Size size,const std::vector<std::byte>& expected_bgra,
    const char* reflection_path,const char* virtual_path,const char* source_dir) {
  namespace xdk=eor::xdk;
  namespace gpu=eor::gpu;
  namespace aot=eor::aot;
  aot::ReflectionBank reflection;
  reflection.Load(reflection_path);
  aot::OriginalVirtualShaderIdentity identities;
  identities.Load(virtual_path);
  const xdk::FrameCapture first_frame;
  const auto sequence=first_frame.NextFrameSequence();
  const auto ordinal=first_frame.NextDrawOrdinal();
  std::optional<aot::OriginalPixelSamplerControls> pixel_sampling;
  auto shader_object=[&](const aot::Digest& digest,aot::Stage stage,uint32_t object,uint64_t epoch) {
    std::string name;
    constexpr char hex[]="0123456789abcdef";
    for(auto b:digest) { name+=hex[b>>4];name+=hex[b&15]; }
    std::ifstream file(std::filesystem::path(source_dir)/(name+".xenos.bin"),std::ios::binary);
    std::vector<uint8_t> container{std::istreambuf_iterator<char>(file),{}};
    if(aot::SourceSha256(container)!=digest)throw std::runtime_error("Font shader container SHA mismatch");
    if(stage==aot::Stage::Pixel)
      pixel_sampling=aot::ReadOriginalPixelSamplerControls(container,digest);
    const size_t header=object+(stage==aot::Stage::Vertex ? 872u : 40u);
    std::vector<uint8_t> memory(header+container.size());
    std::copy(container.begin(),container.end(),memory.begin()+header);
    auto read=[](void* state,uint32_t address,std::byte* bytes,size_t count) {
      const auto& memory=*static_cast<const std::vector<uint8_t>*>(state);
      if(address>memory.size() || count>memory.size()-address)return false;
      std::memcpy(bytes,memory.data()+address,count);
      return true;
    };
    return aot::ObserveOriginalBoundXdkShader(identities,object,stage,read,&memory,epoch,ordinal);
  };
  const auto depth_shader=shader_object(FillRectPass().original_vertex_shader_sha256,
      aot::Stage::Vertex,0x100,sequence);
  if(!depth_shader)throw std::runtime_error("Original vertex-only fixture shader identity unavailable");
  VerifyDetachedDepthDraw(device,context,modules,bank,effects,identities,*depth_shader,sequence,ordinal,shared);
  gpu::VerifiedSceneFormat format{gpu::NativeColorFormat::Rgba8,gpu::NativeDepthFormat::D24S8,
      true,true,{1,2,3,4,true,true,false}};
  const auto& screen=format.original_screen;
  eor::native::FrameGeometry frame{size,size,{0,0,size.width,size.height},1,false,true,{1280,720}};
  pass.original_view_space=gpu::VerifiedOriginalViewSpace::OriginalAspectHud;
  pass.original_view_space_verified=pass.original_hud_clip_coordinates_verified=true;
  pass.exact_render_state.RTVFormats[0]=TEX_FORMAT_RGBA8_UNORM;
  pass.exact_render_state.DSVFormat=TEX_FORMAT_D24_UNORM_S8_UINT;
  const auto fixed=FixtureFixedState(screen.guest_device);
  const auto state=gpu::DeriveOriginalXdkGraphicsPipelineState(fixed,pass.exact_render_state);
  if(!state)throw std::runtime_error("Font fixture XDK state is unsupported");
  pass.exact_render_state=*state;
  constexpr uint32_t fixture_owner=1,atlas_hash=0xdad1dd22;
  gpu::VerifiedEorSampler sampler{fixture_owner,0,pass.original_effect_hash,pass.original_pass_index,
      atlas_hash,0,gpu::OriginalSamplerStage::Pixel,"HulkTexture2D_s0",true,true,true};
  gpu::VerifiedNativeMaterialPass material{fixture_owner,0,pass,
      {{sampler,gpu::OriginalTextureColorSpace::Linear,gpu::OriginalTextureViewKind::Native2D}}};
  gpu::DiligentMeshUploadBackend meshes(device);
  gpu::DiligentSceneTargets scene(device,context);
  unsigned composites=0;
  bool mask_all_color=false;
  auto output=[&](ITextureView* image,eor::native::Rect,eor::native::Size) {
    auto rgba=ReadPixels(device,context,image->GetTexture());
    for(size_t i=0;i<rgba.size();i+=4)std::swap(rgba[i],rgba[i+2]);
    if(mask_all_color) {
      const std::array clear_pixel{std::byte{255},std::byte{0},std::byte{255},std::byte{255}};
      for(size_t i=0;i<rgba.size();i+=4)
        if(!std::equal(clear_pixel.begin(),clear_pixel.end(),rgba.begin()+i))
          throw std::runtime_error("Font_Main variant wrote masked color channels");
    } else if(rgba!=expected_bgra)throw std::runtime_error("Staged Font_Main readback differs from reference");
    ++composites;return true;
  };
  auto constants=[&](IShaderResourceBinding* binding,const auto&...) {
    for(auto stage:{SHADER_TYPE_VERTEX,SHADER_TYPE_PIXEL})
      binding->GetVariableByName(stage,"HulkSharedConstants")->Set(shared);
    return true;
  };
  gpu::DiligentEorDirectBackend backend(device,context,scene,meshes,modules,bank,effects,frame,format,
      gpu::AcquireVerifiedNativeMaterialPasses({&material,1},residency),{},constants,output);
  xdk::RawDraw call;
  call.kind=xdk::Kind::EndVertices;call.function=0x8288d8f8;call.lr=0x82676344;call.gpr[0]=screen.guest_device;
  xdk::OriginalVsMatrices live;
  live.original_guest_device=screen.guest_device;live.original_rt0_guest_object=screen.guest_rt0;
  live.original_depth_guest_object=screen.guest_depth;live.original_vertex_declaration_guest_object=8;
  live.original_vs_guest_object=0x100;live.original_ps_guest_object=0x200;
  live.original_texture_guest_objects[0]=0x300;
  live.raster=xdk::OriginalRasterWindow{0,0,1280,720,0,1};
  call.observed_vs_matrices=live;
  call.original_font_fetch=fetch;call.original_pixel_texture_keys[0]=atlas_hash;
  call.observed_live_vertex_shader_header=shader_object(pass.original_vertex_shader_sha256,aot::Stage::Vertex,live.original_vs_guest_object,sequence);
  call.observed_live_pixel_shader_header=shader_object(pass.original_pixel_shader_sha256,aot::Stage::Pixel,live.original_ps_guest_object,sequence);
  if(!call.observed_live_vertex_shader_header || !call.observed_live_pixel_shader_header)
    throw std::runtime_error("Could not identify Font_Main shader headers");
  call.observed_live_eor_effect_pass=aot::ResolveOriginalLiveEorEffectPass(identities,effects,
      *call.observed_live_vertex_shader_header,*call.observed_live_pixel_shader_header,
      live.original_vs_guest_object,live.original_ps_guest_object,sequence,ordinal);
  xdk::OriginalEorShaderMethodAtDraw parent;
  parent.original_shader_method_guest=0x8266a0c0;parent.original_shader_vtable_guest=0x8206ed6c;
  parent.original_shader_instance_guest=0x400;parent.nesting_depth=1;
  parent.original_pass_material_context_guest=0x600;parent.original_pass_state_one_based=1;
  parent.original_pass_vertex_handle_entry_guest=0x640;parent.original_pass_pixel_handle_entry_guest=0x644;
  parent.original_shader_method_vtable_verified=parent.original_pass_vs_ps_xdk_binding_verified=true;
  parent.original_pass_sampler_slots_verified=parent.original_pass_live_texture_objects_present=true;
  parent.original_pass_sampler_slot_mask=1;parent.original_pass_vs_xdk_guest_object=live.original_vs_guest_object;
  parent.original_pass_ps_xdk_guest_object=live.original_ps_guest_object;
  call.original_engine_shader_method=parent;
  auto regs=std::make_shared<xdk::OriginalShaderRegisters>();
  regs->complete_float_banks=true;regs->fixed_graphics_state=fixed;call.observed_shader_constants=regs;
  auto vb=std::make_shared<xdk::OriginalGuestBufferBytes>();
  vb->guest_address=vb->guest_object=0x500;vb->guest_size=static_cast<uint32_t>(glyphs.size());vb->bytes=glyphs;
  call.inline_glyphs=xdk::OriginalInlineGlyphBatch{live.original_vertex_declaration_guest_object,vb->guest_size/24,vb};
  const auto layout=eor::ui::ResolveUsaInlineFontLayout(call);
  if(!layout)throw std::runtime_error("Original Font_Main declaration unresolved");
  const auto staged=backend.StageVerifiedOriginalFontDraw(call,*layout,sequence,ordinal,fixture_owner,0,identities);
  using Kind=xdk::CommandKind;
  xdk::RawCommand clear{Kind::ClearF,0x82888c40,0,{screen.guest_device,1}};
  clear.captured_clear=xdk::OriginalXdkClearF{};
  clear.captured_clear->flags=1;clear.captured_clear->has_color=true;clear.captured_clear->color={1,0,1,1};
  auto replay=[&](const xdk::RawDraw& source,const aot::BoundIndexedDraw& draw,gpu::DiligentEorDirectBackend& gpu_backend) {
    xdk::FrameCapture commands;
    commands.RecordCommand(clear);commands.Record(source);
    commands.RecordCommand({Kind::Resolve,0x828897f8,0,{screen.guest_device,0,0,screen.guest_front_buffer}});
    commands.RecordCommand({Kind::Present,0x82880778,0,{screen.guest_device,screen.guest_front_buffer}});
    const auto timeline=commands.Finish();
    aot::ReplayAotScene(frame,{&draw,1},bank,effects,reflection,gpu_backend,&timeline);
  };
  replay(call,staged,backend);
  if(composites!=1)throw std::runtime_error("Staged glyph replay did not complete exactly once");
  backend.RetireCompletedOriginalFontDraws(sequence); // ReadPixels waited for completion.
  // Keep the original material and glyphs, but use another genuine XDK
  // color-mask state. The variant must retain a matching atlas SRB.
  auto masked=call;
  auto masked_regs=std::make_shared<xdk::OriginalShaderRegisters>(*regs);
  // The original mask may leave unused RT1..3 enabled. The exact
  // Font_Main fragment program only writes RT0, whose mask is zero.
  masked_regs->fixed_graphics_state=FixtureFixedState(screen.guest_device,0xfff0u);
  masked.observed_shader_constants=masked_regs;
  const auto masked_draw=backend.StageVerifiedOriginalFontDraw(masked,*layout,sequence,ordinal,fixture_owner,0,identities);
  mask_all_color=true;
  replay(masked,masked_draw,backend);
  backend.RetireCompletedOriginalFontDraws(sequence);
  mask_all_color=false;
  const auto restored=backend.StageVerifiedOriginalFontDraw(call,*layout,sequence,ordinal,fixture_owner,0,identities);
  replay(call,restored,backend);
  backend.RetireCompletedOriginalFontDraws(sequence);
  if(composites!=3)throw std::runtime_error("Font_Main PSO variant or base restoration failed");
  // Reuse the captured attributes as a controlled indexed mesh. The world
  // uploader packs positions as float3, UV and color as separate float4 arrays.
  // The original shader fetches only two components from the UV stream.
  const auto decoded=eor::ui::DecodeUsaInlineGlyphPayload(glyphs);
  std::vector<eor::model::NativePosition> xyz;
  for(const auto& v:decoded.positions)xyz.push_back({v[0],v[1],v[2]});
  const auto pos=meshes.UploadPositions(xyz);
  const auto uv=meshes.UploadDecodedAttributes(decoded.texcoords);
  const auto color=meshes.UploadDecodedAttributes(decoded.colors);
  const auto ib=meshes.UploadIndices(decoded.triangle_indices);
  gpu::NativeEorDrawBuffers buffers{pos,ib,static_cast<uint32_t>(xyz.size()),
      static_cast<uint32_t>(decoded.triangle_indices.size()),{pos,uv,color},fixture_owner,0};
  material.original_pipeline.original_dynamic_font_vertex_layout_verified=false;
  gpu::DiligentEorDirectBackend world(device,context,scene,meshes,modules,bank,effects,frame,format,
      gpu::AcquireVerifiedNativeMaterialPasses({&material,1},residency),{buffers},constants,output);
  auto indexed=call;
  indexed.kind=xdk::Kind::DrawIndexedVertices;indexed.function=0x8288e318;indexed.lr=0x8265b53c;
  indexed.gpr={screen.guest_device,4,0,0,buffers.index_count};
  indexed.inline_glyphs.reset();indexed.original_engine_shader_method.reset();
  auto world_regs=std::make_shared<xdk::OriginalShaderRegisters>(*regs);
  world_regs->pixel_fetch[0]=fetch;world_regs->valid_pixel_fetch=1;
  indexed.observed_shader_constants=world_regs;
  auto draw=staged;
  draw.draw.vertex_buffer=pos;draw.draw.index_buffer=ib;draw.draw.guest_shader_constants=world_regs;
  draw.original_mesh_header_offset=0;draw.original_dynamic_font_draw=false;
  draw.source_nonindexed_linearization_verified=false;draw.original_pixel_sampling=pixel_sampling;
  replay(indexed,draw,world);
  if(composites!=4)throw std::runtime_error("Indexed mesh did not reproduce the captured glyph image");
  // Two consecutive indexed batches can have identical material context,
  // surface ordinal and shader pair while the first batch still owns its
  // descriptors. Stage both before retiring either, and inspect both images.
  gpu::DecodedRuntimeGeometry geometry;
  geometry.attributes={decoded.positions,decoded.texcoords,decoded.colors};
  // Match DecodeOriginalRuntimeGeometry for the source float3 and float2
  // declarations when expanding them to the runtime float4 vertex streams.
  for(auto& v:geometry.attributes[0])v[3]=1.f;
  for(auto& v:geometry.attributes[1])v[3]=1.f;
  geometry.integer_attributes.resize(geometry.attributes.size());
  geometry.indices=decoded.triangle_indices;
  geometry.vertex_count=buffers.vertex_count;
  geometry.layout=material.original_pipeline.exact_host_input_layout;
  for(auto& stream:geometry.layout) {
    stream.NumComponents=4;
    stream.Stride=16;
    stream.RelativeOffset=0;
  }
  auto batch=material;
  batch.original_model_hash=parent.original_pass_material_context_guest;
  auto& image=batch.original_images.front().original_binding;
  image.original_model_hash=batch.original_model_hash;
  image.original_runtime_material=true;
  batch.original_pipeline.exact_host_input_layout=geometry.layout;
  batch.original_pipeline.original_runtime_draw_verified=true;
  gpu::DiligentEorDirectBackend transient(device,context,scene,meshes,modules,bank,effects,
      frame,format,{},{},constants,output);
  xdk::FrameCapture sequence_capture;
  auto stage=[&](bool masked,bool immediate=false) {
    const auto epoch=sequence_capture.NextFrameSequence();
    auto source=indexed;
    source.original_engine_shader_method=parent;
    source.observed_live_vertex_shader_header=shader_object(pass.original_vertex_shader_sha256,
        aot::Stage::Vertex,live.original_vs_guest_object,epoch);
    source.observed_live_pixel_shader_header=shader_object(pass.original_pixel_shader_sha256,
        aot::Stage::Pixel,live.original_ps_guest_object,epoch);
    if(!source.observed_live_vertex_shader_header || !source.observed_live_pixel_shader_header ||
       !pixel_sampling)throw std::runtime_error("Original shader fixture has no sampler witness");
    source.observed_live_pixel_shader_header->pixel_sampling=pixel_sampling;
    source.observed_live_eor_effect_pass=aot::ResolveOriginalLiveEorEffectPass(identities,effects,
        *source.observed_live_vertex_shader_header,*source.observed_live_pixel_shader_header,
        live.original_vs_guest_object,live.original_ps_guest_object,epoch,0);
    auto registers=std::make_shared<xdk::OriginalShaderRegisters>(*world_regs);
    registers->fixed_graphics_state=FixtureFixedState(screen.guest_device,masked?0u:15u);
    source.observed_shader_constants=registers;
    batch.original_pipeline.original_runtime_frame=epoch;
    auto actual_geometry=geometry;
    if(immediate) {
      // Replay the SAME original glyph bytes and shader through the
      // generic immediate stream producer, without a synthetic VB.
      source.kind=xdk::Kind::EndVertices;source.function=0x8288d8f8;
      source.lr=0x82676344;source.gpr={screen.guest_device};
      xdk::UsaVertexDeclaration declaration{live.original_vertex_declaration_guest_object,1,true};
      declaration.elements={{0,0,0x2a23b9u,0},{0,12,0x182886u,0xa0000u},
                            {0,16,0x2c23a5u,0x50000u}};
      source.inline_vertices=xdk::OriginalInlineVertexBatch{
          std::move(declaration),13u,24u,vb->guest_size/24u,vb};
      const auto* vertex=bank.Find(pass.original_vertex_shader_sha256,aot::Stage::Vertex);
      if(!vertex)throw std::runtime_error("Immediate fixture vertex shader unavailable");
      actual_geometry=gpu::live::DecodeOriginalRuntimeGeometry(source,gpu::live::InspectScalarInterface(*vertex));
      if(actual_geometry.indices!=geometry.indices ||
         actual_geometry.vertex_count!=geometry.vertex_count)
        throw std::runtime_error("Immediate source geometry differs from the indexed reference");
    }
    const auto item=transient.StageOriginalRuntimeDraw(source,epoch,0,batch,actual_geometry,residency);
    sequence_capture.RecordCommand(clear);
    sequence_capture.Record(source);
    sequence_capture.RecordCommand({Kind::Resolve,0x828897f8,0,{screen.guest_device,0,0,screen.guest_front_buffer}});
    sequence_capture.RecordCommand({Kind::Present,0x82880778,0,{screen.guest_device,screen.guest_front_buffer}});
    return std::pair{sequence_capture.Finish(),item};
  };
  const auto [first,first_item]=stage(false);
  const auto [second,second_item]=stage(true);
  aot::ReplayAotScene(frame,{&first_item,1},bank,effects,reflection,transient,&first);
  transient.RetireCompletedOriginalFontDraws(first.sequence);
  mask_all_color=true;
  aot::ReplayAotScene(frame,{&second_item,1},bank,effects,reflection,transient,&second);
  transient.RetireCompletedOriginalFontDraws(second.sequence);
  if(composites!=6)throw std::runtime_error("Repeated runtime Draw lost one material generation");
  mask_all_color=false;
  const auto [immediate_frame,immediate_draw]=stage(false,true);
  aot::ReplayAotScene(frame,{&immediate_draw,1},bank,effects,reflection,transient,&immediate_frame);
  transient.RetireCompletedOriginalFontDraws(immediate_frame.sequence);
  if(composites!=7)throw std::runtime_error("Original immediate stream did not reproduce the reference image");
  std::cout<<"Native immediate stream matched the captured glyph reference\n";
  std::cout<<"Native indexed XYZ/UV/color mesh matched the captured glyph reference\n";
  std::cout<<"Production Font_Main replay matched "<<size.width*size.height<<" pixels in one offscreen composite\n";
}

// Sample real graph-owned Resolve views with the original Font_Main shader.
// Overwrite the source attachments after the copy to expose stale bindings.
// This test is also run by --mixed-targets, with no private game inputs.
// Per-pixel distinct bytes distinguish a true sample roundtrip from
// averaging, quadrant copying or a constant fill.
// Exercise real scene allocation, ClearF quantization, packed depth
// region copies, and the separate original-range R32_FLOAT sampled image.
static std::vector<std::byte> ReadPackedStencil(IRenderDevice* device,IDeviceContext* context,ITexture* image) {
  if(!image || image->GetDesc().SampleCount!=1u)throw std::runtime_error("Stencil readback requires packed single-sample image");
  const auto w=image->GetDesc().Width,h=image->GetDesc().Height;
  TextureViewDesc stencil_desc{};
  stencil_desc.ViewType=TEXTURE_VIEW_SHADER_RESOURCE;
  if(image->GetDesc().Format==TEX_FORMAT_D24_UNORM_S8_UINT)
    stencil_desc.Format=TEX_FORMAT_X24_TYPELESS_G8_UINT;
  else if(image->GetDesc().Format==TEX_FORMAT_D32_FLOAT_S8X24_UINT)
    stencil_desc.Format=TEX_FORMAT_X32_TYPELESS_G8X24_UINT;
  else throw std::runtime_error("Unexpected stencil format");
  RefCntAutoPtr<ITextureView> stencil;
  image->CreateView(stencil_desc,&stencil);
  TextureDesc out{};
  out.Name="Native stencil byte readback";out.Type=RESOURCE_DIM_TEX_2D;
  out.Width=w;out.Height=h;out.Format=TEX_FORMAT_RGBA8_UNORM;
  out.MipLevels=1;out.BindFlags=BIND_RENDER_TARGET;
  RefCntAutoPtr<ITexture> target;
  device->CreateTexture(out,nullptr,&target);
  if(!stencil || !target)throw std::runtime_error("Stencil readback image allocation failed");
  const auto shader=[&](const uint32_t* code,size_t bytes,SHADER_TYPE stage) {
    ShaderCreateInfo ci{};ci.Desc.Name="Native stencil readback";
    ci.Desc.ShaderType=stage;ci.Desc.UseCombinedTextureSamplers=false;
    ci.EntryPoint="main";ci.ByteCode=code;ci.ByteCodeSize=bytes;
    RefCntAutoPtr<IShader> result;device->CreateShader(ci,&result);return result;
  };
  const auto& vs_code=eor::gpu::relayout::kRelayoutVS;
  const auto& ps_code=eor::gpu::relayout::kStencilReadback;
  auto vs=shader(vs_code,sizeof(vs_code),SHADER_TYPE_VERTEX);
  auto ps=shader(ps_code,sizeof(ps_code),SHADER_TYPE_PIXEL);
  if(!vs || !ps)throw std::runtime_error("Stencil readback shader creation failed");
  GraphicsPipelineStateCreateInfo ci{};
  ci.PSODesc.Name="Native stencil readback";
  ci.PSODesc.PipelineType=PIPELINE_TYPE_GRAPHICS;
  ci.PSODesc.ResourceLayout.DefaultVariableType=SHADER_RESOURCE_VARIABLE_TYPE_MUTABLE;
  ci.pVS=vs;ci.pPS=ps;
  auto& pipeline=ci.GraphicsPipeline;
  pipeline.PrimitiveTopology=PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
  pipeline.RasterizerDesc.CullMode=CULL_MODE_NONE;
  pipeline.DepthStencilDesc.DepthEnable=false;
  pipeline.DepthStencilDesc.DepthWriteEnable=false;
  pipeline.NumRenderTargets=1;pipeline.RTVFormats[0]=out.Format;
  RefCntAutoPtr<IPipelineState> pso;
  device->CreateGraphicsPipelineState(ci,&pso);
  if(!pso)throw std::runtime_error("Stencil readback PSO creation failed");
  RefCntAutoPtr<IShaderResourceBinding> binding;
  pso->CreateShaderResourceBinding(&binding,true);
  if(!binding || !binding->GetVariableByName(SHADER_TYPE_PIXEL,"Source"))
    throw std::runtime_error("Stencil readback binding missing");
  binding->GetVariableByName(SHADER_TYPE_PIXEL,"Source")->Set(stencil);
  auto* rtv=target->GetDefaultView(TEXTURE_VIEW_RENDER_TARGET);
  if(!rtv)throw std::runtime_error("Stencil readback RTV missing");
  context->SetRenderTargets(1,&rtv,nullptr,RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
  const Viewport vp{0.f,0.f,float(w),float(h),0.f,1.f};
  const Rect clip{0,0,int(w),int(h)};
  context->SetViewports(1,&vp,w,h);context->SetScissorRects(1,&clip,w,h);
  context->SetPipelineState(pso);
  context->CommitShaderResources(binding,RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
  context->Draw(DrawAttribs{3,DRAW_FLAG_NONE});
  context->SetRenderTargets(0,nullptr,nullptr,RESOURCE_STATE_TRANSITION_MODE_NONE);
  return ReadPixels(device,context,target);
}

static void VerifyFloat24SceneResolve(IRenderDevice* device,IDeviceContext* context,
    eor::gpu::DiligentAotShaderModules& modules,const eor::aot::ShaderBank& bank,
    const eor::aot::EffectCatalog& effects) {
  namespace gpu=eor::gpu;
  constexpr Uint32 w=16,h=16;
  const eor::native::Size size{w,h};
  const eor::native::FrameGeometry frame{size,size,{0,0,w,h},1,false,true,size};
  gpu::VerifiedSceneFormat format{gpu::NativeColorFormat::Rgba8,gpu::NativeDepthFormat::D24S8,
      true,true,{1,4,6,12,true,true,false}};
  auto& g=format.original_graph;
  g.colors={4};g.depths={6};g.float24_depth_owners={6};g.resolves={8};
  g.depth_resolves={{8,6}};g.first_color=g.final_color=4;g.first_depth=6;g.front_buffer=12;
  g.color_formats={{4,gpu::NativeColorFormat::Rgba8},{12,gpu::NativeColorFormat::Rgba8}};
  for(auto id:{4u,6u,8u,12u}) {g.extents[id]={w,h};g.sample_counts[id]=1u;}
  gpu::DiligentSceneTargets scene(device,context);
  eor::xdk::OriginalXdkClearF clear{};clear.flags=0x31;clear.has_color=true;clear.color={0,0,1,1};
  clear.depth=std::bit_cast<float>(0x3f00000cu);clear.stencil=0x39;
  if(!scene.Prepare(frame,format) || !scene.BeginScene() ||
     !scene.ClearVerifiedOriginalXdk(clear,size))throw std::runtime_error("Float24 scene clear setup failed");
  const eor::xdk::OriginalResolveRegion left{{0,0,8,16},{0,0}},right{{8,0,16,16},{8,0}};
  if(!scene.ResolveOriginalDepthIntermediate(8,6,left) ||
     scene.IntermediateColorSRV(8,gpu::OriginalResolvedView::DepthFloatRR11))
    throw std::runtime_error("Float24 partial Resolve published incomplete texture");
  const auto left_depth=eor::xdk::DecodeDepth20e4(eor::xdk::EncodeDepth20e4(clear.depth,eor::xdk::Depth20e4Rounding::NearestEven));
  clear.flags=0x10;clear.has_color=false;clear.has_rect=true;clear.rect={8,0,16,16};clear.depth=1.f;
  if(!scene.ClearVerifiedOriginalXdk(clear,size))
    throw std::runtime_error("Float24 scene regional clear failed");
  // Actual original USA shader pair, with native PSO and SRB, writes the
  // right half of the graph-owned depth image. The left half is already
  // snapshotted. Never substitute a fixture-only shader or a second clear.
  auto pass=FillRectPass();
  pass.original_depth20e4_mode=gpu::Depth20e4Mode::NearestEven;
  auto& state=pass.exact_render_state;
  state.DSVFormat=TEX_FORMAT_D32_FLOAT_S8X24_UINT;
  auto& ds=state.DepthStencilDesc;
  ds.DepthEnable=True;ds.DepthWriteEnable=True;ds.DepthFunc=COMPARISON_FUNC_LESS;
  ds.StencilEnable=True;ds.StencilReadMask=0xff;ds.StencilWriteMask=0xff;
  ds.FrontFace.StencilFunc=COMPARISON_FUNC_ALWAYS;
  ds.FrontFace.StencilFailOp=STENCIL_OP_KEEP;
  ds.FrontFace.StencilDepthFailOp=STENCIL_OP_KEEP;
  ds.FrontFace.StencilPassOp=STENCIL_OP_REPLACE;
  ds.BackFace=ds.FrontFace;
  auto writer=gpu::CreateOriginalVulkanPipeline(device,modules,bank,effects,pass);
  if(!writer.pipeline || !writer.bindings)throw std::runtime_error("Float24 scene original Draw pipeline unavailable");
  auto shared=BufferOf(device,BIND_UNIFORM_BUFFER,std::array<uint32_t,8>{});
  for(auto stage:{SHADER_TYPE_VERTEX,SHADER_TYPE_PIXEL}) {
    auto* var=writer.bindings->GetVariableByName(stage,"HulkSharedConstants");
    if(!var)throw std::runtime_error("Float24 scene original Draw ABI changed");
    var->Set(shared);
  }
  const float guest_draw_depth=std::bit_cast<float>(0x3e80000cu);
  const std::array<float,12> triangle{-1,-1,guest_draw_depth,1,3,-1,guest_draw_depth,1,-1,3,guest_draw_depth,1};
  auto vb=BufferOf(device,BIND_VERTEX_BUFFER,triangle);
  auto ib=BufferOf(device,BIND_INDEX_BUFFER,std::array<uint32_t,3>{0,1,2});
  IBuffer* stream=vb.RawPtr();Uint64 offset=0;
  const Viewport vp{0,0,float(w),float(h),0,1};
  const Rect sc{8,0,16,16};
  context->SetPipelineState(writer.pipeline);
  context->SetViewports(1,&vp,w,h);context->SetScissorRects(1,&sc,w,h);
  context->SetVertexBuffers(0,1,&stream,&offset,RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
  context->SetIndexBuffer(ib,0,RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
  context->SetStencilRef(0x5a);
  std::array<float,1024> constants{};constants[21*4+1]=1;constants[21*4+3]=1;
  modules.BindDirectFloatRegisters(context,writer.bindings,eor::aot::Stage::Pixel,constants);
  context->CommitShaderResources(writer.bindings,RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
  context->DrawIndexed({3,VT_UINT32,DRAW_FLAG_VERIFY_ALL});
  if(!scene.ResolveOriginalDepthIntermediate(8,6,right) ||
     scene.IntermediateColorSRV(8,gpu::OriginalResolvedView::DepthRR11) ||
     !scene.ResolveScene())throw std::runtime_error("Float24 scene Resolve failed");
  const auto right_depth=eor::xdk::DecodeDepth20e4(eor::xdk::EncodeDepth20e4(guest_draw_depth,eor::xdk::Depth20e4Rounding::NearestEven));
  auto* view=scene.IntermediateColorSRV(8,gpu::OriginalResolvedView::DepthFloatRR11);
  if(!view || view->GetTexture()->GetDesc().Format!=TEX_FORMAT_R32_FLOAT)
    throw std::runtime_error("Float24 Resolve has no decoded sampled image");
  const auto pixels=ReadPixels(device,context,view->GetTexture());
  if(pixels.size()!=size_t(w)*h*4u)
    throw std::runtime_error("Float24 scene invalid depth readback size");
  for(uint32_t y=0;y<h;++y)for(uint32_t x=0;x<w;++x) {
    uint32_t value=0;std::memcpy(&value,pixels.data()+4u*(y*w+x),4u);
    if(value!=std::bit_cast<uint32_t>(x<w/2?left_depth:right_depth))
      throw std::runtime_error("Float24 scene Clear/Draw/Resolve decoded depth mismatch");
  }
  auto* resolved_color=scene.ResolvedColorSRV();
  if(!resolved_color)throw std::runtime_error("Float24 scene color readback unavailable");
  const auto rgba=ReadPixels(device,context,resolved_color->GetTexture());
  const auto stencil=ReadPackedStencil(device,context,scene.IntermediatePackedDepthTexture(8));
  if(rgba.size()!=size_t(w)*h*4u || stencil.size()!=rgba.size() || pixels.size()!=rgba.size())
    throw std::runtime_error("Float24 scene invalid readback size");
  for(uint32_t y=0;y<h;++y)for(uint32_t x=0;x<w;++x) {
    const auto i=4u*(y*w+x);
    const std::array<std::byte,4> expected_color{std::byte{0},
        x<w/2?std::byte{0}:std::byte{255},x<w/2?std::byte{255}:std::byte{0},std::byte{255}};
    const std::array<std::byte,4> expected_stencil{x<w/2?std::byte{0x39}:std::byte{0x5a},std::byte{0},std::byte{0},std::byte{255}};
    if(!std::equal(expected_color.begin(),expected_color.end(),rgba.begin()+i) ||
       !std::equal(expected_stencil.begin(),expected_stencil.end(),stencil.begin()+i))
      throw std::runtime_error("Float24 scene Clear/Draw/Resolve color or stencil mismatch");
  }
  std::cout<<"D24FS8 native scene Clear Draw Resolve color depth stencil readback passed\n";
}

static void VerifyNativeSampleRelayout(IRenderDevice* device,IDeviceContext* context,bool float24=false,
    uint32_t w=16u,uint32_t h=16u) {
  namespace gpu=eor::gpu;
  // A device can support D24S8 at 1x but require D32S8 at 4x. The
  // shader transfer must use the actual SOURCE aspect and independently
  // selected destination PSO, not require identical VkFormats.
  static_assert(gpu::SupportsPhysicalDepthStencilRelayout(
      TEX_FORMAT_D24_UNORM_S8_UINT,TEX_FORMAT_D32_FLOAT_S8X24_UINT));
  static_assert(gpu::SupportsPhysicalDepthStencilRelayout(
      TEX_FORMAT_D32_FLOAT_S8X24_UINT,TEX_FORMAT_D24_UNORM_S8_UINT));
  static_assert(!gpu::SupportsPhysicalDepthStencilRelayout(
      TEX_FORMAT_D24_UNORM_S8_UINT,TEX_FORMAT_D32_FLOAT));
  static_assert(!gpu::SupportsPhysicalDepthStencilRelayout(
      TEX_FORMAT_RGBA8_UNORM,TEX_FORMAT_D24_UNORM_S8_UINT));
  static_assert(gpu::GetPhysicalDepthStencilAspectViews(TEX_FORMAT_D24_UNORM_S8_UINT).depth==
      TEX_FORMAT_R24_UNORM_X8_TYPELESS);
  static_assert(gpu::GetPhysicalDepthStencilAspectViews(TEX_FORMAT_D24_UNORM_S8_UINT).stencil==
      TEX_FORMAT_X24_TYPELESS_G8_UINT);
  static_assert(gpu::GetPhysicalDepthStencilAspectViews(TEX_FORMAT_D32_FLOAT_S8X24_UINT).depth==
      TEX_FORMAT_R32_FLOAT_X8X24_TYPELESS);
  static_assert(gpu::GetPhysicalDepthStencilAspectViews(TEX_FORMAT_D32_FLOAT_S8X24_UINT).stencil==
      TEX_FORMAT_X32_TYPELESS_G8X24_UINT);
  constexpr uint32_t sw=16,sh=16;
  const eor::native::Size size{w,h},original{sw,sh};
  const eor::native::FrameGeometry frame{size,size,{0,0,w,h},1,w!=h,true,original};
  gpu::VerifiedSceneFormat format{gpu::NativeColorFormat::Rgba8,gpu::NativeDepthFormat::D24S8,
      true,true,{1,6,10,12,true,true,false}};
  auto& g=format.original_graph;
  g.colors={4,5,6};g.depths={8,9,10};g.resolves={16};g.depth_resolves={{16,10}};
  g.first_color=4;g.first_depth=8;g.final_color=6;g.front_buffer=12;
  g.color_sample_relayouts={{5,4},{6,5}};
  g.depth_sample_relayouts={{9,8},{10,9}};
  g.stencil_sample_relayouts={9,10};
  if(float24)g.float24_depth_owners={8,9,10};
  for(const auto id:{4u,6u,8u,10u,12u,16u}) {
    g.extents[id]={sw,sh};g.sample_counts[id]=1;
  }
  for(const auto id:{5u,9u}) {
    g.extents[id]={sw/2u,sh/2u};g.sample_counts[id]=4;
  }
  for(const auto id:{4u,5u,6u,12u})g.color_formats[id]=gpu::NativeColorFormat::Rgba8;
  gpu::DiligentSceneTargets scene(device,context);
  if(!scene.Prepare(frame,format) || !scene.BeginScene())
    throw std::runtime_error("Native sample relayout mixed-target allocation failed");
  eor::xdk::OriginalXdkClearF clear{};
  clear.flags=0x31;clear.has_color=true;clear.has_rect=true;
  std::vector<std::byte> expected,expected_stencil;
  std::vector<uint32_t> expected_float24;
  const auto colors=[](uint32_t value) {
    return std::array<uint32_t,4>{(value*7u)&255u,255u-((value*3u)&255u),(value*5u)&255u,255u};
  };
  for(uint32_t y=0;y<sh;++y)for(uint32_t x=0;x<sw;++x) {
    const auto value=x+y*sw;
    const auto bytes=colors(value);
    for(size_t j=0;j<bytes.size();++j)clear.color[j]=float(bytes[j])/255.f;
    clear.rect={int32_t(x),int32_t(y),int32_t(x+1u),int32_t(y+1u)};
    clear.depth=float(value)/255.f;
    clear.stencil=static_cast<uint8_t>((value*37u)&255u);
    if(!scene.ClearVerifiedOriginalXdk(clear,original))
      throw std::runtime_error("Native sample relayout distinct source pixel setup failed");
  }
  // Independent center-coordinate oracle for the actual physical pixels.
  // The last column/row must survive the 1x -> 4x -> 1x transition.
  for(uint32_t y=0;y<h;++y)for(uint32_t x=0;x<w;++x) {
    const uint32_t sx=uint32_t((2ull*x+1u)*sw/(2ull*w));
    const uint32_t sy=uint32_t((2ull*y+1u)*sh/(2ull*h));
    const auto value=sx+sy*sw;
    for(auto v:colors(value))expected.push_back(std::byte(v));
    const float depth=float(value)/255.f;
    if(float24)expected_float24.push_back(std::bit_cast<uint32_t>(eor::xdk::DecodeDepth20e4(
        eor::xdk::EncodeDepth20e4(depth,eor::xdk::Depth20e4Rounding::NearestEven))));
    expected_stencil.insert(expected_stencil.end(),{std::byte((value*37u)&255u),std::byte{0},std::byte{0},std::byte{255}});
  }
  if(!scene.SetOriginalColorTarget(0) || !scene.SetOriginalColorTarget(5) ||
     !scene.SetOriginalDepthTarget(0) || !scene.SetOriginalDepthTarget(9) ||
     !scene.SetOriginalColorTarget(0) || !scene.SetOriginalColorTarget(6) ||
     !scene.SetOriginalDepthTarget(0) || !scene.SetOriginalDepthTarget(10) ||
     !scene.ResolveOriginalDepthIntermediate(16,10) ||
     !scene.ResolveScene() || !scene.ResolvedColorSRV() ||
     ReadPixels(device,context,scene.ResolvedColorSRV()->GetTexture())!=expected)
    throw std::runtime_error("Native sample relayout distinct pixel roundtrip mismatch");
  if(float24) {
    auto* view=scene.IntermediateColorSRV(16,gpu::OriginalResolvedView::DepthFloatRR11);
    if(!view || view->GetTexture()->GetDesc().Format!=TEX_FORMAT_R32_FLOAT)
      throw std::runtime_error("Float24 relayout decoded image missing");
    const auto pixels=ReadPixels(device,context,view->GetTexture());
    if(pixels.size()!=expected_float24.size()*sizeof(uint32_t) ||
       std::memcmp(pixels.data(),expected_float24.data(),pixels.size())!=0)
      throw std::runtime_error("Float24 sample relayout depth roundtrip mismatch");
  }
  // Read the transferred stencil plane using an independent uint shader
  // on the real resolved depth/stencil image; compare every output byte.
  auto* image=scene.IntermediatePackedDepthTexture(16);
  if(!image)throw std::runtime_error("Stencil readback depth snapshot missing");
  if(ReadPackedStencil(device,context,image)!=expected_stencil)
    throw std::runtime_error("Native stencil relayout byte roundtrip mismatch");
  std::cout<<w<<"x"<<h<<": ";
  if(float24)std::cout<<"D24FS8 1x-4x-1x depth and stencil sample relayout readback passed\n";
  else std::cout<<"Native sample relayout distinct color and stencil pixels matched; depth transfers executed\n";
}
// Exercise the actual native uniform handoff in both grid directions.
// Keep the prior distinct-pixel shader transfer regression unchanged.
static void VerifyNativeUniformColorRelayout(IRenderDevice* device,IDeviceContext* context) {
  namespace gpu=eor::gpu;
  constexpr uint32_t w=16,h=16;
  const eor::native::Size size{w,h};
  const eor::native::FrameGeometry frame{size,size,{0,0,w,h},1,false,true,size};
  constexpr gpu::NativeUniformClearColor rgba{17.f/255.f,73.f/255.f,199.f/255.f,231.f/255.f};
  const std::array<std::byte,4> pixel{std::byte{17},std::byte{73},std::byte{199},std::byte{231}};
  for(bool reverse:{false,true}) {
    gpu::VerifiedSceneFormat format{gpu::NativeColorFormat::Rgba8,gpu::NativeDepthFormat::None,
        true,true,{1,6,0,12,true,true,false}};
    auto& graph=format.original_graph;
    graph.colors={4u,5u,6u};graph.first_color=4u;graph.final_color=6u;graph.front_buffer=12u;
    graph.color_sample_relayouts={{5u,4u},{6u,5u}};
    graph.uniform_color_relayouts.emplace(reverse?6u:5u,rgba);
    for(const auto id:{4u,6u,12u}) {
      graph.extents[id]={w,h};graph.sample_counts[id]=1u;
    }
    graph.extents[5u]={w/2u,h/2u};graph.sample_counts[5u]=4u;
    for(const auto id:{4u,5u,6u,12u})graph.color_formats[id]=gpu::NativeColorFormat::Rgba8;
    if(!gpu::OriginalTargetGraphFitsBudget(graph,frame))
      throw std::runtime_error("Native uniform color handoff storage rejected");
    auto invalid=graph;
    invalid.uniform_color_relayouts.emplace(4u,rgba);
    if(gpu::OriginalTargetGraphFitsBudget(invalid,frame))
      throw std::runtime_error("Native uniform color handoff without a transfer admitted");
    invalid=graph;
    invalid.uniform_color_relayouts.begin()->second[0]=2.f;
    if(gpu::OriginalTargetGraphFitsBudget(invalid,frame))
      throw std::runtime_error("Invalid uniform UNORM color admitted");
    gpu::DiligentSceneTargets scene(device,context);
    eor::xdk::OriginalXdkClearF clear{};
    clear.flags=1u;clear.has_color=true;clear.color=rgba;
    if(!scene.Prepare(frame,format) || !scene.BeginScene() ||
       !scene.ClearVerifiedOriginalXdk(clear,size) ||
       !scene.SetOriginalColorTarget(0u) || !scene.SetOriginalColorTarget(5u) ||
       !scene.SetOriginalColorTarget(0u) || !scene.SetOriginalColorTarget(6u) ||
       !scene.ResolveScene() || !scene.ResolvedColorSRV())
      throw std::runtime_error("Native uniform color relayout execution failed");
    const auto pixels=ReadPixels(device,context,scene.ResolvedColorSRV()->GetTexture());
    if(pixels.size()!=size_t(w)*h*pixel.size())
      throw std::runtime_error("Native uniform color relayout extent mismatch");
    for(size_t offset=0;offset<pixels.size();offset+=pixel.size())
      if(!std::equal(pixel.begin(),pixel.end(),pixels.begin()+offset))
        throw std::runtime_error("Native uniform color relayout RGBA mismatch");
  }
  std::cout<<"Native uniform RGBA8 1x/4x clear handoffs matched every readback pixel\n";
}
// Original uniform-color FillRect shader, with nonconstant raster depth.
// The sample relayout exposes every 4x depth value as a separate 1x texel.
static void VerifyOriginalImplicitFloat24MSAA(IRenderDevice* device,IDeviceContext* context,
    eor::gpu::DiligentAotShaderModules& modules,const eor::aot::ShaderBank& bank,
    const eor::aot::EffectCatalog& effects) {
  namespace gpu=eor::gpu;
  constexpr uint32_t w=8,h=8;
  const eor::native::Size size{w,h},small{w/2,h/2};
  const eor::native::FrameGeometry frame{size,size,{0,0,w,h},1,false,true,size};
  gpu::VerifiedSceneFormat format{gpu::NativeColorFormat::Rgba8,gpu::NativeDepthFormat::D24S8,
      true,true,{1,5,7,12,true,true,false}};
  auto& g=format.original_graph;
  g.colors={4,5};g.depths={6,7};g.resolves={8};g.depth_resolves={{8,7}};
  g.float24_depth_owners={6,7};g.first_color=4;g.first_depth=6;g.final_color=5;g.front_buffer=12;
  g.color_sample_relayouts={{5,4}};g.depth_sample_relayouts={{7,6}};g.stencil_sample_relayouts={7};
  for(auto id:{5u,7u,8u,12u}) {g.extents[id]={w,h};g.sample_counts[id]=1;}
  for(auto id:{4u,6u}) {g.extents[id]={w/2,h/2};g.sample_counts[id]=4;}
  for(auto id:{4u,5u,12u})g.color_formats[id]=gpu::NativeColorFormat::Rgba8;
  gpu::DiligentSceneTargets scene(device,context);
  eor::xdk::OriginalXdkClearF clear{};clear.flags=0x31;clear.has_color=true;
  clear.color={0,0,1,1};clear.depth=1.f;clear.stencil=0x39;
  if(!scene.Prepare(frame,format) || !scene.BeginScene() || !scene.ClearVerifiedOriginalXdk(clear,small))
    throw std::runtime_error("Implicit float24 MSAA fixture target setup failed");
  auto pass=FillRectPass();
  pass.original_depth20e4_mode=gpu::Depth20e4Mode::NearestEvenMSAA;
  pass.original_unit_depth_viewport_verified=true;
  auto& state=pass.exact_render_state;
  state.DSVFormat=TEX_FORMAT_D32_FLOAT_S8X24_UINT;state.SmplDesc.Count=4;
  auto& ds=state.DepthStencilDesc;
  ds.DepthEnable=True;ds.DepthWriteEnable=True;ds.DepthFunc=COMPARISON_FUNC_LESS;
  auto writer=gpu::CreateOriginalVulkanPipeline(device,modules,bank,effects,pass);
  auto shared=BufferOf(device,BIND_UNIFORM_BUFFER,std::array<uint32_t,8>{});
  for(auto stage:{SHADER_TYPE_VERTEX,SHADER_TYPE_PIXEL}) {
    auto* var=writer.bindings->GetVariableByName(stage,"HulkSharedConstants");
    if(!var)throw std::runtime_error("Implicit float24 MSAA changed original ABI");
    var->Set(shared);
  }
  const std::array<float,12> triangle{-1,-1,.125f,1,6,-2,1.25f,2,-4,12,.5f,4};
  auto vb=BufferOf(device,BIND_VERTEX_BUFFER,triangle);
  auto ib=BufferOf(device,BIND_INDEX_BUFFER,std::array<uint32_t,3>{0,1,2});
  IBuffer* stream=vb.RawPtr();Uint64 offset=0;
  const Viewport vp{0,0,float(w/2),float(h/2),0,1};const Rect sc{0,0,int(w/2),int(h/2)};
  context->SetPipelineState(writer.pipeline);
  context->SetViewports(1,&vp,w/2,h/2);context->SetScissorRects(1,&sc,w/2,h/2);
  context->SetVertexBuffers(0,1,&stream,&offset,RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
  context->SetIndexBuffer(ib,0,RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
  std::array<float,1024> constants{};constants[21*4+1]=1;constants[21*4+3]=1;
  modules.BindDirectFloatRegisters(context,writer.bindings,eor::aot::Stage::Pixel,constants);
  context->CommitShaderResources(writer.bindings,RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
  context->DrawIndexed({3,VT_UINT32,DRAW_FLAG_VERIFY_ALL});
  if(!scene.SetOriginalColorTarget(0) || !scene.SetOriginalColorTarget(5) ||
     !scene.SetOriginalDepthTarget(0) || !scene.SetOriginalDepthTarget(7) ||
     !scene.ResolveOriginalDepthIntermediate(8,7) || !scene.ResolveScene())
    throw std::runtime_error("Implicit float24 MSAA sample relayout or Resolve failed");
  auto* view=scene.IntermediateColorSRV(8,gpu::OriginalResolvedView::DepthFloatRR11);
  if(!view)throw std::runtime_error("Implicit float24 MSAA decoded depth missing");
  const auto pixels=ReadPixels(device,context,view->GetTexture());
  if(pixels.size()!=w*h*4u)throw std::runtime_error("Implicit float24 MSAA readback size mismatch");
  constexpr std::array<float,4> sample_x{.375f,.875f,.125f,.625f};
  for(uint32_t y=0;y<h;++y)for(uint32_t x=0;x<w;++x) {
    uint32_t value=0;std::memcpy(&value,pixels.data()+4u*(y*w+x),4u);
    const float guest=.125f+(float(x/2u)+sample_x[(x&1u)|((y&1u)<<1u)])*.0625f;
    const auto expected=eor::xdk::DecodeDepth20e4(eor::xdk::EncodeDepth20e4(guest,eor::xdk::Depth20e4Rounding::NearestEven));
    if(value!=std::bit_cast<uint32_t>(expected))throw std::runtime_error("Implicit float24 MSAA distinct depth mismatch");
  }
  const auto stencil=ReadPackedStencil(device,context,scene.IntermediatePackedDepthTexture(8));
  if(stencil.size()!=w*h*4u)throw std::runtime_error("Implicit float24 MSAA stencil size mismatch");
  for(size_t i=0;i<stencil.size();i+=4u)if(stencil[i]!=std::byte{0x39})
    throw std::runtime_error("Implicit float24 MSAA stencil changed");
  std::cout<<"D24FS8 original implicit 4x sample depth readback passed\n";
}

static void VerifyResolvedSampling(IRenderDevice* device,IDeviceContext* context,
    const std::function<void(ITextureView*,const std::array<std::byte,4>&,
                             const std::array<std::byte,4>&)>& sample) {
  namespace gpu=eor::gpu;
  constexpr Uint32 w=8,h=4;
  const eor::native::Size size{w,h};
  const eor::native::FrameGeometry frame{size,size,{0,0,w,h},1,false,true,size};
  gpu::VerifiedSceneFormat fmt{gpu::NativeColorFormat::Rgba8,gpu::NativeDepthFormat::D24S8,
      true,true,{1,4,8,12,true,true,false}};
  auto& graph=fmt.original_graph;
  graph.colors={4};graph.depths={8,9};graph.resolves={16,20,24};graph.depth_resolves={{16,8},{24,8}};
  graph.color_resolve_sources={{20,{4}}};
  graph.additional_depth_resolve_sources.emplace(16,9);
  graph.first_color=graph.final_color=4;graph.first_depth=8;graph.front_buffer=12;
  for(const auto id:{4u,8u,9u,16u,20u,24u}){graph.extents[id]={w,h};graph.sample_counts[id]=1;}
  graph.extents[24]={w/2,h};
  graph.color_formats={{4,gpu::NativeColorFormat::Rgba8},{20,gpu::NativeColorFormat::Rgba8}};
  gpu::DiligentSceneTargets scene(device,context);
  eor::xdk::OriginalXdkClearF clear{};
  clear.flags=0x31;clear.has_color=true;clear.color={1,0,0,1};clear.depth=0;clear.stencil=13;
  if(!scene.Prepare(frame,fmt) || !scene.BeginScene() ||
     scene.IntermediateColorSRV(16,gpu::OriginalResolvedView::DepthRR11) ||
     !scene.ClearVerifiedOriginalXdk(clear,size))
    throw std::runtime_error("Original color/depth Resolve source setup failed");
  clear.has_rect=true;clear.rect={4,0,8,4};clear.depth=1;clear.color={0,1,0,1};
  if(!scene.ClearVerifiedOriginalXdk(clear,size))
    throw std::runtime_error("Original depth/color second region setup failed");
  // Two actual non-overlapping Vulkan depth copies. The first must not
  // publish a partially initialized atlas as a readable texture.
  const eor::xdk::OriginalResolveRegion left{{0,0,4,4},{0,0}};
  const eor::xdk::OriginalResolveRegion right{{4,0,8,4},{4,0}};
  if(!scene.ResolveOriginalDepthIntermediate(16,8,left) ||
     scene.IntermediateColorSRV(16,gpu::OriginalResolvedView::DepthRR11) ||
     !scene.ResolveOriginalDepthIntermediate(24,8,eor::xdk::OriginalResolveRegion{{4,0,8,4},{0,0}}) ||
     !scene.ResolveOriginalIntermediate(20))
    throw std::runtime_error("Original regional depth or color snapshot copy failed");
  // A distinct DSV supplies the second tile, as observed in #287.
  // Its left half is intentionally different from the first DSV.
  // #301 command 335 initializes depth alone. The sampled DepthRR11
  // image must return the same depth values without relying on stencil.
  auto other=clear;other.has_rect=false;other.flags=0x10;other.has_color=false;other.depth=1;
  if(!scene.SetOriginalDepthTarget(9) ||
     !scene.ClearVerifiedOriginalXdk(other,size) ||
     scene.ResolveOriginalDepthIntermediate(24,9,right) ||
     !scene.ResolveOriginalDepthIntermediate(16,9,right) ||
     !scene.SetOriginalDepthTarget(8))
    throw std::runtime_error("Original multi-source shadow atlas copy failed");
  clear.has_rect=false;clear.depth=.5f;clear.color={0,0,1,1};
  if(!scene.ClearVerifiedOriginalXdk(clear,size) || !scene.ResolveScene() ||
     scene.IntermediateColorSRV(16) || scene.IntermediateColorSRV(20,gpu::OriginalResolvedView::DepthRR11))
    throw std::runtime_error("Invalid Resolve view or overwritten snapshot");
  const auto z=std::byte{0},one=std::byte{255};
  sample(scene.IntermediateColorSRV(16,gpu::OriginalResolvedView::DepthRR11),{one,z,z,one},{one,one,one,one});
  sample(scene.IntermediateColorSRV(20,gpu::OriginalResolvedView::BlueFirst),{one,z,z,one},{z,one,z,one});
  sample(scene.IntermediateColorSRV(20),{z,z,one,one},{z,one,z,one});
  sample(scene.IntermediateColorSRV(24,gpu::OriginalResolvedView::DepthRR11),
      {one,one,one,one},{one,one,one,one});

  // #306: three real 1024-square copies in a 2048-square depth atlas.
  // The untouched lower-right region is defined to the far depth before
  // the copies. Sample the entire atlas: both left tiles must retain
  // their actual zero depth; both right tiles must return far depth.
  gpu::VerifiedSceneFormat padded_format{gpu::NativeColorFormat::Rgba8,
      gpu::NativeDepthFormat::D24S8,true,true,{1,4,8,12,true,true,false}};
  auto& padded_graph=padded_format.original_graph;
  padded_graph.colors={4};padded_graph.depths={8,9,10};padded_graph.resolves={16};
  padded_graph.depth_resolves={{16,8}};
  padded_graph.additional_depth_resolve_sources={{16,9},{16,10}};
  padded_graph.three_cascade_atlas_padding.insert(16);
  padded_graph.first_color=0;padded_graph.first_depth=8;
  padded_graph.final_color=4;padded_graph.front_buffer=12;
  padded_graph.extents[4]={w,h};padded_graph.sample_counts[4]=1;
  padded_graph.color_formats[4]=gpu::NativeColorFormat::Rgba8;
  for(const auto owner:{8u,9u,10u}) {
    padded_graph.extents[owner]={1024,1024};padded_graph.sample_counts[owner]=1;
  }
  padded_graph.extents[16]={2048,2048};padded_graph.sample_counts[16]=1;
  if(!scene.Prepare(frame,padded_format) || !scene.BeginScene())
    throw std::runtime_error("Three-cascade depth atlas allocation failed");
  for(uint32_t tile=0;tile<3u;++tile) {
    eor::xdk::OriginalXdkClearF tile_clear{};
    tile_clear.flags=0x10u;tile_clear.depth=tile==1u?1.0f:0.0f;
    const eor::xdk::OriginalResolveRegion tile_region{{0,0,1024,1024},
        {int32_t((tile%2u)*1024u),int32_t((tile/2u)*1024u)}};
    if(!scene.SetOriginalDepthTarget(8u+tile) ||
       !scene.ClearVerifiedOriginalXdk(tile_clear,{1024,1024}) ||
       !scene.ResolveOriginalDepthIntermediate(16,8u+tile,tile_region) ||
       bool(scene.IntermediateColorSRV(16,gpu::OriginalResolvedView::DepthRR11))!=(tile==2u))
      throw std::runtime_error("Three-cascade depth copy or readiness failed");
  }
  eor::xdk::OriginalXdkClearF finish_color{};
  finish_color.flags=1u;finish_color.has_color=true;finish_color.color={0,0,0,1};
  if(!scene.SetOriginalDepthTarget(0) || !scene.SetOriginalColorTarget(4) ||
     !scene.ClearVerifiedOriginalXdk(finish_color,size) || !scene.ResolveScene())
    throw std::runtime_error("Three-cascade atlas final target failed");
  sample(scene.IntermediateColorSRV(16,gpu::OriginalResolvedView::DepthRR11),
      {one,z,z,one},{one,one,one,one});
  std::cout<<"Three-cascade atlas actual tiles and initialized padding matched all sampled pixels\n";

  // The real #312 transition: change the sample layout without replacing
  // any original color or depth data. Read back both aspects after the
  // inverse transfer. This exercises actual driver PSOs, not a CPU mock.
  gpu::VerifiedSceneFormat relayout_format{gpu::NativeColorFormat::Rgba8,
      gpu::NativeDepthFormat::D24S8,true,true,{1,6,10,12,true,true,false}};
  auto& rg=relayout_format.original_graph;
  rg.colors={4,5,6};rg.depths={8,9,10};rg.resolves={16,20};
  rg.first_color=4;rg.first_depth=8;rg.final_color=6;rg.front_buffer=12;
  rg.color_sample_relayouts={{5,4},{6,5}};
  rg.depth_sample_relayouts={{9,8},{10,9}};
  rg.depth_resolves={{16,10}};
  rg.color_resolve_sources={{20,{6}}};
  for(const auto id:{4u,6u,8u,10u,12u,16u,20u}) {
    rg.extents[id]={w,h};rg.sample_counts[id]=1;
  }
  for(const auto id:{5u,9u}) {
    rg.extents[id]={w/2u,h/2u};rg.sample_counts[id]=4;
  }
  for(const auto id:{4u,5u,6u,12u,20u})rg.color_formats[id]=gpu::NativeColorFormat::Rgba8;
  eor::xdk::OriginalXdkClearF relayout_clear{};
  relayout_clear.flags=0x31;relayout_clear.has_color=true;
  relayout_clear.color={1,0,0,1};relayout_clear.depth=0.f;
  if(!scene.Prepare(frame,relayout_format) || !scene.BeginScene() ||
     !scene.ClearVerifiedOriginalXdk(relayout_clear,size))
    throw std::runtime_error("Native sample relayout source setup failed");
  relayout_clear.has_rect=true;relayout_clear.rect={4,0,8,4};
  relayout_clear.color={0,1,0,1};relayout_clear.depth=1.f;
  if(!scene.ClearVerifiedOriginalXdk(relayout_clear,size) ||
     !scene.SetOriginalColorTarget(0) || !scene.SetOriginalColorTarget(5) ||
     !scene.SetOriginalDepthTarget(0) || !scene.SetOriginalDepthTarget(9) ||
     !scene.SetOriginalColorTarget(0) || !scene.SetOriginalColorTarget(6) ||
     !scene.SetOriginalDepthTarget(0) || !scene.SetOriginalDepthTarget(10) ||
     !scene.ResolveOriginalDepthIntermediate(16,10) ||
     !scene.ResolveOriginalIntermediate(20) || !scene.ResolveScene())
    throw std::runtime_error("Native sample relayout GPU roundtrip failed");
  sample(scene.IntermediateColorSRV(20),{one,z,z,one},{z,one,z,one});
  sample(scene.IntermediateColorSRV(16,gpu::OriginalResolvedView::DepthRR11),
      {one,z,z,one},{one,one,one,one});
  std::cout<<"Native 1x/4x/1x color and depth sample roundtrip matched pixels\n";
}

// This fixture exercises the original font shaders on a controlled quad.
// Game-generated glyph positions, UI events and presentation are separate.
static void VerifyFontDraw(IRenderDevice* device, IDeviceContext* context,
                           const eor::textures::OriginalXboxTextureAssets& assets,
                           eor::gpu::DiligentOriginalTextureResidency& residency,
                           const char* bank_path,const char* effects_path,const char* captured_path,
                           const char* fetch_path,char** replay_inputs) {
  eor::aot::EffectCatalog effects;
  effects.Load(effects_path);
  eor::aot::ShaderBank bank;
  bank.Load(bank_path);
  const auto& vs=eor::ui::kOriginalFontMainVsSha;
  const auto& ps=eor::ui::kOriginalFontMainPsSha;
  if (!effects.HasPair(eor::ui::kOriginalFontMainEffectHash,
                       eor::ui::kOriginalFontMainPassIndex,vs,ps))
    throw std::runtime_error("USA Font_Main source pair missing");
  eor::gpu::DiligentAotShaderModules shaders(device);
  if(!captured_path && bank.HasFullArchiveCoverage())VerifyFillRectRegisters(device,context,shaders,bank,effects);
  eor::gpu::VerifiedOriginalGraphicsPass pass;
  pass.original_effect_hash=eor::ui::kOriginalFontMainEffectHash;
  pass.original_pass_index=eor::ui::kOriginalFontMainPassIndex;
  pass.original_vertex_shader_sha256=vs;
  pass.original_pixel_shader_sha256=ps;
  // This test supplies its own framebuffer and fixed render state. The
  // shader pair, glyph bytes and atlas come from the USA assets.
  pass.material_pass_verified=pass.original_render_state_verified=true;
  pass.original_host_vertex_layout_verified=pass.original_dynamic_font_vertex_layout_verified=true;
  auto& state=pass.exact_render_state;
  state.NumRenderTargets=1;
  state.RTVFormats[0]=TEX_FORMAT_BGRA8_UNORM;
  state.DSVFormat=TEX_FORMAT_D32_FLOAT;
  state.DepthStencilDesc.DepthEnable=False;
  state.PrimitiveTopology=PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
  state.RasterizerDesc.CullMode=CULL_MODE_NONE;
  pass.exact_host_input_layout={{0,0,3,VT_FLOAT32,False},{4,1,2,VT_FLOAT32,False},
                                {8,2,4,VT_FLOAT32,False}};
  auto pso=eor::gpu::CreateOriginalVulkanPipeline(device,shaders,bank,effects,pass);
  auto& pipeline=pso.pipeline;
  auto& binding=pso.bindings;

  auto atlas=residency.Acquire(0xdad1dd22,eor::gpu::OriginalTextureColorSpace::Linear,
                              eor::gpu::OriginalTextureViewKind::Native2D);
  auto desc=atlas->host_texture->GetDesc();
  const auto atlas_width=desc.Width, atlas_height=desc.Height;
  if(captured_path) {
    // Replay normalized game positions on the original USA 720p framebuffer.
    const Uint32 scale=fetch_path ? 2u : 1u; // At 2x, sampling between atlas texels is observable.
    desc.Width=1280*scale;
    desc.Height=720*scale;
  }
  desc.Name="Font raster output";
  desc.BindFlags=BIND_RENDER_TARGET;
  RefCntAutoPtr<ITexture> target;
  device->CreateTexture(desc,nullptr,&target);
  if (!target) throw std::runtime_error("Font target missing");
  SamplerDesc sampling{};
  sampling.MinFilter=sampling.MagFilter=sampling.MipFilter=FILTER_TYPE_POINT;
  sampling.AddressU=sampling.AddressV=sampling.AddressW=TEXTURE_ADDRESS_CLAMP;
  RefCntAutoPtr<ISampler> sampler;
  device->CreateSampler(sampling,&sampler);
  if (!sampler) throw std::runtime_error("Font sampler missing");
  std::array<uint32_t,8> shared_values{}; // Identity UVs, zero half-pixel offset, alpha test off.
  auto shared=BufferOf(device,BIND_UNIFORM_BUFFER,shared_values);
  auto set=[&](SHADER_TYPE stage,const char* name,IDeviceObject* value) {
    auto* var=binding->GetVariableByName(stage,name);
    if (!var) throw std::runtime_error(std::string("Missing font shader variable ")+name);
    var->Set(value);
  };
  set(SHADER_TYPE_PIXEL,"HulkTexture2D_s0",atlas->SRV());
  set(SHADER_TYPE_PIXEL,"HulkSampler_s0",sampler);
  set(SHADER_TYPE_PIXEL,"HulkSharedConstants",shared);
  set(SHADER_TYPE_VERTEX,"HulkSharedConstants",shared);
  std::vector<std::array<float,10>> vertices={
      {0,0,0,1,1,1,1,1,0,0},{1,0,0,1,1,1,1,1,1,0},
      {0,1,0,1,1,1,1,1,0,1},{1,1,0,1,1,1,1,1,1,1}};
  std::vector<uint32_t> indices={0,1,2,2,1,3};
  std::vector<std::byte> raw;
  if(captured_path) {
    std::ifstream f(captured_path,std::ios::binary|std::ios::ate);
    const auto size=f.tellg();
    if(size<=0 || size>65535*24) throw std::runtime_error("Invalid source glyph payload size");
    raw.resize(static_cast<size_t>(size));
    f.seekg(0);
    if(!f.read(reinterpret_cast<char*>(raw.data()),size)) throw std::runtime_error("Unreadable glyph payload");
    const auto batch=eor::ui::DecodeUsaInlineGlyphPayload(raw);
    indices=batch.triangle_indices;
    vertices.clear();
    for(size_t i=0;i<batch.positions.size();++i) {
      const auto& pos=batch.positions[i];const auto& uv=batch.texcoords[i];const auto& col=batch.colors[i];
      vertices.push_back({pos[0],pos[1],pos[2],1.f,col[0],col[1],col[2],col[3],uv[0],uv[1]});
    }
  }
  std::vector<std::array<float,4>> positions,uvs,colors;
  for(const auto& v:vertices) {
    positions.push_back({v[0],v[1],v[2],v[3]});
    uvs.push_back({v[8],v[9],0,0});
    colors.push_back({v[4],v[5],v[6],v[7]});
  }
  auto xyz=BufferOf(device,BIND_VERTEX_BUFFER,positions);
  auto uv=BufferOf(device,BIND_VERTEX_BUFFER,uvs);
  auto rgba=BufferOf(device,BIND_VERTEX_BUFFER,colors);
  auto ib=BufferOf(device,BIND_INDEX_BUFFER,indices);
  auto* rtv=target->GetDefaultView(TEXTURE_VIEW_RENDER_TARGET);
  auto depth_desc=desc;
  depth_desc.Name="Captured glyph test depth";
  depth_desc.BindFlags=BIND_DEPTH_STENCIL;
  depth_desc.Format=state.DSVFormat;
  RefCntAutoPtr<ITexture> depth;
  device->CreateTexture(depth_desc,nullptr,&depth);
  if(!depth) throw std::runtime_error("Font depth attachment unavailable");
  auto render=[&](IShaderResourceBinding* descriptors) {
    context->SetRenderTargets(1,&rtv,depth->GetDefaultView(TEXTURE_VIEW_DEPTH_STENCIL),
                              RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
    Rect clip{0,0,static_cast<Int32>(desc.Width),static_cast<Int32>(desc.Height)};
    context->SetScissorRects(1,&clip,desc.Width,desc.Height);
    const float clear[]={1,0,1,1};
    context->ClearRenderTarget(rtv,clear,RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
    context->SetPipelineState(pipeline);
    Uint64 offsets[3]{};
    IBuffer* streams[]={xyz,uv,rgba};
    context->SetVertexBuffers(0,3,streams,offsets,RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
    context->SetIndexBuffer(ib,0,RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
    context->CommitShaderResources(descriptors,RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
    context->DrawIndexed({static_cast<Uint32>(indices.size()),VT_UINT32,DRAW_FLAG_VERIFY_ALL});
    context->SetRenderTargets(0,nullptr,nullptr,RESOURCE_STATE_TRANSITION_MODE_NONE);
  };
  render(binding);
  auto source=assets.LoadHash(0xdad1dd22);
  const auto& gpu=*source->verified_gpu_mips;
  const auto texels=eor::textures::PrepareExplicitOriginalMips(
      gpu.format,gpu.layouts,source->original_bytes,{});
  if(captured_path) {
    // Independent reference for this capture: axis-aligned glyph quads,
    // point/clamp sampling, vertex color modulation and source order.
    // Compare the entire attachment, including untouched background.
    const auto& mip=texels.mips.front();
    auto reference=mip;
    reference.row_pitch_bytes=desc.Width*4;
    reference.blocks.resize(size_t(reference.row_pitch_bytes)*desc.Height);
    constexpr std::array<std::byte,4> magenta{
        std::byte{255},std::byte{0},std::byte{255},std::byte{255}};
    for(size_t at=0;at<reference.blocks.size();at+=4)
      std::copy(magenta.begin(),magenta.end(),reference.blocks.begin()+at);
    size_t shaded=0,visible=0;
    for(size_t first=0;first<vertices.size();first+=4) {
      const auto& tl=vertices[first];const auto& tr=vertices[first+1];
      const auto& br=vertices[first+2];const auto& bl=vertices[first+3];
      if(tl[0]!=bl[0] || tl[1]!=tr[1] || br[0]!=tr[0] || br[1]!=bl[1] ||
         br[0]<=tl[0] || br[1]<=tl[1] || tl[8]!=bl[8] || tl[9]!=tr[9] ||
         tr[8]!=br[8] || bl[9]!=br[9])
        throw std::runtime_error("Fixture needs screen-aligned textured glyphs");
      for(size_t j=1;j<4;++j)
        if(!std::equal(tl.begin()+4,tl.begin()+8,vertices[first+j].begin()+4))
          throw std::runtime_error("Fixture needs uniform glyph color");
      for(Uint32 y=0;y<desc.Height;++y) for(Uint32 x=0;x<desc.Width;++x) {
        const double fx=((x+0.5)/desc.Width-tl[0])/(br[0]-tl[0]);
        const double fy=((y+0.5)/desc.Height-tl[1])/(br[1]-tl[1]);
        if(fx<0 || fx>=1 || fy<0 || fy>=1)continue;
        auto texel=[](double uv,Uint32 size) {
          return static_cast<Uint32>(std::clamp(std::floor(uv*size),0.,double(size-1)));
        };
        const auto sx=texel(tl[8]+fx*(br[8]-tl[8]),atlas_width);
        const auto sy=texel(tl[9]+fy*(br[9]-tl[9]),atlas_height);
        const size_t src=sy*mip.row_pitch_bytes+sx*4,dst=y*reference.row_pitch_bytes+x*4;
        const unsigned bgra[]={6,5,4,7};
        for(unsigned ch=0;ch<4;++ch) {
          auto value=std::to_integer<uint8_t>(mip.blocks[src+ch])*tl[bgra[ch]];
          reference.blocks[dst+ch]=std::byte(std::lround(value));
        }
        ++shaded;
        if(reference.blocks[dst+3]!=std::byte{0})++visible;
      }
    }
    if(!shaded || !visible || visible==shaded)
      throw std::runtime_error("Glyph capture did not exercise the atlas alpha mask");
    CheckPixels(device,context,target,reference);
    std::cout<<vertices.size()/4<<" captured glyphs, "<<shaded<<" fragments, "
             <<visible<<" with nonzero alpha; full target matched\n";
    if(fetch_path) {
      std::ifstream stream(fetch_path,std::ios::binary|std::ios::ate);
      if(stream.tellg()!=24)throw std::runtime_error("Expected a single original XDK fetch constant");
      std::array<uint32_t,6> words{};
      stream.seekg(0);
      for(auto& word:words)for(unsigned i=0;i<4;++i) {
        char byte;
        if(!stream.get(byte))throw std::runtime_error("Truncated XDK fetch constant");
        word=(word<<8)|static_cast<unsigned char>(byte);
      }
      // Independent oracle for this saved slot 0. Keep the exact CPU point
      // check above and compare the second full render byte-for-byte.
      auto glyph_binding=[&]() {
        RefCntAutoPtr<IShaderResourceBinding> out;
        pipeline->CreateShaderResourceBinding(&out,true);
        if(!out)throw std::runtime_error("Glyph SRB unavailable");
        for(auto stage:{SHADER_TYPE_VERTEX,SHADER_TYPE_PIXEL})
          out->GetVariableByName(stage,"HulkSharedConstants")->Set(shared);
        return out;
      };
      auto captured=glyph_binding();
      // A transient runtime material must not prefill the scalar image
      // variable. The exact live sampler path owns its first assignment.
      eor::gpu::VerifiedEorSampler runtime_slot{1u,0u,
          pass.original_effect_hash,pass.original_pass_index,0xdad1dd22u,0u,
          eor::gpu::OriginalSamplerStage::Pixel,"HulkTexture2D_s0",true,true,true};
      runtime_slot.original_runtime_material=true;
      const std::array<eor::gpu::OriginalDiligentSampler,1> runtime_images{{
          {runtime_slot,atlas,eor::gpu::OriginalTextureViewKind::Native2D}}};
      auto* variable=captured->GetVariableByName(SHADER_TYPE_PIXEL,"HulkTexture2D_s0");
      if(!variable || variable->Get(0))
        throw std::runtime_error("Fresh scalar image variable unexpectedly bound");
      eor::gpu::BindVerifiedOriginalEorTextures(captured,runtime_images,true);
      if(variable->Get(0))
        throw std::runtime_error("Runtime scalar image prebound before live fetch");
      auto legacy=glyph_binding();
      eor::gpu::BindVerifiedOriginalEorTextures(legacy,runtime_images);
      if(legacy->GetVariableByName(SHADER_TYPE_PIXEL,"HulkTexture2D_s0")->Get(0)!=atlas->SRV())
        throw std::runtime_error("Existing eager material binding regressed");
      eor::gpu::BindUsaFontMainAtlas(device,captured,*atlas,words);
      if(!variable->Get(0))
        throw std::runtime_error("Live scalar image binding missing");
      render(captured);
      const auto sampled=ReadPixels(device,context,target);
      auto oracle=glyph_binding();
      SamplerDesc linear{};
      linear.MinFilter=linear.MagFilter=FILTER_TYPE_LINEAR;
      linear.MipFilter=FILTER_TYPE_POINT;
      linear.AddressU=linear.AddressV=TEXTURE_ADDRESS_WRAP;
      linear.AddressW=TEXTURE_ADDRESS_CLAMP;
      linear.MinLOD=linear.MaxLOD=0;
      RefCntAutoPtr<ISampler> expected;
      device->CreateSampler(linear,&expected);
      if(!expected)throw std::runtime_error("Reference sampler unavailable");
      oracle->GetVariableByName(SHADER_TYPE_PIXEL,"HulkTexture2D_s0")->Set(atlas->SRV());
      oracle->GetVariableByName(SHADER_TYPE_PIXEL,"HulkSampler_s0")->Set(expected);
      render(oracle);
      auto observed=ReadPixels(device,context,target);
      if(observed!=sampled)throw std::runtime_error("Captured sampler differs from linear reference");
      if(observed==reference.blocks)throw std::runtime_error("Sampling fixture did not distinguish linear from point");
      if(replay_inputs)
        VerifyStagedGlyphReplay(device,context,shaders,bank,effects,pass,residency,shared,raw,words,
            {desc.Width,desc.Height},observed,replay_inputs[0],replay_inputs[1],replay_inputs[2]);
      // Exercise the world material path's instruction override against the
      // same real descriptor. The actual Font_Main program above inherits it.
      auto overridden=glyph_binding();
      eor::gpu::BindOriginalPixelImage2D(device,overridden,*atlas,0,words,true);
      render(overridden);
      CheckPixels(device,context,target,reference);
      std::cout<<"Instruction point override matched the full point reference\n";
      std::cout<<"Captured XDK linear font sampler matched all "<<desc.Width*desc.Height<<" pixels\n";
    }
    return;
  }
  CheckPixels(device,context,target,texels.mips.front());
  VerifyResolvedSampling(device,context,[&](ITextureView* view,const auto& left,const auto& right) {
    if(!view)throw std::runtime_error("Missing original sampled Resolve image view");
    // Do not let the previously verified font atlas SRB hide a stale
    // Resolve descriptor. Each image gets its own actual shader bindings.
    RefCntAutoPtr<IShaderResourceBinding> sampled;
    pipeline->CreateShaderResourceBinding(&sampled,true);
    if(!sampled)throw std::runtime_error("Resolve sampling SRB unavailable");
    auto bind=[&](SHADER_TYPE stage,const char* name,IDeviceObject* object) {
      auto* var=sampled->GetVariableByName(stage,name);
      if(!var || !object)throw std::runtime_error("Resolve sampling descriptor unavailable");
      var->Set(object);
    };
    bind(SHADER_TYPE_PIXEL,"HulkTexture2D_s0",view);
    bind(SHADER_TYPE_PIXEL,"HulkSampler_s0",sampler);
    bind(SHADER_TYPE_PIXEL,"HulkSharedConstants",shared);
    bind(SHADER_TYPE_VERTEX,"HulkSharedConstants",shared);
    render(sampled);
    const auto pixels=ReadPixels(device,context,target);
    if(pixels.size()!=size_t(desc.Width)*desc.Height*4u || pixels.empty())
      throw std::runtime_error("Incomplete original sampled Resolve readback");
    for(size_t i=0;i<pixels.size();i+=4) {
      const auto& expected=(i/4)%desc.Width<desc.Width/2 ? left : right;
      if(!std::equal(expected.begin(),expected.end(),pixels.begin()+i))
        throw std::runtime_error("Original sampled Resolve view returned incorrect components");
    }
  });
  // Return to the initial source atlas after all three different native
  // Resolve descriptors to catch descriptor lifetime/state regressions.
  render(binding);
  CheckPixels(device,context,target,texels.mips.front());
  std::cout<<"USA font shader DrawIndexed matched 131072 rendered pixels\n";
}

// Actual private original shader bank, not synthetic shader replacements.
// This tests driver PSO admission only; draw semantics and pixel readbacks
// are exercised separately. Never represent PSO creation as a game frame.
static void VerifyFullOriginalShaderBank(IRenderDevice* device,const char* bank_path,const char* effects_path) {
  namespace aot=eor::aot;
  namespace gpu=eor::gpu;
  aot::ShaderBank bank;bank.Load(bank_path);
  aot::EffectCatalog effects;effects.Load(effects_path);
  if(!bank.HasFullArchiveCoverage() || bank.size()!=5194 || effects.PairCount()!=2597)
    throw std::runtime_error("Original USA shader bank coverage incomplete");
  size_t pipelines=0,cube_variants=0,clip_programs=0;
  effects.ForEachPair([&](uint32_t effect,uint32_t index,const aot::Digest& vs,const aot::Digest& ps) {
    const auto* vertex=bank.Find(vs,aot::Stage::Vertex);
    const auto* pixel=bank.Find(ps,aot::Stage::Pixel);
    if(!vertex || !pixel)throw std::runtime_error("Missing original pair");
    const auto interface=gpu::live::InspectScalarInterface(*vertex);
    if(!interface.supported || interface.inputs.empty())
      throw std::runtime_error("Unsupported original VS vertex ABI in test");
    gpu::VerifiedOriginalGraphicsPass pass{};
    pass.original_effect_hash=effect;pass.original_pass_index=index;
    pass.original_vertex_shader_sha256=vs;pass.original_pixel_shader_sha256=ps;
    pass.material_pass_verified=pass.original_render_state_verified=pass.original_host_vertex_layout_verified=true;
    pass.exact_render_state.NumRenderTargets=1;
    pass.exact_render_state.RTVFormats[0]=TEX_FORMAT_RGBA8_UNORM;
    pass.exact_render_state.DSVFormat=TEX_FORMAT_D24_UNORM_S8_UINT;
    pass.exact_render_state.DepthStencilDesc.DepthEnable=False;
    pass.exact_render_state.DepthStencilDesc.DepthWriteEnable=False;
    pass.exact_render_state.RasterizerDesc.CullMode=CULL_MODE_NONE;
    pass.exact_render_state.PrimitiveTopology=PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    for(const auto& input:interface.inputs) {
      LayoutElement e{input.location,static_cast<uint32_t>(pass.exact_host_input_layout.size()),
          input.components,input.uint_bits?VT_UINT32:VT_FLOAT32,False};
      e.RelativeOffset=0;e.Stride=input.components*4u;
      pass.exact_host_input_layout.push_back(e);
    }
    uint16_t cube_mask=0;
    for(const auto& image:aot::InspectSpirvImageResources(pixel->spirv,aot::Stage::Pixel))
      if(const auto slot=aot::DecodeFixedAotImageSlot(image.exact_variable_name);slot && slot->dimension==3u)
        cube_mask|=static_cast<uint16_t>(1u<<slot->slot);
    // Keep memory bounded: destroy this fixture's native PSOs and modules
    // after each pair. The runtime cache remains untouched.
    gpu::DiligentAotShaderModules modules(device);
    auto pipeline=gpu::CreateOriginalVulkanPipeline(device,modules,bank,effects,pass);
    if(!pipeline.pipeline)throw std::runtime_error("Original Vulkan pair rejected");
    ++pipelines;
    // Test every nonempty subset, including a mixture of linear/gamma slots.
    // This fixture requests PWL on all four sampled components of each
    // selected cube slot; production uses the exact per-fetch TextureSign.
    uint64_t all_components_mask=0;
    for(uint32_t slot=0;slot<16u;++slot)
      if(cube_mask&(1u<<slot))
        all_components_mask|=uint64_t{0x0f}<<(slot*4u);
    for(uint16_t mask=cube_mask;mask;mask=static_cast<uint16_t>((mask-1)&cube_mask)) {
      uint64_t component_mask=0;
      for(uint32_t slot=0;slot<16u;++slot)
        if(mask&(1u<<slot))
          component_mask|=uint64_t{0x0f}<<(slot*4u);
      pass.original_xenos_gamma_component_mask=component_mask;
      auto variant=gpu::CreateOriginalVulkanPipeline(device,modules,bank,effects,pass);
      if(!variant.pipeline)throw std::runtime_error("Original cube gamma variant rejected");
      ++cube_variants;
    }
    pass.original_xenos_gamma_component_mask=all_components_mask;
    clip_programs+=aot::ScalarPreservesClipXYW(vertex->spirv)?1:0;
  });
  std::cout<<"Original Vulkan pairs: "<<pipelines<<"; cube gamma variants: "<<cube_variants
           <<"; proven clip-space programs: "<<clip_programs<<"\n";
  if(pipelines!=2597 || cube_variants!=248 || clip_programs!=38)
    throw std::runtime_error("Original shader bank regression coverage mismatch");
}

static void VerifyUsaFrontendMeshes(IRenderDevice* device,const char* index,const char* models) {
  namespace model=eor::model;
  const auto assets=model::OriginalModelAssets::Open(eor::Index::LoadPinnedUsaModelArchive(index),models);
  auto decoded=assets.LoadNativeGeometryName("hulk_front-end_model");
  if(!decoded || decoded->model.original_resource_hash!=0x21e3a96cu ||
     decoded->original_surfaces.size()!=3 || decoded->decoded_meshes.size()!=7)
    throw std::runtime_error("USA frontend mesh group did not decode");
  auto changed=decoded->model.bytes;
  changed.back()^=std::byte{1};
  if(!model::DecodeNativeXboxIndexedMeshes(changed).empty())
    throw std::runtime_error("Unverified model used the audited USA frontend directory");
  changed=decoded->model.bytes;
  changed.pop_back();
  if(!model::DecodeNativeXboxIndexedMeshes(changed).empty())
    throw std::runtime_error("Truncated frontend model fell back to generic geometry scanner");
  changed=decoded->model.bytes;
  changed.push_back(std::byte{0});
  if(!model::DecodeNativeXboxIndexedMeshes(changed).empty())
    throw std::runtime_error("Expanded frontend model fell back to generic geometry scanner");
  eor::gpu::DiligentMeshUploadBackend buffers(device);
  const auto resident=model::UploadOriginalModel(std::move(*decoded),buffers);
  constexpr std::array<uint32_t,7> vertices{1420,668,877,700,335,982,1045};
  constexpr std::array<uint32_t,7> indices{6504,3006,4152,3228,1392,4557,4239};
  const auto meshes=resident.meshes.meshes();
  if(meshes.size()!=vertices.size())throw std::runtime_error("Incomplete USA frontend GPU mesh group");
  for(size_t i=0;i<meshes.size();++i) {
    const auto& mesh=meshes[i];
    if(mesh.vertex_count!=vertices[i] || mesh.index_count!=indices[i] ||
       !buffers.IndexWindowInRange(mesh.index_buffer,0,indices[i],0,vertices[i]) ||
       !buffers.FindBuffer(mesh.position_buffer) || !buffers.FindBuffer(mesh.original_vertex_stream_buffer) ||
       !mesh.original_vertex_ordinal_verified || mesh.decoded_attribute_buffers.size()!=(i==6?8u:6u))
      throw std::runtime_error("USA frontend geometry upload failed");
    const auto usage_index=std::to_integer<uint32_t>(mesh.original_attribute_declarations.back()[2]);
    eor::xdk::RawDraw probe{};
    auto& declaration=probe.vertex_declaration.emplace();
    declaration.streams=1u;
    declaration.elements={{0,0,0x2a23b9u,0},
        {0,static_cast<uint16_t>(mesh.original_vertex_stride-4u),0x2c83a4u,
         (5u<<16u)|(usage_index<<8u)}};
    eor::gpu::live::ScalarInterface shader;
    const auto location=eor::gpu::live::SemanticLocation(5u,usage_index);
    if(!location)throw std::runtime_error("Unhandled frontend ordinal usage index");
    shader.inputs={{0u,4u,false},{*location,4u,false}};
    const auto layout=eor::gpu::live::OriginalScalarMeshLayout(probe,mesh,shader);
    if(layout.size()!=2u || layout[1].BufferSlot!=mesh.decoded_attribute_buffers.size() ||
       layout[1].NumComponents!=1u || layout[1].ValueType!=VT_FLOAT32 || layout[1].Stride!=16u)
      throw std::runtime_error("Original frontend ordinal Vulkan input mismatch");
    declaration.elements.back().original_packed_type=0x1a2360u;
    bool refused=false;
    try {(void)eor::gpu::live::OriginalScalarMeshLayout(probe,mesh,shader);}
    catch(const std::invalid_argument&) {refused=true;}
    if(!refused)throw std::runtime_error("FLOAT1 ordinal accepted an incompatible XDK fetch");
    for(auto handle:mesh.decoded_attribute_buffers)
      if(!buffers.FindBuffer(handle))throw std::runtime_error("USA frontend GPU attribute missing");
  }
  std::cout<<"Original USA frontend Hulk: seven Vulkan meshes with verified indices and attributes\n";
}

int main(int argc,char** argv) {
  // A driver crash or timeout must not discard the last completed GPU phase.
  std::cout<<std::unitbuf;
  try {
    if (argc!=2 && argc!=3 && argc!=4 && argc!=5 && argc!=6 && argc!=7 && argc!=10) throw std::invalid_argument("Expected USA INDEX.IND and TEXTURES.ARC paths");
    auto* factory=LoadAndGetEngineFactoryVk();
    if (!factory) throw std::runtime_error("Diligent Vulkan factory unavailable");
    EngineVkCreateInfo ci{};
    ci.Features.GeometryShaders=DEVICE_FEATURE_STATE_OPTIONAL;
    RefCntAutoPtr<IRenderDevice> device;
    RefCntAutoPtr<IDeviceContext> context;
    factory->CreateDeviceAndContextsVk(ci,&device,&context);
    if (!device || !context) throw std::runtime_error("Vulkan device unavailable");
    std::cout<<device->GetAdapterInfo().Description<<'\n';
    if(argc==2 && std::strcmp(argv[1],"--mixed-targets")==0) {
      VerifyOriginalMrtPipelineState();
      VerifyNativeMrtAttachmentBinding(device,context);
      VerifyNativeColorTransfer(device,context);
      VerifySequentialTargets(device,context);
      VerifyOpenNativeTargets(device,context);
      VerifyNativeSampleRelayout(device,context);
      VerifyNativeSampleRelayout(device,context,false,17,16);
      VerifyNativeSampleRelayout(device,context,false,16,17);
      VerifyNativeSampleRelayout(device,context,false,17,19);
      VerifyNativeSampleRelayout(device,context,false,15,13);
      VerifyNativeUniformColorRelayout(device,context);
      return 0;
    }
    if(argc==4 && std::strcmp(argv[1],"--frontend-meshes")==0) {
      VerifyUsaFrontendMeshes(device,argv[2],argv[3]);
      return 0;
    }
    if(argc==4 && std::strcmp(argv[1],"--float24-scene")==0) {
      eor::aot::ShaderBank bank;bank.Load(argv[2]);
      eor::aot::EffectCatalog effects;effects.Load(argv[3]);
      if(!bank.HasFullArchiveCoverage() || bank.size()!=5194u || effects.PairCount()!=2597u)
        throw std::runtime_error("Float24 original shader bank coverage incomplete");
      eor::gpu::DiligentAotShaderModules shaders(device);
      VerifyFloat24SceneResolve(device,context,shaders,bank,effects);
      VerifyOriginalDepth20e4(device,context,shaders,bank,effects);
      return 0;
    }
    if((argc==4 || argc==5) && std::strcmp(argv[1],"--rectlist-depth-bias")==0) {
      const std::string_view phase=argc==5?argv[4]:"all";
      if(phase!="all" && phase!="scene" && phase!="relayout" &&
         phase!="implicit-msaa" && phase!="quantization" && phase!="rectlist")
        throw std::invalid_argument("Unknown RECTLIST GPU phase");
      const auto& d24=device->GetTextureFormatInfoExt(TEX_FORMAT_D24_UNORM_S8_UINT);
      const auto& d32=device->GetTextureFormatInfoExt(TEX_FORMAT_D32_FLOAT_S8X24_UINT);
      if(device->GetDeviceInfo().Features.GeometryShaders!=DEVICE_FEATURE_STATE_ENABLED ||
         !(d24.BindFlags&BIND_DEPTH_STENCIL) || !(d24.SampleCounts&1u) ||
         !(d32.BindFlags&BIND_DEPTH_STENCIL) || !(d32.SampleCounts&1u))
        throw std::runtime_error("Required RECTLIST geometry or packed depth GPU feature unavailable");
      eor::aot::ShaderBank bank;bank.Load(argv[2]);
      eor::aot::EffectCatalog effects;effects.Load(argv[3]);
      if(!bank.HasFullArchiveCoverage() || bank.size()!=5194u || effects.PairCount()!=2597u)
        throw std::runtime_error("RECTLIST original shader bank coverage incomplete");
      eor::gpu::DiligentAotShaderModules shaders(device);
      // The Release runner executes each phase in a fresh process. A
      // failed or crashed phase cannot suppress the remaining readbacks.
      if(phase=="all" || phase=="scene") {
        std::cout<<"[GPU PHASE] Open native scene image retention\n";
        VerifyOpenNativeTargets(device,context);
        std::cout<<"[GPU PHASE] Float24 scene resolve\n";
        VerifyFloat24SceneResolve(device,context,shaders,bank,effects);
      }
      if(phase=="all" || phase=="relayout") {
        std::cout<<"[GPU PHASE] 1x-4x-1x relayout\n";
        VerifyNativeSampleRelayout(device,context,true);
        VerifyNativeSampleRelayout(device,context,true,17,16);
        VerifyNativeSampleRelayout(device,context,true,16,17);
        VerifyNativeSampleRelayout(device,context,true,17,19);
        VerifyNativeSampleRelayout(device,context,true,15,13);
      }
      if(phase=="all" || phase=="implicit-msaa") {
        std::cout<<"[GPU PHASE] implicit float24 MSAA\n";
        VerifyOriginalImplicitFloat24MSAA(device,context,shaders,bank,effects);
      }
      if(phase=="all" || phase=="quantization") {
        std::cout<<"[GPU PHASE] original depth quantization\n";
        VerifyOriginalDepth20e4(device,context,shaders,bank,effects);
      }
      if(phase=="all" || phase=="rectlist") {
        std::cout<<"[GPU PHASE] RECTLIST depth bias\n";
        VerifyFillRectRegisters(device,context,shaders,bank,effects);
      }
      return 0;
    }
    if(argc==4 && std::strcmp(argv[1],"--shader-bank")==0) {
      VerifyFullOriginalShaderBank(device,argv[2],argv[3]);
      return 0;
    }
    if(argc==4)throw std::invalid_argument("Unrecognized original shader-bank test mode");
    if(argc==5 && std::strcmp(argv[1],"--material-replay")==0) {
      VerifySequentialTargets(device,context);
      VerifyMaterialReplay(device,context,argv[2],argv[3],argv[4]);
      return 0;
    }
    const auto assets=eor::textures::OriginalXboxTextureAssets::OpenPinnedUsa(argv[1],argv[2]);
    eor::gpu::DiligentOriginalTextureResidency residency(device,assets);
    VerifyAtlas(device,context,assets,residency,0x995ad5dc);
    VerifyAtlas(device,context,assets,residency,0xdad1dd22);
    if(argc>=5) VerifyFontDraw(device,context,assets,residency,argv[3],argv[4],argc>=6 ? argv[5] : nullptr,argc>=7 ? argv[6] : nullptr,argc==10 ? argv+7 : nullptr);
  } catch (const std::exception& error) {
    std::cerr<<error.what()<<'\n';
    return 1;
  }
}
