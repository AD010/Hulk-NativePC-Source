#include <limits>
#include "../native_port/src/eor_xdk_shader_constants_adapter.h"
#include "../native_port/src/eor_live_projection.h"
#include "../native_port/src/eor_original_tone_texel.h"
#include <cassert>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <vector>

using namespace hulk::eor;
namespace {
template<class F> void Reject(F action) {
  bool rejected=false;
  try{action();}catch(const std::invalid_argument&){rejected=true;}
  assert(rejected);
}
void Put(xdk::OriginalShaderRegisters& data,xdk::OriginalShaderStage stage,
         uint32_t reg,float first) {
  auto& bank=stage==xdk::OriginalShaderStage::Vertex?data.vertex:data.pixel;
  auto& mask=stage==xdk::OriginalShaderStage::Vertex?
      data.finite_vertex:data.finite_pixel;
  for(size_t c=0;c<4;++c)bank[reg*4+c]=first+float(c);
  mask[reg/64]|=uint64_t(1)<<(reg%64);
}
}
int main() {
  {
    using namespace gpu;
    for(bool dof:{false,true}) {
      const auto effect=dof?kToneDofEffect:kToneBloomEffect;
      const auto vs=dof?kToneDofVs:kToneBloomVs;
      const auto ps=dof?kToneDofPs:kToneBloomPs;
      VerifiedEorSampler image{};
      image.original_effect_hash=effect;image.original_pass_index=0;
      image.stage=OriginalSamplerStage::Pixel;image.original_fetch_register=0;
      image.exact_shader_variable_name="HulkTexture2D_s0";
      image.original_material_ownership_verified=true;
      image.original_shader_fetch_slot_verified=true;
      image.original_texture_format_and_mips_verified=true;
      image.original_resolved_guest_object=42;
      xdk::OriginalShaderRegisters regs{};
      regs.complete_float_banks=true;regs.valid_pixel_fetch=1;
      Put(regs,xdk::OriginalShaderStage::Pixel,kToneSourceParamsRegister,7.f);
      const auto setup=[&](uint32_t w,uint32_t h) {
        regs.pixel_fetch[0][2]=(w-1u)|((h-1u)<<13u);
        regs.pixel[84]=0.5f/float(w);regs.pixel[85]=0.5f/float(h);
      };
      const auto correct=[&](uint32_t w,uint32_t h,uint32_t pw,uint32_t ph) {
        return OriginalToneHalfTexelCorrection(effect,0,vs,ps,image,42,regs,w,h,pw,ph);
      };
      for(uint32_t w=1;w<=8192;++w) {
        const uint32_t h=8193u-w;
        setup(w,h);const auto before=regs.pixel;
        assert(!correct(w,h,w,h));
        for(const auto scale:{2u,3u}) {
          if(w*scale>16384 || h*scale>16384)continue;
          const auto result=correct(w,h,w*scale,h*scale);
          assert(result && (*result)[0]==float(0.5/double(w*scale)) &&
                 (*result)[1]==float(0.5/double(h*scale)) && regs.pixel==before);
        }
      }
      setup(1280,720);
      const auto result=correct(1280,720,2560,1600);
      assert(result && (*result)[0]==0.5f/2560 && (*result)[1]==0.5f/1600);
      assert(correct(1280,720,1280,1600));
      assert(!correct(1280,720,0,1600));assert(!correct(1280,720,2560,16385));
      assert(!correct(1279,720,2560,1600));assert(!correct(1280,721,2560,1600));
      assert(!OriginalToneHalfTexelCorrection(effect,0,vs,ps,image,43,regs,1280,720,2560,1600));
      assert(!OriginalToneHalfTexelCorrection(effect,1,vs,ps,image,42,regs,1280,720,2560,1600));
      auto wrong=ps;wrong[0]^=1;
      assert(!OriginalToneHalfTexelCorrection(effect,0,vs,wrong,image,42,regs,1280,720,2560,1600));
      const auto admitted=image;
      image.original_texture_hash=1;assert(!correct(1280,720,2560,1600));image=admitted;
      image.original_runtime_texture_guest_object=1;assert(!correct(1280,720,2560,1600));image=admitted;
      image.original_material_ownership_verified=false;assert(!correct(1280,720,2560,1600));image=admitted;
      image.original_shader_fetch_slot_verified=false;assert(!correct(1280,720,2560,1600));image=admitted;
      image.original_texture_format_and_mips_verified=false;assert(!correct(1280,720,2560,1600));image=admitted;
      image.stage=OriginalSamplerStage::Vertex;assert(!correct(1280,720,2560,1600));image=admitted;
      image.original_fetch_register=1;assert(!correct(1280,720,2560,1600));image=admitted;
      image.exact_shader_variable_name="HulkTexture2D_s1";assert(!correct(1280,720,2560,1600));image=admitted;
      regs.valid_pixel_fetch=0;assert(!correct(1280,720,2560,1600));regs.valid_pixel_fetch=1;
      regs.complete_float_banks=false;assert(!correct(1280,720,2560,1600));regs.complete_float_banks=true;
      regs.pixel[84]=0.f;assert(!correct(1280,720,2560,1600));
      regs.pixel[84]=std::numeric_limits<float>::quiet_NaN();assert(!correct(1280,720,2560,1600));
      setup(1280,720);regs.finite_pixel.fill(0);assert(!correct(1280,720,2560,1600));
    }
  }
  {
    using namespace gpu;
    using xdk::OriginalSurfaceExtent;
    std::array<VerifiedEorSampler,2> ids{};
    std::array<OriginalSwizzleImageGrid,2> grids{};
    xdk::OriginalShaderRegisters regs{};
    regs.complete_float_banks=true;regs.valid_pixel_fetch=3u;
    Put(regs,xdk::OriginalShaderStage::Pixel,kToneSourceParamsRegister,0.f);
    const auto setup=[&](OriginalSurfaceExtent logical,OriginalSurfaceExtent physical) {
      for(uint32_t slot=0;slot<2u;++slot) {
        auto& id=ids[slot];id={};
        id.original_effect_hash=kSwizzleMsaaEffect;id.original_pass_index=0u;
        id.stage=OriginalSamplerStage::Pixel;id.original_fetch_register=slot;
        id.exact_shader_variable_name=slot?"HulkTexture2D_s1":"HulkTexture2D_s0";
        id.original_material_ownership_verified=true;id.original_shader_fetch_slot_verified=true;
        id.original_texture_format_and_mips_verified=true;id.original_resolved_guest_object=42u+slot;
        grids[slot]={&id,42u+slot,logical,physical};
        regs.pixel_fetch[slot][2]=(logical.width-1u)|((logical.height-1u)<<13u);
      }
      regs.pixel[84]=1.f/float(logical.width);regs.pixel[85]=1.f/float(logical.height);
      regs.pixel[86]=float(logical.width);regs.pixel[87]=float(logical.height);
    };
    const auto correct=[&](OriginalSurfaceExtent logical,OriginalSurfaceExtent physical) {
      return OriginalSwizzleTexelCorrection(kSwizzleMsaaEffect,0u,kSwizzleMsaaVs,kSwizzleMsaaPs,
          grids,regs,logical,physical);
    };
    for(uint32_t w=1;w<=8192u;++w) {
      const OriginalSurfaceExtent logical{w,8193u-w};
      setup(logical,logical);assert(!correct(logical,logical));
      const OriginalSurfaceExtent physical{2u*w,2u*logical.height};
      setup(logical,physical);const auto before=regs.pixel;
      const auto result=correct(logical,physical);
      assert(result && (*result)[0]==1.f/float(physical.width) &&
          (*result)[1]==1.f/float(physical.height) && regs.pixel==before);
    }
    const OriginalSurfaceExtent logical{1280u,720u};
    for(const OriginalSurfaceExtent physical: {OriginalSurfaceExtent{2560u,1600u},
        {2561u,1601u},{3840u,2160u},{720u,1280u},{7680u,4320u},{16384u,1u}}) {
      setup(logical,physical);const auto result=correct(logical,physical);assert(result);
      // The authenticated PS computes period-four offsets 0,+1,-1,0.
      // Test the actual displacement in physical pixels, not an image hash.
      constexpr std::array<int,4> offsets{0,1,-1,0};
      for(uint32_t axis=0;axis<2u;++axis) {
        const uint32_t n=axis?physical.height:physical.width;
        for(uint32_t i=0;i<n;++i) {
          const double uv=(double(i)+0.5)/double(n);
          const int expected=int(i)+offsets[i%4u];
          const int actual=int(std::floor((uv+double(offsets[i%4u])*(*result)[axis])*double(n)));
          assert(actual==expected);
          if(expected>=0 && expected<int(n))assert(expected+offsets[uint32_t(expected)%4u]==int(i));
        }
      }
    }
    const OriginalSurfaceExtent physical{2560u,1600u};
    setup(logical,physical);assert(correct(logical,physical));
    const auto good=grids;const auto saved=regs;
    grids[1].physical.width--;assert(!correct(logical,physical));grids=good;
    grids[1].logical.height--;assert(!correct(logical,physical));grids=good;
    grids[1].observed_owner=42;assert(!correct(logical,physical));grids=good;
    grids[0].identity=nullptr;assert(!correct(logical,physical));grids=good;
    const auto id=ids[1];
    ids[1].original_fetch_register=0;assert(!correct(logical,physical));ids[1]=id;
    ids[1].original_resolved_guest_object=44;assert(!correct(logical,physical));ids[1]=id;
    ids[1].original_texture_format_and_mips_verified=false;assert(!correct(logical,physical));ids[1]=id;
    ids[1].original_runtime_texture_guest_object=44;assert(!correct(logical,physical));ids[1]=id;
    regs.valid_pixel_fetch=1;assert(!correct(logical,physical));regs=saved;
    regs.pixel_fetch[1][2]^=1;assert(!correct(logical,physical));regs=saved;
    for(size_t i=84;i<88;++i) {
      regs.pixel[i]=0.f;assert(!correct(logical,physical));regs=saved;
    }
    auto wrong=kSwizzleMsaaPs;wrong[0]^=1;
    assert(!OriginalSwizzleTexelCorrection(kSwizzleMsaaEffect,0u,kSwizzleMsaaVs,wrong,grids,regs,logical,physical));
    assert(!OriginalSwizzleTexelCorrection(kSwizzleMsaaEffect,1u,kSwizzleMsaaVs,kSwizzleMsaaPs,grids,regs,logical,physical));
  }
  {
    // SRC_ALPHA_SATURATE is (f,f,f,1); only its alpha factor maps
    // to ONE. The exhaustive checks below also preserve every RGB bit.
    constexpr std::array<uint32_t,32> expected{
        0,1,2,3,6,7,6,7,10,11,10,11,12,13,14,15,
        1,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31};
    constexpr uint32_t mask=(31u<<16u)|(31u<<24u);
    for(uint32_t src=0;src<32;++src)
      for(uint32_t dst=0;dst<32;++dst)
        for(uint32_t op=0;op<8;++op)
          for(uint32_t rgb : {0u,1u,0x0106u,0xffffu}) {
            const uint32_t input=rgb|(src<<16u)|(op<<21u)|(dst<<24u)|0xe0000000u;
            const uint32_t output=xdk::CanonicalOriginalAlphaBlend(input);
            assert((output&~mask)==(input&~mask));
            assert(((output>>16u)&31u)==expected[src]);
            assert(((output>>24u)&31u)==expected[dst]);
            assert(xdk::CanonicalOriginalAlphaBlend(output)==output);
          }
  }
  {
    using namespace hulk::eor::xdk;
    OriginalShaderRegisters original{};
    assert(!PackOriginalScalarBooleans(original));
    std::array<uint32_t,8> words{};
    words[0]=0xabcda55au;words[4]=0x12345678u;
    original.original_boolean_words=words;
    assert(PackOriginalScalarBooleans(original)==0x5678a55au);
    words[0]=0;words[4]=0x4001;
    original.original_boolean_words=words;
    assert(PackOriginalScalarBooleans(original)==0x40010000u);
  }
  xdk::OriginalShaderRegisters captured;
  Put(captured,xdk::OriginalShaderStage::Vertex,7,7.f);
  Put(captured,xdk::OriginalShaderStage::Vertex,11,11.f);
  Put(captured,xdk::OriginalShaderStage::Vertex,21,21.f);
  Put(captured,xdk::OriginalShaderStage::Vertex,255,255.f);
  Put(captured,xdk::OriginalShaderStage::Pixel,0,100.f);
  Put(captured,xdk::OriginalShaderStage::Pixel,127,127.f);
  Put(captured,xdk::OriginalShaderStage::Pixel,255,355.f);
  aot::VerifiedOriginalFloatLayout vs{};
  vs.stage=aot::Stage::Vertex;
  vs.original_shader_sha256.fill(0x11);
  vs.original_register_bitmap[0]=(uint64_t(1)<<7) |
                                  (uint64_t(1)<<11) |
                                  (uint64_t(1)<<21);
  vs.original_register_bitmap[3]=uint64_t(1)<<63;
  vs.translated_ubo_float4_count=4;
  vs.original_ucode_register_map_verified=true;
  vs.translated_spirv_float_buffer_layout_verified=true;
  const auto source=vs.original_shader_sha256;
  auto packed=aot::PackOriginalXdkFloatConstants(
      captured,vs,aot::Stage::Vertex,source);
  assert(packed.size()==16 && packed[0]==7.f && packed[4]==11.f &&
         packed[8]==21.f && packed[12]==255.f && packed[15]==258.f);
  auto ps=vs;
  ps.stage=aot::Stage::Pixel;
  ps.original_shader_sha256.fill(0x22);
  ps.original_register_bitmap={1ull,1ull<<63,0ull,1ull<<63};
  ps.translated_ubo_float4_count=3;
  packed=aot::PackOriginalXdkFloatConstants(
      captured,ps,aot::Stage::Pixel,ps.original_shader_sha256);
  assert(packed.size()==12 && packed[0]==100.f &&
         packed[4]==127.f && packed[8]==355.f);
  Reject([&]{(void)aot::PackOriginalXdkFloatConstants(
      captured,ps,aot::Stage::Vertex,ps.original_shader_sha256);});
  Reject([&]{(void)aot::PackOriginalXdkFloatConstants(
      captured,vs,aot::Stage::Vertex,ps.original_shader_sha256);});
  auto invalid=vs;
  invalid.original_ucode_register_map_verified=false;
  Reject([&]{(void)aot::PackOriginalXdkFloatConstants(
      captured,invalid,aot::Stage::Vertex,source);});
  invalid=vs;
  invalid.translated_spirv_float_buffer_layout_verified=false;
  Reject([&]{(void)aot::PackOriginalXdkFloatConstants(
      captured,invalid,aot::Stage::Vertex,source);});
  invalid=vs;
  invalid.translated_ubo_float4_count=5;
  Reject([&]{(void)aot::PackOriginalXdkFloatConstants(
      captured,invalid,aot::Stage::Vertex,source);});
  auto truncated=captured;
  truncated.finite_vertex[0] &= ~(uint64_t(1)<<11);
  Reject([&]{(void)aot::PackOriginalXdkFloatConstants(
      truncated,vs,aot::Stage::Vertex,source);});
  // Compare sparse bitmap traversal with the original linear reference
  // for both stages, including c63/c64, c127/c128, c191/c192 and c255.
  {
    xdk::OriginalShaderRegisters banks{};
    uint64_t rng=0x6a09e667f3bcc909ull;
    for(uint32_t i=0;i<256;++i) {
      Put(banks,xdk::OriginalShaderStage::Vertex,i,float(i*4u));
      Put(banks,xdk::OriginalShaderStage::Pixel,i,float(1024u+i*4u));
    }
    for(auto stage:{aot::Stage::Vertex,aot::Stage::Pixel}) {
      auto layout=vs;layout.stage=stage;
      const auto& bank=stage==aot::Stage::Vertex?banks.vertex:banks.pixel;
      for(unsigned iteration=0;iteration<1024;++iteration) {
        layout.original_register_bitmap={};
        for(auto& bits:layout.original_register_bitmap) {
          rng^=rng<<13;rng^=rng>>7;rng^=rng<<17;
          bits=iteration==0?0ull:iteration==1?UINT64_MAX:
              iteration==2?((1ull<<63)|1ull):rng;
        }
        std::vector<float> expected;
        for(uint32_t i=0;i<256;++i)
          if(layout.original_register_bitmap[i/64]&(1ull<<(i%64)))
            expected.insert(expected.end(),bank.begin()+4*i,bank.begin()+4*i+4);
        layout.translated_ubo_float4_count=static_cast<uint32_t>(expected.size()/4);
        const auto actual=aot::PackOriginalXdkFloatConstants(banks,layout,stage,source);
        if(actual!=expected)throw std::logic_error("Sparse original register packing differs");
      }
    }
  }
  // Pure native wide-aspect projection: correct only the verified
  // original main-view c11..c14 matrix inside its packed VS shader UBO.
  Put(captured,xdk::OriginalShaderStage::Vertex,12,12.f);
  Put(captured,xdk::OriginalShaderStage::Vertex,13,13.f);
  Put(captured,xdk::OriginalShaderStage::Vertex,14,14.f);
  auto wide=vs;
  wide.original_register_bitmap[0] |=
      (uint64_t(1)<<12)|(uint64_t(1)<<13)|(uint64_t(1)<<14);
  wide.translated_ubo_float4_count=7;
  const auto wide_values=aot::PackOriginalXdkFloatConstants(
      captured,wide,aot::Stage::Vertex,source);
  const hulk::camera::SourceCameraProof proof{
      true,true,true,hulk::camera::ClipMatrixConvention::RowVector};
  const auto expanded=aot::ExpandVerifiedOriginalPackedViewProjection(
      wide_values,wide,11,16.0/9.0,2560,1600,proof);
  // Original bitmap order: c7,c11,c12,c13,c14,c21,c255.
  assert(expanded.size()==wide_values.size() &&
         expanded[0]==7.f &&
         std::abs(expanded[4+1]-10.8f)<1e-5f &&
         std::abs(expanded[8+1]-11.7f)<1e-5f &&
         expanded[4]==11.f &&
         expanded[24]==255.f);
  const auto direct=aot::ExpandVerifiedOriginalViewProjection(captured.vertex,wide,11,
      16.0/9.0,2560,1600,proof,aot::FloatRegisterOrder::Original);
  assert(direct.size()==1024 && direct[7*4]==captured.vertex[7*4] &&
         direct[255*4]==captured.vertex[255*4] && std::abs(direct[11*4+1]-10.8f)<1e-5f);
  // Real perspective axes, both register storage conventions; reject
  // an orthographic matrix and an unrelated aspect before altering the UBO.
  const std::array<float,16> perspective{
      1.125f,0,0,0, 0,2.f,0,0, 0,0,1.01f,-0.1f, 0,0,1.f,0};
  auto storage=aot::IdentifyLivePerspectiveStorage(perspective,16.0/9.0);
  assert(storage && *storage==hulk::camera::ClipMatrixConvention::ColumnVector);
  std::array<float,16> transposed{};
  for(size_t i=0;i<4;++i)for(size_t j=0;j<4;++j)
    transposed[i*4+j]=perspective[j*4+i];
  storage=aot::IdentifyLivePerspectiveStorage(transposed,16.0/9.0);
  assert(storage && *storage==hulk::camera::ClipMatrixConvention::RowVector);
  assert(!aot::IdentifyLivePerspectiveStorage(perspective,4.0/3.0));
  auto ortho=perspective;
  ortho[14]=0;ortho[15]=1;
  assert(!aot::IdentifyLivePerspectiveStorage(ortho,16.0/9.0));
  // Positive homogeneous scaling preserves NDC and cannot establish a
  // different aspect or convert an orthographic matrix into perspective.
  for(float scale:{.00001f,.001f,.01f,.1f,.5f,1.f,2.f,10.f,100.f,1000.f,100000.f}) {
    auto scaled=perspective;
    for(auto& v:scaled)v*=scale;
    assert(aot::IdentifyLivePerspectiveStorage(scaled,16./9.)==
           hulk::camera::ClipMatrixConvention::ColumnVector);
    assert(!aot::IdentifyLivePerspectiveStorage(scaled,4./3.));
    auto columns=scaled;
    for(size_t i=0;i<4;++i)for(size_t j=0;j<4;++j)columns[i*4+j]=scaled[j*4+i];
    assert(aot::IdentifyLivePerspectiveStorage(columns,16./9.)==
           hulk::camera::ClipMatrixConvention::RowVector);
    auto flat=scaled;flat[14]=0;flat[15]=scale;
    assert(!aot::IdentifyLivePerspectiveStorage(flat,16./9.));
    auto skew=scaled;skew[2]=scale*.2f;
    assert(!aot::IdentifyLivePerspectiveStorage(skew,16./9.));
  }
  // Exact AB492D2F shader admission uses the bank's audited fingerprint.
  // The real proprietary bytecode is tested separately against the
  // private bank; these synthetic matrices exercise the live path.
  {
    aot::Blob blob;blob.scalar_register_reads.emplace();
    for(unsigned i=11;i<=14;++i)blob.scalar_register_reads->set(i);
    xdk::OriginalShaderRegisters cap;cap.complete_float_banks=true;
    for(unsigned i=11;i<=14;++i)cap.finite_vertex[i/64]|=uint64_t{1}<<(i%64);
    aot::ReflectedShader ref;ref.view_projection={11u,4u};
    const std::array<float,16> identity{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    auto off_axis=perspective;off_axis[2]=.2f;
    auto flat=identity;std::fill_n(flat.begin()+8,4,0.f);
    auto fixed_depth=identity;std::copy_n(fixed_depth.begin()+12,4,fixed_depth.begin()+8);
    for(auto matrix:{identity,off_axis,flat,fixed_depth}) {
      for(auto& v:matrix)v*=2.f;
      std::copy(matrix.begin(),matrix.end(),cap.vertex.begin()+44);
      blob.scalar_verified_world_view_position=false;
      assert(!aot::IdentifyLiveScalarProjection(blob,ref,cap,16./9.));
      blob.scalar_verified_world_view_position=true;
      const auto verified=aot::IdentifyLiveScalarProjection(blob,ref,cap,16./9.);
      assert(verified && verified->proof.original_clip_output_matrix_verified &&
             verified->proof.convention==hulk::camera::ClipMatrixConvention::ColumnVector);
      const auto corrected=aot::AdaptLiveDirectScalarProjection(blob,ref,cap,16./9.,
          2560,1600,11,hulk::camera::ClipMatrixConvention::ColumnVector);
      for(unsigned i=0;i<16;++i) {
        const auto expected=(i>=4 && i<8)?matrix[i]*0.9f:matrix[i];
        assert(std::abs(corrected[44+i]-expected)<1e-5f);
      }
    }
    cap.vertex[44]=std::numeric_limits<float>::quiet_NaN();
    assert(!aot::IdentifyLiveScalarProjection(blob,ref,cap,16./9.));
    std::copy(identity.begin(),identity.end(),cap.vertex.begin()+44);
    std::fill_n(cap.vertex.begin()+56,4,0.f);
    assert(!aot::IdentifyLiveScalarProjection(blob,ref,cap,16./9.));
    std::copy(identity.begin(),identity.end(),cap.vertex.begin()+44);
    std::copy_n(cap.vertex.begin()+44,4,cap.vertex.begin()+56);
    assert(!aot::IdentifyLiveScalarProjection(blob,ref,cap,16./9.));
    std::fill_n(cap.vertex.begin()+44,16,0.f);
    assert(!aot::IdentifyLiveScalarProjection(blob,ref,cap,16./9.));
  }
  // Two reflected names at one register span are one camera owner.
  // Two genuinely distinct live spans must still fail closed.
  for(unsigned i=0;i<249;++i) {
    aot::Blob blob;blob.scalar_register_reads.emplace();
    xdk::OriginalShaderRegisters cap;cap.complete_float_banks=true;
    aot::ReflectedShader ref;ref.view_projection={i,4};ref.sky_view_projection={i,4};
    for(unsigned j=i;j<i+8;++j) {
      blob.scalar_register_reads->set(j);
      cap.finite_vertex[j/64]|=uint64_t{1}<<(j%64);
    }
    std::copy(perspective.begin(),perspective.end(),cap.vertex.begin()+i*4);
    const auto actual=aot::IdentifyLiveScalarProjection(blob,ref,cap,16./9.);
    assert(actual && actual->registers.index==i);
    ref.sky_view_projection={i+4,4};
    std::copy(perspective.begin(),perspective.end(),cap.vertex.begin()+(i+4)*4);
    assert(!aot::IdentifyLiveScalarProjection(blob,ref,cap,16./9.));
    cap.finite_vertex[(i+4)/64]&=~(uint64_t{1}<<((i+4)%64));
    assert(aot::IdentifyLiveScalarProjection(blob,ref,cap,16./9.));
    ref.sky_view_projection={i,4};cap.complete_float_banks=false;
    assert(!aot::IdentifyLiveScalarProjection(blob,ref,cap,16./9.));
    cap.complete_float_banks=true;blob.scalar_register_reads->reset(i);
    assert(!aot::IdentifyLiveScalarProjection(blob,ref,cap,16./9.));
  }
  // 21:9 and 32:9 must widen horizontal view, NOT crop vertically.
  const auto wider=aot::ExpandVerifiedOriginalPackedViewProjection(
      wide_values,wide,11,16.0/9.0,3440,1440,proof);
  const double factor=(16.0/9.0)/(3440.0/1440.0);
  assert(wider.size()==wide_values.size() &&
         std::abs(wider[4]-float(11.0*factor))<1e-5f &&
         std::abs(wider[8]-float(12.0*factor))<1e-5f &&
         wider[5]==12.f && wider[0]==7.f && wider[24]==255.f);
  const auto doublewide=aot::ExpandVerifiedOriginalPackedViewProjection(
      wide_values,wide,11,16.0/9.0,5120,1440,proof);
  assert(std::abs(doublewide[4]-5.5f)<1e-5f &&
         std::abs(doublewide[8]-6.f)<1e-5f &&
         doublewide[5]==12.f);
  const auto portrait=aot::ExpandVerifiedOriginalPackedViewProjection(
      wide_values,wide,11,16.0/9.0,1080,1920,proof);
  assert(portrait[4]==11.f &&
         std::abs(portrait[5]-float(12.0*(1080.0/1920.0)/(16.0/9.0)))<1e-5f);
  auto no_camera=proof;
  no_camera.original_main_perspective_view=false;
  Reject([&]{(void)aot::ExpandVerifiedOriginalPackedViewProjection(
      wide_values,wide,11,16.0/9.0,2560,1600,no_camera);});
  auto missing_row=wide;
  missing_row.original_register_bitmap[0] &= ~(uint64_t(1)<<14);
  missing_row.translated_ubo_float4_count=6;
  Reject([&]{(void)aot::ExpandVerifiedOriginalPackedViewProjection(
      wide_values,missing_row,11,16.0/9.0,2560,1600,proof);});
  Reject([&]{(void)aot::ExpandVerifiedOriginalPackedViewProjection(
      wide_values,wide,11,16.0/9.0,2560,0,proof);});
  invalid=vs;
  invalid.original_register_bitmap={};
  invalid.translated_ubo_float4_count=0;
  packed=aot::PackOriginalXdkFloatConstants(
      captured,invalid,aot::Stage::Vertex,source);
  assert(packed.empty()); // shader with no float registers needs no UBO
}
