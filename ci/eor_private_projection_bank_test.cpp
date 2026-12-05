// Execute the actual runtime bank readers and native constant adaptation
// against the pinned private USA banks. Never print shader bytes, SHA keys,
// register values or archive contents. Synthetic matrices test the contract;
// this does not substitute for original live frame/Windows Vulkan QA.
#include "../native_port/src/eor_effect_catalog.h"
#include "../native_port/src/eor_live_projection.h"
#include "../native_port/src/eor_spirv_clip_position.h"
#include "../native_port/src/eor_spirv_full_color_write.h"
#include "../native_port/src/eor_spirv_sample_depth20e4.h"
#include "../native_port/src/eor_spirv_vertex_float_bits.h"
#include "../native_port/src/eor_runtime_vertex_compaction.h"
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
constexpr std::array<OutputCase,4> outputs{{
  {1280,720,1.,1.},{2560,1600,1.,.9},
  {3440,1440,32./43.,1.},{1920,1440,1.,.75}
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
      if(!vertex->scalar_verified_world_view_position)return;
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
    Require(emissive_covered && menu_covered && matched.size()==200u && checks==3200u,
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
    return 0;
  } catch(const std::exception&) {
    // Private data stays on the ephemeral runner. Do not propagate
    // loader error text that could include original resources or paths.
    std::cerr<<"[HULK/PRIVATE-PROJECTION] Original shader bank or matrix integration failed\n";
    return 1;
  }
}
