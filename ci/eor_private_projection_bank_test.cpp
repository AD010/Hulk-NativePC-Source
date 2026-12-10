// Execute the actual runtime bank readers and native constant adaptation
// against the pinned private USA banks. Never print shader bytes, SHA keys,
// register values or archive contents. Synthetic matrices test the contract;
// this does not substitute for original live frame/Windows Vulkan QA.
#include "../native_port/src/eor_effect_catalog.h"
#include "../native_port/src/eor_live_projection.h"
#include "../native_port/src/eor_spirv_clip_position.h"
#include "../native_port/src/eor_spirv_rectlist_interface.h"
#include "../native_port/src/eor_spirv_clip_row_proof.h"
#include "../native_port/src/eor_spirv_full_color_write.h"
#include "../native_port/src/eor_spirv_sample_depth20e4.h"
#include "../native_port/src/eor_spirv_vertex_float_bits.h"
#include "../native_port/src/eor_runtime_vertex_compaction.h"
#include "../native_port/src/eor_spirv_texture_bindings.h"
#include "../native_port/src/eor_runtime_pixel_view.h"
#include "../native_port/src/eor_spirv_cube_gamma.h"
#include "../native_port/src/eor_original_sampler_mips.h"
#include "../native_port/src/eor_original_tone_texel.h"
#include "../native_port/src/eor_spirv_static_registers.h"
#include "../native_port/src/eor_original_scalar_fetch_signs.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <limits>
#include <set>
#include <stdexcept>

using namespace hulk::eor;
namespace {
void Require(bool ok,const char* message) {
  if(!ok) {
    // Only the fixed assertion label is emitted, never original data.
    std::cerr<<"[HULK/PRIVATE-PROJECTION] "<<message<<'\n';
    throw std::runtime_error(message);
  }
}
struct OutputCase {uint32_t width,height;double x,y;};
constexpr std::array<OutputCase,12> outputs{{
  {1280,720,1.,1.},{2560,1600,1.,.9},
  {3440,1440,32./43.,1.},{1920,1440,1.,.75},
  {2561,1601,1.,2561.*9./(1601.*16.)},
  {1234,999,1.,1234.*9./(999.*16.)},
  {5120,1440,.5,1.},{1080,1920,1.,81./256.},
  {1280,1024,1.,45./64.},{1920,1920,1.,9./16.},
  {8000,400,4./45.,1.},{400,8000,1.,9./320.}
}};
}
int main(int argc,char** argv) {
  try {
    Require(argc==2,"Expected one authenticated private bank directory");
    const std::filesystem::path root=argv[1];
    aot::ShaderBank bank;
    aot::ReflectionBank reflection;
    aot::EffectCatalog effects;
    bank.Load(root/"hulk_shader_bank.bin");
    reflection.Load(root/"HEORREF1.bin");
    effects.Load(root/"HEORMAT2.bin");
    Require(bank.HasFullArchiveCoverage() && bank.size()==5194u &&
        reflection.size()==5194u && effects.PairCount()==2597u,
        "Original shader bank census changed");
    // Authenticated source pair and scalar ABI for the native half-texel fix.
    for(bool dof:{false,true}) {
      const auto effect=dof?gpu::kToneDofEffect:gpu::kToneBloomEffect;
      const auto& vs=dof?gpu::kToneDofVs:gpu::kToneBloomVs;
      const auto& ps=dof?gpu::kToneDofPs:gpu::kToneBloomPs;
      Require(effects.HasPair(effect,0,vs,ps),"Tone composite original pair mismatch");
      const auto* v=bank.Find(vs,aot::Stage::Vertex);
      const auto* p=bank.Find(ps,aot::Stage::Pixel);
      Require(v && p && aot::AnalyzeScalarRegisterReads(p->spirv,"HulkPixelConstants")
          .test(gpu::kToneSourceParamsRegister),
          "Tone composite pixel constant missing");
      const auto images=bank.Images(ps,aot::Stage::Pixel);
      Require(std::count_if(images->begin(),images->end(),[](const auto& image) {
          return image.exact_variable_name=="HulkTexture2D_s0" && image.spirv_dim==1u &&
              !image.image_arrayed && !image.image_multisampled;
        })==1,"Tone composite Source0Map missing");
    }
    std::cout<<"[HULK/PRIVATE-PROJECTION] Original tone composite pair and register ABI verified\n";
    {
      Require(effects.HasPair(gpu::kSwizzleMsaaEffect,0,gpu::kSwizzleMsaaVs,gpu::kSwizzleMsaaPs),
          "Original MSAA swizzle pair mismatch");
      const auto* p=bank.Find(gpu::kSwizzleMsaaPs,aot::Stage::Pixel);
      Require(p && aot::AnalyzeScalarRegisterReads(p->spirv,"HulkPixelConstants")
          .test(gpu::kToneSourceParamsRegister),"MSAA swizzle texel register missing");
      const auto images=bank.Images(gpu::kSwizzleMsaaPs,aot::Stage::Pixel);
      Require(images && images->size()==2u,"MSAA swizzle image count changed");
      for(const auto name:{"HulkTexture2D_s0","HulkTexture2D_s1"})
        Require(std::count_if(images->begin(),images->end(),[&](const auto& image) {
          return image.exact_variable_name==name && image.spirv_dim==1u &&
              !image.image_arrayed && !image.image_multisampled;
        })==1,"MSAA swizzle original image missing");
      // The exact bank program samples both sources with the same UV ID.
      uint32_t sample_count=0,coordinate=0;
      bool frag_coord=false,frag_depth=false;
      for(size_t i=5;i<p->spirv.size();) {
        const auto word=p->spirv[i],n=word>>16u,op=word&0xffffu;
        Require(n && n<=p->spirv.size()-i,"MSAA swizzle SPIR-V instruction extent");
        if(op==71u && n==4u && p->spirv[i+2]==11u) {
          frag_coord|=p->spirv[i+3]==15u;frag_depth|=p->spirv[i+3]==22u;
        }
        if(op==87u) {
          Require(n>=5u,"MSAA swizzle sample operands");
          if(sample_count)Require(coordinate==p->spirv[i+4],"MSAA swizzle sample UV differs");
          coordinate=p->spirv[i+4];++sample_count;
        }
        i+=n;
      }
      Require(sample_count==2u && frag_coord && frag_depth,"MSAA swizzle physical-grid ABI changed");
      std::cout<<"[HULK/PRIVATE-PROJECTION] Original MSAA swizzle pair, two shared-UV images and physical grid verified\n";
    }
    // Check every original pair against the pre-cache shader analysis.
    // The live Draw gate still applies the original per-draw conditions.
    size_t coverage_pairs=0,coverage_vertices=0,coverage_pixels=0,rect_vertices=0;
    effects.ForEachPair([&](uint32_t,uint32_t,const aot::Digest& vs,const aot::Digest& ps) {
      const auto* v=bank.Find(vs,aot::Stage::Vertex);
      const auto* p=bank.Find(ps,aot::Stage::Pixel);
      Require(v && p && v->scalar_fullscreen_vertex && p->scalar_fullscreen_pixel,
          "Missing immutable fullscreen shader evidence");
      bool depth_requires_w=true,strict=false,admitted=false;
      if(aot::ScalarGuaranteedFullOutput(v->spirv,true)) {
        strict=aot::ScalarPreservesClipXYW(v->spirv,true,false,&depth_requires_w);
        admitted=strict || aot::ScalarPreservesClipXYW(v->spirv,true,true,&depth_requires_w);
      }
      const auto proof=aot::OriginalFullscreenVertexProof(*v);
      Require(proof==aot::FullscreenVertexProof{admitted,strict,depth_requires_w},
          "Cached fullscreen vertex semantics differ");
      const bool pixel=aot::OriginalFullscreenPixelProof(*p);
      Require(pixel==aot::ScalarGuaranteedFullOutput(p->spirv,false,true,true),
          "Cached fullscreen pixel semantics differ");
      bool requires_w=true;
      const auto rect=aot::InspectRectStageInterface(v->spirv,0u);
      const bool rect_proven=rect && !rect->clip_count &&
          aot::ScalarPreservesClipXYW(v->spirv,true,true,&requires_w) && !requires_w;
      Require(v->scalar_rect_fullscreen_depth &&
          aot::OriginalRectFullscreenDepthProof(*v)==rect_proven,
          "Cached RECTLIST depth semantics differ");
      rect_vertices+=rect_proven;
      ++coverage_pairs;coverage_vertices+=admitted;coverage_pixels+=pixel;
    });
    Require(coverage_pairs==2597u && coverage_vertices && coverage_pixels && rect_vertices,
        "Original fullscreen evidence census changed");
    std::cout<<"[HULK/PRIVATE-PROJECTION] Cached fullscreen evidence equivalent across "
             <<coverage_pairs<<" original pairs\n";
    // Run 396: rejected gameplay/pause transition draws. Test exact
    // original private programs rather than synthetic SPIR-V alone.
    unsigned run396_count=0;
    effects.ForEachPair([&](uint32_t effect,uint32_t pass,const aot::Digest& vs,const aot::Digest& ps) {
      if(!((effect==0x53de807eu && pass==1u)||(effect==0xb222765bu && pass==4u)))return;
      const uint32_t row=effect==0x53de807eu?11u:21u;
      const auto* v=bank.Find(vs,aot::Stage::Vertex);
      const auto* r=reflection.Find(vs,aot::Stage::Vertex);
      Require(v && r && bank.Find(ps,aot::Stage::Pixel) &&
          aot::VerifiedPositionRowBase(*v)==row,"Run 396 position program missing");
      xdk::OriginalShaderRegisters capture{};
      capture.complete_float_banks=true;
      capture.finite_vertex.fill(UINT64_MAX);
      constexpr std::array<float,16> matrix{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
      std::copy(matrix.begin(),matrix.end(),capture.vertex.begin()+row*4u);
      const auto proof=aot::IdentifyLiveScalarProjection(*v,*r,capture,16./9.);
      Require(proof && proof->registers.index==row &&
          proof->proof.original_clip_output_matrix_verified,"Run 396 actual program projection rejected");
      const auto adjusted=aot::AdaptLiveDirectScalarProjection(*v,*r,capture,16./9.,
          2560,1600,row,proof->proof.convention);
      Require(adjusted.size()==capture.vertex.size() &&
          std::abs(adjusted[row*4u+5u]-.9f)<.00001f,"Run 396 native aspect correction rejected");
      for(size_t i=0;i<adjusted.size();++i)if(i!=row*4u+5u)
        Require(adjusted[i]==capture.vertex[i],"Run 396 unrelated constant changed");
      ++run396_count;
    });
    Require(run396_count==2u,"Run 396 original pair census changed");
    // Audit the same bit-carrier proof that the live vertex decoder uses.
    // The original private bank is authenticated by the existing staging.
    unsigned normal_bits=0,tangent_bits=0;
    std::set<aot::Digest> examined_vertex_bits;
    effects.ForEachPair([&](uint32_t,uint32_t,const aot::Digest& vs,const aot::Digest&) {
      if(!examined_vertex_bits.insert(vs).second)return;
      const auto* vertex=bank.Find(vs,aot::Stage::Vertex);
      Require(vertex!=nullptr,"Original vertex bit-carrier shader absent");
      const auto mask=gpu::live::ScalarNormalTangentFloatBitcastMask(vertex->spirv);
      normal_bits+=(mask&2u)!=0u;tangent_bits+=(mask&4u)!=0u;
    });
    Require(examined_vertex_bits.size()==2597u && normal_bits==977u && tangent_bits==666u,
        "Original normal/tangent float bit-carrier census changed");
    std::cout<<"[HULK/PRIVATE-PROJECTION] Original vertex float bit-carriers verified\n";
    // Run 345: four independent resolutions rejected Draw 384 of 489.
    // Original USA archive, BuildingWithWindows/ForwardLightmap4, slot 13.
    // Source container digests recovered from the original indexed record;
    // the matching XDK debug technique names independently verify the pair.
    const aot::Digest rejected_vs{0x91u,0x94u,0x2cu,0xb7u,0x6cu,0xb3u,0xfcu,0x48u,0xe5u,0xf6u,0x25u,0xadu,0x0au,0xd7u,0x2eu,0x89u,0x79u,0xd7u,0x4cu,0xe9u,0x15u,0x1eu,0x7cu,0x3fu,0x46u,0x7cu,0xcdu,0xc3u,0xc4u,0xbeu,0x3eu,0xceu};
    const aot::Digest rejected_ps{0x1fu,0x2cu,0x48u,0x7cu,0x8du,0x0eu,0x13u,0x00u,0x46u,0x66u,0xc5u,0xd4u,0x67u,0xa8u,0x03u,0x1eu,0xa0u,0xc8u,0x05u,0x99u,0x11u,0x82u,0x32u,0x6du,0xf3u,0x9fu,0x00u,0xd3u,0x7bu,0x30u,0xedu,0x9bu};
    Require(effects.HasPair(0x2d16f6e9u,13u,rejected_vs,rejected_ps),
        "Run 345 original effect/pass identity mismatch");
    const auto* rejected_vertex=bank.Find(rejected_vs,aot::Stage::Vertex);
    Require(rejected_vertex && bank.Find(rejected_ps,aot::Stage::Pixel),
        "Run 345 original shader pair absent");
    uint32_t declared_bits=0;
    const auto carrier_bits=gpu::live::ScalarNormalTangentFloatBitcastMask(
        rejected_vertex->spirv,&declared_bits);
    Require((declared_bits&2u)!=0u && carrier_bits==declared_bits,
        "Run 345 original NORMAL/TANGENT float carrier proof failed");
    for(uint32_t location=1;location<=2;++location) {
      if(!(declared_bits&(1u<<location)))continue;
      Require(gpu::live::VerifiedRuntimeNormalTangentBits(
          location,4u,0x182886u,4u,(carrier_bits&(1u<<location))!=0u),
          "Run 345 live D3DCOLOR declaration rejected");
    }
    std::cout<<"[HULK/PRIVATE-PROJECTION] Run 345 original material vertex carrier passed\n";
    // Actual run 350 rejected material pairs. Verify native AOT image
    // dimensions independently of the original XDK storage descriptors.
    const aot::Digest tone_vs{0xc4u,0xc3u,0xeau,0x4au,0x66u,0xc8u,0x3cu,0xf4u,0xe9u,0xc8u,0x81u,0xbfu,0xc1u,0x75u,0xfeu,0x59u,0x14u,0x09u,0x3du,0x86u,0x2eu,0xe5u,0x2fu,0xbdu,0xc6u,0x32u,0x21u,0xd6u,0x37u,0xccu,0x7eu,0x8au};
    const aot::Digest tone_ps{0x23u,0xaau,0x68u,0xf0u,0xccu,0x17u,0xd4u,0x50u,0xc5u,0x1fu,0x0eu,0xe0u,0xb4u,0x2eu,0x3cu,0x77u,0xccu,0x0cu,0xcbu,0xbeu,0xbau,0x53u,0xf7u,0x80u,0x20u,0x2du,0xfau,0xe9u,0xafu,0x24u,0x70u,0xd4u};
    const aot::Digest particle_vs{0x00u,0x01u,0xb6u,0x2du,0x33u,0x5eu,0x2cu,0x3eu,0x18u,0x35u,0x00u,0x6cu,0x1eu,0x4eu,0x34u,0x9au,0x99u,0xa0u,0xccu,0x6du,0x0cu,0xcbu,0x94u,0x16u,0x38u,0x23u,0x45u,0x03u,0x4bu,0x6bu,0xd7u,0x14u};
    const aot::Digest particle_ps{0xc5u,0x36u,0xcdu,0xdcu,0x96u,0x76u,0x28u,0xdeu,0x97u,0xe4u,0x3du,0x0cu,0x18u,0x55u,0x8bu,0xe9u,0x49u,0x93u,0xf9u,0x30u,0x3eu,0x53u,0xa6u,0xc8u,0x08u,0x86u,0x7bu,0xfbu,0x68u,0x0bu,0xdfu,0x1au};
    Require(effects.HasPair(0xab8cc705u,0u,tone_vs,tone_ps) &&
        effects.HasPair(0xb222765bu,9u,particle_vs,particle_ps),
        "Run 350 original effect/pass identity mismatch");
    const auto verify_images=[&](const aot::Digest& ps,uint32_t expected_mask,uint32_t one_d) {
      uint32_t mask=0,rows=0;
      for(const auto& image:*bank.Images(ps,aot::Stage::Pixel)) {
        const auto slot=aot::DecodeFixedAotImageSlot(image.exact_variable_name);
        Require(slot && slot->slot<16u && !image.image_arrayed && !image.image_multisampled &&
            image.spirv_dim==slot->dimension && slot->dimension<=1u,
            "Run 350 sampled image shape mismatch");
        const uint32_t bit=1u<<slot->slot;
        Require(!(mask&bit),"Run 350 repeated sampler");
        mask|=bit;if(slot->dimension==0u)rows|=bit;
      }
      Require(mask==expected_mask && rows==one_d,"Run 350 original sampled slot/dimension mismatch");
    };
    verify_images(tone_ps,31u,4u);
    verify_images(particle_ps,3u,0u);
    constexpr std::array<uint32_t,6> tone_fetch{0x08004802,0x0fdca086,0x000003ff,0x00280c14,3,0x200};
    Require(xdk::IsOriginalRuntime1DRow(tone_fetch),"Run 350 original 1D LUT storage rejected");
    const auto* particle=bank.Find(particle_ps,aot::Stage::Pixel);
    Require(particle!=nullptr,"Run 350 Particle2 pixel program absent");
    constexpr std::array<uint32_t,6> particle_fetch{0x820048feu,0x14123014u,0x001fe0ffu,0x00a80d10u,0x183u,0x14133a00u};
    Require(gpu::OriginalScalarFetchSignsMatch(particle_fetch,true,false) &&
        !gpu::OriginalScalarFetchSignsMatch(particle_fetch,false,false),
        "Run 350 ParticleMap gamma mode mismatch");
    const auto particle_lod=gpu::PlanOriginalScalarFetchMipRange(particle_fetch,256,256,7,false);
    const auto tone_lod=gpu::PlanOriginalScalarFetchMipRange(tone_fetch,1024,1,1,false);
    Require(particle_lod && particle_lod->lo==0u && particle_lod->hi==6u &&
        !gpu::PlanOriginalScalarFetchMipRange(particle_fetch,256,256,6,false) &&
        tone_lod && tone_lod->lo==0u && tone_lod->hi==0u,
        "Run 350 original sampled mip range mismatch");
    // Run the actual production gamma specialization on the authenticated
    // Particle2 module. Slot0 is a depth Resolve; only slot1 is RGB gamma.
    const auto lowered=aot::LowerOriginalCubeGamma(particle->spirv,2u);
    Require(lowered!=particle->spirv,"Run 350 Particle2 gamma specialization absent");
    const auto lowered_images=aot::InspectSpirvImageResources(lowered,aot::Stage::Pixel);
    const auto original_images=bank.Images(particle_ps,aot::Stage::Pixel);
    Require(lowered_images.size()==original_images->size(),
        "Run 350 Particle2 gamma specialization changed image count");
    for(const auto& image:*original_images) {
      const auto matches=std::count_if(lowered_images.begin(),lowered_images.end(),
          [&](const auto& candidate) {
            return candidate.exact_variable_name==image.exact_variable_name &&
                candidate.descriptor_set==image.descriptor_set && candidate.binding==image.binding &&
                candidate.spirv_dim==image.spirv_dim && candidate.image_arrayed==image.image_arrayed &&
                candidate.image_multisampled==image.image_multisampled;
          });
      Require(matches==1,"Run 350 Particle2 gamma specialization changed image ABI");
    }
    std::cout<<"[HULK/PRIVATE-PROJECTION] Run 350 sampled image dimensions, mip range and Particle2 gamma specialization passed\n";
    // Run the exact production 4x Float24 lowering on the authenticated
    // FillRect pair before compiling the large PPC/game target. This
    // reproduces the CPU-side rejection in Release #332 without Vulkan.
    unsigned fillrect_pairs=0;
    effects.ForEachPair([&](uint32_t effect,uint32_t pass,const aot::Digest& vs,const aot::Digest& ps) {
      if(effect!=0x1edd5adfu || pass!=2u)return;
      const auto* vertex=bank.Find(vs,aot::Stage::Vertex);
      const auto* pixel=bank.Find(ps,aot::Stage::Pixel);
      Require(vertex && pixel,"Original Float24 FillRect pair absent");
      Require(aot::LowerVertexSampleDepth20e4(vertex->spirv).has_value(),
          "Original Float24 FillRect vertex sample-depth lowering failed");
      Require(aot::LowerFragmentDepth20e4(pixel->spirv,true,false,true).has_value(),
          "Original Float24 FillRect fragment sample-depth lowering failed");
      ++fillrect_pairs;
    });
    Require(fillrect_pairs==1u,"Original Float24 FillRect pair census changed");
    std::cout<<"[HULK/PRIVATE-PROJECTION] Original Float24 FillRect 4x shader lowering passed\n";
    // Real original writers adjacent to the rejected #318 Resolve.
    // These five effect/pass identities were recovered from the private
    // capture, not selected by shader name. A synthetic position test
    // cannot establish that the runtime analyzer recognizes these modules.
    const std::set<uint32_t> postprocess{0x4eb3ed3cu,0x5924d8a1u,
        0xdf34efb5u,0x0f7e7f27u,0xeb90bbe0u};
    std::set<uint32_t> verified_postprocess;
    effects.ForEachPair([&](uint32_t effect,uint32_t pass,const aot::Digest& vs,const aot::Digest& ps) {
      if(pass!=0u || !postprocess.contains(effect))return;
      const auto* vertex=bank.Find(vs,aot::Stage::Vertex);
      const auto* pixel=bank.Find(ps,aot::Stage::Pixel);
      Require(vertex && pixel,"Original postprocess pair absent");
      bool requires_unit_w=true;
      Require(aot::ScalarPreservesClipXYW(vertex->spirv,true,false,&requires_unit_w) &&
          !requires_unit_w,"Original postprocess homogeneous clip proof failed");
      Require(aot::ScalarGuaranteedFullOutput(vertex->spirv,true),
          "Original postprocess VS output proof failed");
      // The earlier restore pass writes FragDepth. The color-only
      // proof deliberately excludes it, even with alpha test disabled.
      const bool color_only=effect!=0x4eb3ed3cu;
      Require(aot::ScalarGuaranteedFullOutput(pixel->spirv,false,true)==color_only,
          "Original postprocess alpha-disabled PS output proof changed");
      verified_postprocess.insert(effect);
    });
    Require(verified_postprocess==postprocess,"Original postprocess census changed");
    std::set<aot::Digest> matched;
    size_t checks=0;
    bool emissive_covered=false, menu_covered=false;
    aot::Digest emissive_source{}, menu_source{};
    effects.ForEachPair([&](uint32_t effect,uint32_t pass,const aot::Digest& vs,const aot::Digest& ps) {
      const auto* vertex=bank.Find(vs,aot::Stage::Vertex);
      Require(vertex && bank.Find(ps,aot::Stage::Pixel),"Original paired programs missing");
      const bool emissive=effect==0xAB492D2Fu && pass==1u;
      const bool menu=effect==0x3AC3B028u && pass==11u;
      if(emissive || menu)Require(vertex->scalar_verified_world_view_position,
          "Previously rejected shader did not match audited program");
      // The historical exact 200-module census is independent of later
      // audited families, which have their own assertions above.
      if(!aot::VerifiedWorldViewPositionProgram(vs,vertex->spirv))return;
      if(emissive){emissive_covered=true;emissive_source=vs;}
      if(menu){menu_covered=true;menu_source=vs;}
      if(!matched.insert(vs).second)return;
      const auto* reflected=reflection.Find(vs,aot::Stage::Vertex);
      Require(reflected && reflected->world.index==7u && reflected->world.count==4u &&
          reflected->view_projection.index==11u && reflected->view_projection.count==4u &&
          aot::ScalarReadsOriginalMatrix(*vertex,reflected->world) &&
          aot::ScalarReadsOriginalMatrix(*vertex,reflected->view_projection),
          "Audited shader matrix ABI changed");
      xdk::OriginalShaderRegisters captured{};
      captured.complete_float_banks=true;
      captured.finite_vertex.fill(UINT64_MAX);
      for(size_t i=0;i<captured.vertex.size();++i)captured.vertex[i]=float(i+1)*.125f;
      // Finite non-rigid and orthographic clip-output matrices are
      // deliberately tested, rather than only conventional perspective.
      const std::array<float,16> identity{1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
      const std::array<float,16> off_axis{2,0,.4f,1, 0,3,0,2, 0,0,1.5f,-.1f, 0,0,1,0};
      auto flat=identity;std::fill_n(flat.begin()+8,4,0.f);
      auto fixed_depth=identity;std::copy_n(fixed_depth.begin()+12,4,fixed_depth.begin()+8);
      for(const auto& matrix:{identity,off_axis,flat,fixed_depth}) {
        std::copy(matrix.begin(),matrix.end(),captured.vertex.begin()+44);
        const auto original=captured.vertex;
        const auto verified=aot::IdentifyLiveScalarProjection(*vertex,*reflected,captured,16./9.);
        Require(verified && verified->registers.index==11u &&
            verified->proof.original_clip_output_matrix_verified &&
            verified->proof.convention==hulk::camera::ClipMatrixConvention::ColumnVector,
            "Audited original clip-output matrix rejected");
        for(const auto& output:outputs) {
          const auto adapted=aot::AdaptLiveDirectScalarProjection(*vertex,*reflected,captured,
              16./9.,output.width,output.height,11u,hulk::camera::ClipMatrixConvention::ColumnVector);
          Require(adapted.size()==original.size(),"Native VS register count changed");
          for(size_t i=0;i<original.size();++i) {
            const double factor=i>=44u && i<48u ? output.x : i>=48u && i<52u ? output.y : 1.;
            Require(std::abs(double(adapted[i])-double(original[i])*factor)<1e-5,
                "Unexpected original VS register mutation");
          }
          Require(captured.vertex==original,"Native correction modified captured source registers");
          ++checks;
        }
      }
      // A second reflected name pointing at genuinely read c7..c10
      // can look like a perspective matrix without controlling Position.
      // The exact fingerprinted c11..c14 output must win, and a missing
      // c11..c14 must not be rescued by that other matrix.
      auto competing=*reflected;
      competing.sky_view_projection=reflected->world;
      const std::array<float,16> plausible_other{1,0,0,0, 0,16.f/9.f,0,0,
          0,0,1.1f,-.1f, 0,0,1,0};
      std::copy(plausible_other.begin(),plausible_other.end(),captured.vertex.begin()+28);
      std::copy(identity.begin(),identity.end(),captured.vertex.begin()+44);
      const auto competing_proof=aot::IdentifyLiveScalarProjection(*vertex,competing,captured,16./9.);
      Require(competing_proof && competing_proof->registers.index==11u &&
          competing_proof->proof.original_clip_output_matrix_verified,
          "Audited Position rejected because another matrix looked like a camera");
      std::fill_n(captured.vertex.begin()+56,4,0.f);
      Require(!aot::IdentifyLiveScalarProjection(*vertex,competing,captured,16./9.),
          "Unrelated reflected matrix rescued invalid audited Position");
      std::copy(identity.begin(),identity.end(),captured.vertex.begin()+44);
      auto mismatched=*reflected;
      mismatched.view_projection=reflected->world;
      Require(!aot::IdentifyLiveScalarProjection(*vertex,mismatched,captured,16./9.),
          "Audited Position accepted mismatched reflection ABI");
      for(uint32_t i=11u;i<15u;++i) {
        captured.finite_vertex[i/64u]&=~(uint64_t{1}<<(i%64u));
        Require(!aot::IdentifyLiveScalarProjection(*vertex,*reflected,captured,16./9.),
            "Missing original matrix register accepted");
        captured.finite_vertex[i/64u]|=uint64_t{1}<<(i%64u);
      }
      captured.vertex[44]=std::numeric_limits<float>::quiet_NaN();
      Require(!aot::IdentifyLiveScalarProjection(*vertex,*reflected,captured,16./9.),
          "Nonfinite original matrix accepted");
      std::copy(identity.begin(),identity.end(),captured.vertex.begin()+44);
      std::fill_n(captured.vertex.begin()+56,4,0.f);
      Require(!aot::IdentifyLiveScalarProjection(*vertex,*reflected,captured,16./9.),
          "Collapsed homogeneous W accepted");
      std::copy(identity.begin(),identity.end(),captured.vertex.begin()+44);
      std::copy_n(captured.vertex.begin()+44,4,captured.vertex.begin()+56);
      Require(!aot::IdentifyLiveScalarProjection(*vertex,*reflected,captured,16./9.),
          "Dependent X/W rows accepted");
      std::fill_n(captured.vertex.begin()+44,16,0.f);
      Require(!aot::IdentifyLiveScalarProjection(*vertex,*reflected,captured,16./9.),
          "Empty original matrix accepted");
    });
    Require(emissive_covered && menu_covered && matched.size()==200u && checks==9600u,
        "Audited original shader family coverage changed");
    const auto& emissive_words=bank.Find(emissive_source,aot::Stage::Vertex)->spirv;
    const auto& menu_words=bank.Find(menu_source,aot::Stage::Vertex)->spirv;
    Require(!aot::VerifiedWorldViewPositionProgram(menu_source,emissive_words) &&
            !aot::VerifiedWorldViewPositionProgram(emissive_source,menu_words),
            "Source identity was accepted for a different position program");
    auto changed=menu_words;
    if(changed.empty())throw std::runtime_error("Missing original menu program words");
    changed.back()^=1u;
    Require(!aot::VerifiedWorldViewPositionProgram(menu_source,changed),
            "Changed menu program used original position proof");
    std::cout<<"[HULK/PRIVATE-PROJECTION] Verified "<<matched.size()<<" original VS, "
             <<checks<<" native aspect cases\n";
    // Separate from the fixed historical 200-program census: an additional
    // original SHA may be authorized only when its exact private executable
    // and reflection match an independently audited position program.
    // Report only semantic metadata, never original executable words.
    effects.ForEachPair([&](uint32_t effect,uint32_t pass,const aot::Digest& vs,const aot::Digest& ps) {
      if(effect!=0x35507B65u || pass!=1u)return;
      const auto* v=bank.Find(vs,aot::Stage::Vertex);
      const auto* r=reflection.Find(vs,aot::Stage::Vertex);
      Require(v && r && bank.Find(ps,aot::Stage::Pixel),"Scroll original source pair missing");
      const auto rows=aot::ProveScalarClipRowScaling(v->spirv,11u);
      std::cout<<"[HULK/PRIVATE-PROJECTION] scroll dataflow="<<(rows?"proved":rows.rejection)
               <<" opcode="<<rows.opcode<<" ext="<<rows.extended_opcode<<'\n';
      const auto vp=r->view_projection;
      const auto world=r->world;
      std::cout<<"[HULK/PRIVATE-PROJECTION] scroll reflection world="<<world.index<<":"<<world.count
               <<" view="<<vp.index<<":"<<vp.count<<" reads_view="<<aot::ScalarReadsOriginalMatrix(*v,vp)
               <<" static_clip="<<aot::ScalarPreservesClipXYW(v->spirv)
               <<" unit_w="<<aot::SupportsOriginalUnitWClipProgram(*v)<<'\n';
    });
    const bool scroll=aot::AuthorizeScrollProjection(bank,effects,reflection);
    std::cout<<"[HULK/PRIVATE-PROJECTION] 35507B65 pass 1 verified position program="
             <<(scroll?"yes":"no")<<'\n';
    Require(scroll,"Run 041 scroll projection proof regressed");
    effects.ForEachPair([&](uint32_t effect,uint32_t pass,
        const aot::Digest& vs,const aot::Digest&) {
      if(effect!=0x35507B65u || pass!=1u)return;
      const auto* vertex=bank.Find(vs,aot::Stage::Vertex);
      const auto* reflected=reflection.Find(vs,aot::Stage::Vertex);
      Require(vertex && reflected,"Scroll position proof lost original pair");
      xdk::OriginalShaderRegisters captured{};
      captured.complete_float_banks=true;
      captured.finite_vertex.fill(UINT64_MAX);
      const std::array<float,16> matrix{1,0,0,0,0,1,0,0,0,0,0,0,0,0,0,1};
      std::copy(matrix.begin(),matrix.end(),captured.vertex.begin()+44);
      const auto proof=aot::IdentifyLiveScalarProjection(*vertex,*reflected,captured,16./9.);
      Require(proof && proof->proof.original_clip_output_matrix_verified,
              "Scroll position proof was not used by live projection");
      const auto corrected=aot::AdaptLiveDirectScalarProjection(*vertex,*reflected,captured,
          16./9.,2560u,1600u,11u,hulk::camera::ClipMatrixConvention::ColumnVector);
      Require(corrected.size()==captured.vertex.size() && std::abs(corrected[49]-.9f)<1e-6f,
              "Scroll aspect correction changed");
      for(size_t i=0;i<corrected.size();++i)
        if(i!=49u)Require(corrected[i]==captured.vertex[i],"Scroll changed an unrelated register");
    });
    // The user's run 395 repeatedly rejected this exact effect/pass.
    // Execute the same proof on the authenticated bank, not a fabricated
    // shader fixture. Report only semantic metadata when proof is absent.
    unsigned gameplay_pairs=0;
    effects.ForEachPair([&](uint32_t effect,uint32_t pass,
        const aot::Digest& vs,const aot::Digest& ps) {
      if(effect!=0xFDCBCFACu || pass!=1u)return;
      ++gameplay_pairs;
      const auto* v=bank.Find(vs,aot::Stage::Vertex);
      const auto* r=reflection.Find(vs,aot::Stage::Vertex);
      Require(v && r && bank.Find(ps,aot::Stage::Pixel),"Run 395 original pair absent");
      const auto rows=aot::ProveScalarClipRowScaling(v->spirv,11u);
      std::cout<<"[HULK/PRIVATE-PROJECTION] FDCBCFAC/1 world="<<r->world.index<<":"<<r->world.count
               <<" view="<<r->view_projection.index<<":"<<r->view_projection.count
               <<" sky="<<r->sky_view_projection.index<<":"<<r->sky_view_projection.count
               <<" dataflow="<<(rows?"proved":rows.rejection)<<" opcode="<<rows.opcode
               <<" ext="<<rows.extended_opcode<<" static_clip="<<aot::ScalarPreservesClipXYW(v->spirv)
               <<" unit_w="<<aot::SupportsOriginalUnitWClipProgram(*v)<<'\n';
    });
    Require(gameplay_pairs!=0u,"Run 395 original effect/pass not found");
    const bool gameplay=aot::AuthorizeGameplayProjection395(bank,effects,reflection);
    std::cout<<"[HULK/PRIVATE-PROJECTION] FDCBCFAC pass 1 verified position program="
             <<(gameplay?"yes":"no")<<'\n';
    if(gameplay)effects.ForEachPair([&](uint32_t effect,uint32_t pass,
        const aot::Digest& vs,const aot::Digest&) {
      if(effect!=0xFDCBCFACu || pass!=1u)return;
      const auto* vertex=bank.Find(vs,aot::Stage::Vertex);
      const auto* reflected=reflection.Find(vs,aot::Stage::Vertex);
      if(!vertex || !reflected || !vertex->scalar_verified_world_view_position)return;
      xdk::OriginalShaderRegisters captured{};
      captured.complete_float_banks=true;
      captured.finite_vertex.fill(UINT64_MAX);
      const std::array<float,16> matrix{1,0,0,0,0,1,0,0,0,0,0,0,0,0,0,1};
      std::copy(matrix.begin(),matrix.end(),captured.vertex.begin()+44);
      const auto proof=aot::IdentifyLiveScalarProjection(*vertex,*reflected,captured,16./9.);
      Require(proof && proof->proof.original_clip_output_matrix_verified,
          "Run 395 authorized program not used by projection");
      const auto corrected=aot::AdaptLiveDirectScalarProjection(*vertex,*reflected,captured,
          16./9.,2560u,1600u,11u,hulk::camera::ClipMatrixConvention::ColumnVector);
      Require(corrected.size()==captured.vertex.size() && std::abs(corrected[49]-.9f)<1e-6f,
          "Run 395 original aspect correction changed");
      for(size_t i=0;i<corrected.size();++i)
        if(i!=49u)Require(corrected[i]==captured.vertex[i],"Run 395 unrelated register changed");
    });
    // Verify the complete real catalog, not a mock effect list. Every
    // newly admitted module must retain the original matrix ABI and the
    // position scaling contract. Re-running the immutable audit is stable.
    std::set<aot::Digest> previously_verified;
    effects.ForEachPair([&](uint32_t,uint32_t,const aot::Digest& vs,const aot::Digest&) {
      const auto* v=bank.Find(vs,aot::Stage::Vertex);
      if(v && aot::VerifiedPositionRowBase(*v))previously_verified.insert(vs);
    });
    const auto audit=aot::AuthorizeOriginalCatalogProjection(bank,effects,reflection);
    Require(audit.verified>0u && audit.verified<=audit.candidates &&
        audit.candidates<=effects.PairCount(),"Invalid original projection audit census");
    Require(aot::AuthorizeOriginalCatalogProjection(bank,effects,reflection)==audit,
        "Original projection catalog audit not idempotent");
    std::set<aot::Digest> checked;
    unsigned added=0;
    effects.ForEachPair([&](uint32_t,uint32_t,const aot::Digest& vs,const aot::Digest&) {
      if(!checked.insert(vs).second)return;
      const auto* v=bank.Find(vs,aot::Stage::Vertex);
      const auto* r=reflection.Find(vs,aot::Stage::Vertex);
      if(!v || previously_verified.contains(vs))return;
      const auto base=aot::VerifiedPositionRowBase(*v);
      if(!base)return;
      ++added;
      Require(r!=nullptr,"Catalog projection reflection absent");
      const auto first=*base;
      bool reflected=false;
      for(const auto range:{r->view_projection,r->sky_view_projection})
        if(range.index==first && aot::ScalarReadsOriginalMatrix(*v,range))reflected=true;
      Require(reflected,"Catalog projection changed original register ABI");
      if(!v->scalar_verified_world_view_position)
        Require(bool(aot::ProveScalarClipRowScaling(v->spirv,first)),
            "Catalog alternate rows lack executable proof");
      xdk::OriginalShaderRegisters captured{};
      captured.complete_float_banks=true;
      captured.finite_vertex.fill(UINT64_MAX);
      const std::array<float,16> matrix{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
      const size_t offset=size_t(first)*4u;
      std::copy(matrix.begin(),matrix.end(),captured.vertex.begin()+offset);
      for(const auto& output:outputs) {
        const auto corrected=aot::AdaptLiveDirectScalarProjection(*v,*r,captured,
            16./9.,output.width,output.height,first,hulk::camera::ClipMatrixConvention::ColumnVector);
        Require(corrected.size()==captured.vertex.size() &&
            std::abs(corrected[offset]-output.x)<1e-6 &&
            std::abs(corrected[offset+5u]-output.y)<1e-6,
            "Catalog projection aspect correction changed");
        for(size_t i=0;i<corrected.size();++i)
          if(i!=offset && i!=offset+5u)Require(corrected[i]==captured.vertex[i],
              "Catalog projection unrelated constant changed");
      }
    });
    std::cout<<"[HULK/PRIVATE-PROJECTION] catalog candidates="<<audit.candidates
             <<" verified="<<audit.verified<<" newly_verified="<<added<<'\n';
    const std::array<uint32_t,2> distinct{7u,19u},alias{19u,19u},invalid{253u,UINT32_MAX};
    const auto all=[](uint32_t){return true;};
    Require(!aot::SelectUniqueVerifiedClipRows(distinct,all) &&
        aot::SelectUniqueVerifiedClipRows(alias,all)==19u &&
        !aot::SelectUniqueVerifiedClipRows(invalid,all) &&
        aot::SelectUniqueVerifiedClipRows(distinct,[](uint32_t row){return row==19u;})==19u,
        "Unique clip register proof selection changed");
    effects.ForEachPair([&](uint32_t effect,uint32_t pass,const aot::Digest& vs,const aot::Digest&) {
      if(effect!=0xFDCBCFACu || pass!=1u)return;
      const auto* v=bank.Find(vs,aot::Stage::Vertex);
      const auto first=v?aot::VerifiedPositionRowBase(*v):std::nullopt;
      std::cout<<"[HULK/PRIVATE-PROJECTION] FDCBCFAC catalog verified rows="
               <<first.value_or(UINT32_MAX)<<'\n';
    });
    return 0;
  } catch(const std::exception&) {
    // Private data stays on the ephemeral runner. Do not propagate
    // loader error text that could include original resources or paths.
    std::cerr<<"[HULK/PRIVATE-PROJECTION] Original shader bank or matrix integration failed\n";
    return 1;
  }
}
