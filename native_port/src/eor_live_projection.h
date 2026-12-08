#pragma once
// Native projection ownership from the original live camera register file.
// The original source CTAB names and exact SPIR-V register reads are separate
// from the matrix-shape test. No guest memory writes, FOV guessing, or stretch.
#include "native_camera_projection.h"
#include "eor_spirv_static_registers.h"
#include "eor_verified_position_matrix.h"
#include "eor_shader_reflection.h"
#include "eor_xdk_guest_constants.h"
#include <vector>
#include <algorithm>
#include <array>
#include <map>
#include <set>
#include <span>
#include <string>
#include <stdexcept>

namespace hulk::eor::aot {
inline std::optional<camera::ClipMatrixConvention> IdentifyLivePerspectiveStorage(
    const std::array<float,16>& matrix,double aspect) noexcept {
  if(!std::isfinite(aspect) || aspect<0.25 || aspect>8.0)return {};
  for(float v:matrix)if(!std::isfinite(v))return {};
  const auto matches=[&](bool transposed) {
    std::array<std::array<double,3>,4> axes{};
    for(size_t r=0;r<4;++r)
      for(size_t c=0;c<3;++c)
        axes[r][c]=matrix[transposed ? c*4+r : r*4+c];
    auto dot=[](const auto& x,const auto& y){
      return x[0]*y[0]+x[1]*y[1]+x[2]*y[2];
    };
    std::array<double,4> length{};
    for(size_t r=0;r<4;++r)length[r]=std::sqrt(dot(axes[r],axes[r]));
    // Homogeneous positive scaling leaves clip/NDC geometry unchanged.
    // Normalize the geometric checks by the W-axis norm, without writing
    // to the source registers. Still reject orthographic/degenerate W.
    const double w=length[3];
    if(w<1e-6 || w>1e6 || length[0]/w<0.05 || length[1]/w<0.05 ||
       length[0]/w>100 || length[1]/w>100 ||
       std::abs(length[1]/length[0]-aspect)>aspect*0.002 ||
       length[2]/w<0.5 || length[2]/w>2.0)return false;
    auto perpendicular=[&](size_t a,size_t b) {
      return std::abs(dot(axes[a],axes[b]))<=length[a]*length[b]*0.002;
    };
    // Perspective P*rigid View: X and Y are orthogonal to each other and
    // to W; the Z row is parallel to W. Orthographic W has zero spatial
    // norm and cannot satisfy this test.
    return perpendicular(0,1) && perpendicular(0,3) &&
           perpendicular(1,3) &&
           std::abs(dot(axes[2],axes[3]))>=length[2]*length[3]*0.999998;
  };
  const bool row=matches(false),column=matches(true);
  if(row==column)return {}; // ambiguous storage is not evidence
  return row ? camera::ClipMatrixConvention::ColumnVector :
               camera::ClipMatrixConvention::RowVector;
}
inline bool ScalarReadsOriginalMatrix(const Blob& shader,RegisterSpan range) {
  if(shader.stage!=Stage::Vertex || range.count!=4 || range.index>252)
    return false;
  const auto reads=shader.scalar_register_reads ?
      *shader.scalar_register_reads : AnalyzeScalarRegisterReads(shader.spirv);
  for(uint32_t i=0;i<4;++i)if(!reads.test(range.index+i))return false;
  return true;
}
// Run 041 rejected the authenticated 35507B65 pass 1. Its source SHA is
// obtained from the original effect ledger, never a transient guest address.
// If neither exact equivalence nor the executable dataflow proves the
// reflected clip rows, retain the strict projection gate.
template<class Effects>
bool AuthorizeScrollProjection(ShaderBank& bank,const Effects& effects,
    const ReflectionBank& reflection) {
  bool verified=false;
  effects.ForEachPair([&](uint32_t effect,uint32_t pass,const Digest& vs,const Digest& ps) {
    if(effect!=0x35507B65u || pass!=1u)return;
    const auto* vertex=bank.Find(vs,Stage::Vertex);
    const auto* reflected=reflection.Find(vs,Stage::Vertex);
    if(!vertex || !bank.Find(ps,Stage::Pixel) || !reflected ||
       reflected->world.index!=7u || reflected->world.count!=4u ||
       reflected->view_projection.index!=11u || reflected->view_projection.count!=4u ||
       !ScalarReadsOriginalMatrix(*vertex,reflected->world) ||
       !ScalarReadsOriginalMatrix(*vertex,reflected->view_projection))return;
    verified=bank.AuthorizeVerifiedWorldViewPosition(vs);
  });
  return verified;
}
// Run 395 rejects FDCBCFAC/1 in real gameplay. Do not authorize from
// the effect ID alone: require the immutable shader, source reflection
// and the same executable position proof used for the scroll pass.
template<class Effects>
bool AuthorizeGameplayProjection395(ShaderBank& bank,const Effects& effects,
    const ReflectionBank& reflection) {
  bool verified=false;
  effects.ForEachPair([&](uint32_t effect,uint32_t pass,const Digest& vs,const Digest& ps) {
    if(effect!=0xFDCBCFACu || pass!=1u)return;
    const auto* vertex=bank.Find(vs,Stage::Vertex);
    const auto* reflected=reflection.Find(vs,Stage::Vertex);
    if(!vertex || !bank.Find(ps,Stage::Pixel) || !reflected ||
       reflected->world.index!=7u || reflected->world.count!=4u ||
       reflected->view_projection.index!=11u || reflected->view_projection.count!=4u ||
       !ScalarReadsOriginalMatrix(*vertex,reflected->world) ||
       !ScalarReadsOriginalMatrix(*vertex,reflected->view_projection))return;
    verified=bank.AuthorizeVerifiedWorldViewPosition(vs) || verified;
  });
  return verified;
}
struct OriginalCatalogProjectionAudit {
  size_t candidates=0,verified=0;
  bool operator==(const OriginalCatalogProjectionAudit&) const noexcept=default;
};
// Audit the complete authenticated effect catalog, rather than waiting for
// a failed frame to name the next shader. The historical c11 ABI is
// retained; other reflected spans require independent instruction-level
// proof that scaling their two rows affects only Position X/Y.
template<class Effects>
OriginalCatalogProjectionAudit AuthorizeOriginalCatalogProjection(
    ShaderBank& bank,const Effects& effects,const ReflectionBank& reflection) {
  OriginalCatalogProjectionAudit result{};
  std::set<Digest> examined;
  effects.ForEachPair([&](uint32_t,uint32_t,const Digest& vs,const Digest& ps) {
    const auto* vertex=bank.Find(vs,Stage::Vertex);
    const auto* reflected=reflection.Find(vs,Stage::Vertex);
    if(!vertex || !bank.Find(ps,Stage::Pixel) || !reflected ||
       !examined.insert(vs).second)return;
    std::array<uint32_t,2> candidates{};
    size_t count=0;
    for(const auto range:{reflected->view_projection,reflected->sky_view_projection})
      if(range.Present() && ScalarReadsOriginalMatrix(*vertex,range))
        candidates[count++]=range.index;
    if(!count)return;
    ++result.candidates;
    // Keep the historically audited ABI unchanged. All other matrices
    // require their own executable proof, not a guessed c11 register.
    const bool historic=reflected->world.index==7u && reflected->world.count==4u &&
        reflected->view_projection.index==11u && reflected->view_projection.count==4u &&
        ScalarReadsOriginalMatrix(*vertex,reflected->world) &&
        ScalarReadsOriginalMatrix(*vertex,reflected->view_projection) &&
        bank.AuthorizeVerifiedWorldViewPosition(vs);
    if(historic || bank.AuthorizeVerifiedClipRows(vs,std::span<const uint32_t>(candidates).first(count)))
      ++result.verified;
  });
  return result;
}
inline bool HasOriginalPixelSpaceProjection(const Blob& vertex,
    const ReflectedShader& reflection,const xdk::OriginalShaderRegisters& captured,
    uint32_t width,uint32_t height) {
  if(!captured.complete_float_banks || reflection.stage!=Stage::Vertex)return false;
  const auto range=reflection.view_projection;
  const auto verified=VerifiedPositionRowBase(vertex);
  if(!range.Present() || !ScalarReadsOriginalMatrix(vertex,range) ||
     (verified && range.index!=*verified))return false;
  std::array<float,16> matrix{};
  for(uint32_t i=0;i<4;++i) {
    const auto reg=xdk::ReadOriginalShaderFloat4(captured,xdk::OriginalShaderStage::Vertex,range.index+i);
    if(!reg)return false;
    std::copy(reg->begin(),reg->end(),matrix.begin()+i*4);
  }
  return camera::IsOriginalPixelSpaceProjection(matrix,width,height,
      verified ? camera::ClipMatrixConvention::ColumnVector :
                                               camera::ClipMatrixConvention::Unknown);
}
struct LivePerspectiveProjection {
  RegisterSpan registers;
  camera::SourceCameraProof proof;
};
inline std::optional<LivePerspectiveProjection> IdentifyLiveScalarProjection(
    const Blob& vertex,const ReflectedShader& reflection,
    const xdk::OriginalShaderRegisters& captured,double guest_aspect) {
  if(!captured.complete_float_banks || reflection.stage!=Stage::Vertex)return {};
  // For the independently fingerprinted World/ViewProj position programs,
  // c11..c14 alone define clip Position. Other reflected matrix names
  // (including a separately read World or Sky alias) cannot make that
  // known output ambiguous or substitute for a corrupt position matrix.
  const auto audited_position=VerifiedPositionRowBase(vertex);
  if(vertex.scalar_verified_world_view_position &&
     (reflection.view_projection.index!=11u || reflection.view_projection.count!=4u))
    return {};
  std::optional<LivePerspectiveProjection> unique;
  // An exact executable Position proof is stronger than the optional
  // CTAB name. B222765B/4 has no reflected ViewProj at all; the audited
  // direct float4 row indices still belong to this immutable shader.
  const std::array<RegisterSpan,2> ranges=audited_position?
      std::array<RegisterSpan,2>{RegisterSpan{*audited_position,4u},RegisterSpan{}}:
      std::array<RegisterSpan,2>{reflection.view_projection,reflection.sky_view_projection};
  for(const auto range:ranges) {
    if(audited_position && (range.index!=*audited_position || range.count!=4u))continue;
    if(!range.Present() || !ScalarReadsOriginalMatrix(vertex,range))continue;
    std::array<float,16> matrix{};
    bool complete=true;
    for(uint32_t i=0;i<4;++i) {
      const auto reg=xdk::ReadOriginalShaderFloat4(captured,xdk::OriginalShaderStage::Vertex,range.index+i);
      if(!reg){complete=false;break;}
      std::copy(reg->begin(),reg->end(),matrix.begin()+i*4);
    }
    if(!complete)continue;
    const bool exact_position=audited_position && range.index==*audited_position;
    auto convention=IdentifyLivePerspectiveStorage(matrix,guest_aspect);
    const bool perspective=convention.has_value() &&
        (!exact_position || *convention==camera::ClipMatrixConvention::ColumnVector);
    if(exact_position) {
      // Real AB492D2F pass 1: each c11..c14 float4 is a row of
      // clip Position, independent of the camera normalization. Apply
      // the same aspect correction to these rows instead of rejecting
      // an authentic planar/non-rigid projection with independent X/Y/W.
      // Keep the exact original depth row, even when it is constant.
      if(!UsableVerifiedPositionMatrix(matrix))continue;
      convention=camera::ClipMatrixConvention::ColumnVector;
    }
    if(!convention)continue;
    if(unique) {
      // Two reflection names may alias exactly the same four source
      // registers. This is one verified matrix, not an ambiguous pair.
      if(unique->registers.index==range.index &&
         unique->registers.count==range.count &&
         unique->proof.convention==*convention)continue;
      return {}; // two distinct live perspective matrices remain ambiguous
    }
    unique=LivePerspectiveProjection{range,{perspective,perspective,true,*convention,exact_position}};
  }
  return unique;
}
inline std::vector<float> AdaptLiveDirectScalarProjection(
    const Blob& vertex,const ReflectedShader& reflection,
    const xdk::OriginalShaderRegisters& captured,double guest_aspect,
    uint32_t width,uint32_t height,uint32_t expected_first,
    camera::ClipMatrixConvention expected_convention) {
  const auto verified=IdentifyLiveScalarProjection(vertex,reflection,captured,guest_aspect);
  if(!verified || verified->registers.index!=expected_first ||
     verified->proof.convention!=expected_convention)
    throw std::invalid_argument("Current original perspective matrix no longer proves native projection");
  std::array<float,16> original{};
  std::copy_n(captured.vertex.begin()+expected_first*4,16,original.begin());
  const auto corrected=camera::AdaptVerifiedMainViewProjection(original,guest_aspect,
      width,height,verified->proof);
  if(!corrected)throw std::invalid_argument("Invalid original live projection");
  std::vector<float> result(captured.vertex.begin(),captured.vertex.end());
  std::copy(corrected->begin(),corrected->end(),result.begin()+expected_first*4);
  return result;
}
} // namespace hulk::eor::aot
