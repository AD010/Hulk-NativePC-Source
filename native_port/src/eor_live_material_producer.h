#pragma once
#include "eor_original_resolved_gamma.h"
// Runtime producer for the scalar Hulk AOT ABI. No original game bytes are
// included here. Each accepted material is proved by the original live XDK
// Draw, its ShaderContainer hashes, exact archive geometry and texture owner.
#include "eor_diligent_aot_backend.h"
#include "eor_rectlist_raster_policy.h"
#include "eor_native_draw_geometry.h"
#include "eor_clip_coverage.h"
#include "eor_runtime_vertex_compaction.h"
#include "eor_runtime_vertex_float.h"
#include "eor_original_linearized_draw.h"
#include "eor_spirv_vertex_float_bits.h"
#include "eor_spirv_point_size.h"
#include "eor_rectlist_post_vs.h"
#include "eor_spirv_rectlist_interface.h"
#include "eor_spirv_clip_position.h"
#include "eor_original_shader_samplers.h"
#include "eor_original_scalar_fetch_signs.h"
#include "eor_spirv_texture_bindings.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstring>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace hulk::eor::gpu {
namespace live {
struct ScalarInput {
  uint32_t location=0,components=0;
  bool uint_bits=false;
};
struct ScalarInterface {
  std::vector<ScalarInput> inputs;
  uint32_t shared_members=0;
  bool supported=true;
  bool has_kill=false;
  uint32_t normal_tangent_float_bits=0;
};
// Reflect the actual scalar SPIR-V interface, not a guessed layout based on
// the ShaderEffects name. A shared member 0 is a source boolean register;
// this producer does not claim to know it until an XDK boolean ABI exists.
inline ScalarInterface InspectScalarInterface(const aot::Blob& shader) {
  ScalarInterface out;
  if(shader.stage==aot::Stage::Pixel &&
     !aot::SupportsOriginalScalarFragmentInterface(shader))out.supported=false;
  struct Type {uint32_t op=0,a=0,b=0;};
  struct Variable {uint32_t type=0,storage=0;};
  std::map<uint32_t,Type> types;
  std::map<uint32_t,Variable> vars;
  std::map<uint32_t,uint32_t> loc,constants;
  std::map<uint32_t,std::string> names;
  std::set<uint32_t> builtins;
  auto words=std::span<const uint32_t>(shader.spirv);
  if(words.size()<5)throw std::invalid_argument("Missing scalar SPIR-V");
  for(size_t i=5;i<words.size();) {
    const auto n=words[i]>>16,op=words[i]&65535u;
    if(!n || n>words.size()-i)throw std::invalid_argument("Malformed scalar SPIR-V");
    const auto* w=words.data()+i;
    if(op==252u)out.has_kill=true;
    if(op==5u && n>=3u) {
      std::string value;
      bool terminated=false;
      for(size_t j=2;j<n && !terminated;++j)
        for(unsigned b=0;b<4;++b) {
          const char c=static_cast<char>((w[j]>>(8*b))&255u);
          if(!c){terminated=true;break;}
          value.push_back(c);
        }
      if(!terminated)throw std::invalid_argument("Unterminated scalar SPIR-V name");
      names.emplace(w[1],std::move(value));
    } else if(op==71u && n>=3u) {
      if(w[2]==30u && n==4u)loc.emplace(w[1],w[3]);
      if(w[2]==11u && n==4u)builtins.insert(w[1]);
    } else if((op==21u || op==23u || op==32u) && n==4u) {
      types.emplace(w[1],Type{op,w[2],w[3]});
    } else if(op==22u && n==3u) {
      types.emplace(w[1],Type{op,w[2],0});
    } else if(op==59u && n>=4u) {
      vars.emplace(w[2],Variable{w[1],w[3]});
    } else if(op==43u && n==4u)constants.emplace(w[2],w[3]);
    i+=n;
  }
  uint32_t shared=0;
  std::set<uint32_t> seen;
  for(const auto& [id,var]:vars) {
    const auto name=names.find(id);
    if(var.storage==2u && name!=names.end() && name->second=="HulkSharedConstants") {
      if(shared)throw std::invalid_argument("Duplicate scalar shared block");
      shared=id;
    }
    // Fragment outputs were validated against the actual main entry
    // interface above. RT1..RT3 are supported by the native MRT pipeline.
    if(shader.stage!=aot::Stage::Vertex || var.storage!=1u)continue;
    if(builtins.contains(id)){out.supported=false;continue;}
    const auto l=loc.find(id);
    if(l==loc.end() || l->second>=16u || !seen.insert(l->second).second ||
       name==names.end() || name->second!="in.var.ATTRIB"+std::to_string(l->second))
      throw std::invalid_argument("Unverified scalar vertex location");
    const auto ptr=types.at(var.type);
    if(ptr.op!=32u || ptr.a!=1u)throw std::invalid_argument("Invalid scalar vertex pointer");
    const auto vector=types.at(ptr.b);
    if(vector.op!=23u || vector.b<1u || vector.b>4u)
      throw std::invalid_argument("Unsupported scalar vertex type");
    const auto scalar=types.at(vector.a);
    const bool bits=scalar.op==21u && scalar.a==32u && scalar.b==0u;
    if(!bits && !(scalar.op==22u && scalar.a==32u))
      throw std::invalid_argument("Unsupported scalar vertex component");
    out.inputs.push_back({l->second,vector.b,bits});
  }
  if(shared) {
    for(size_t i=5;i<words.size();) {
      const auto n=words[i]>>16,op=words[i]&65535u;
      const auto* w=words.data()+i;
      if((op==65u || op==66u) && n>=5u && w[3]==shared) {
        const auto member=constants.find(w[4]);
        if(member==constants.end() || member->second>=5u)out.supported=false;
        else out.shared_members|=1u<<member->second;
      } else if((op==61u && n>=4u && w[3]==shared) ||
                (op==67u && n>=5u && w[3]==shared))
        out.supported=false;
      i+=n;
    }
    if(!out.shared_members)out.supported=false;
  }
  // Boolean member 0 is allowed only when the producer has captured the
  // original XDK boolean register file for this exact Draw.
  if(std::any_of(out.inputs.begin(),out.inputs.end(),[](const auto& input){
      return input.uint_bits && (input.location==1u || input.location==2u);}))
    out.normal_tangent_float_bits=ScalarNormalTangentFloatBitcastMask(words);
  std::sort(out.inputs.begin(),out.inputs.end(),[](auto a,auto b){return a.location<b.location;});
  return out;
}
// One cache belongs to one immutable shader-bank generation. Unlike a
// guest shader object, each Blob address is stable until that bank dies.
// Cache only static SPIR-V reflection, never live registers, texture owners,
// vertex bytes, camera matrices, or Draw authorization.
class ScalarAnalysisCache {
 public:
  struct Analysis {
    ScalarInterface interface;
    std::vector<aot::SpirvImageResource> images;
  };
  const Analysis& Get(const aot::ShaderBank& bank,const aot::Digest& digest,aot::Stage stage) {
    SelectBank(bank);
    const auto* shader=bank.Find(digest,stage);
    if(!shader)throw std::invalid_argument("Original scalar shader absent");
    const auto key=std::pair{digest,stage};
    if(const auto it=entries_.find(key);it!=entries_.end())return it->second;
    Analysis analysis{InspectScalarInterface(*shader),
        *bank.Images(digest,stage)};
    return entries_.emplace(key,std::move(analysis)).first->second;
  }
  // Cache only the immutable original VS/PS interface
  // proof. A failed proof is cached too; neither result grants a live Draw.
  bool HasRectShaderProof(const aot::ShaderBank& bank,const aot::Digest& vs,
      const aot::Digest& ps) {
    SelectBank(bank);
    const auto key=std::pair{vs,ps};
    if(const auto found=rect_proofs_.find(key);found!=rect_proofs_.end())
      return found->second;
    const auto* v=bank.Find(vs,aot::Stage::Vertex);
    const auto* p=bank.Find(ps,aot::Stage::Pixel);
    const bool proven=v && p &&
        aot::ResolveRectSmoothInterface(v->spirv,p->spirv,1u,true,true).has_value();
    // Keep even adversarially many unsupported pair combinations bounded.
    if(rect_proofs_.size()<8192u)rect_proofs_.emplace(key,proven);
    return proven;
  }
 private:
  void SelectBank(const aot::ShaderBank& bank) {
    if(bank_!=&bank) {
      entries_.clear();
      rect_proofs_.clear();
      bank_=&bank;
    }
  }
  const aot::ShaderBank* bank_=nullptr;
  std::map<std::pair<aot::Digest,aot::Stage>,Analysis> entries_;
  std::map<std::pair<aot::Digest,aot::Digest>,bool> rect_proofs_;
};
inline std::optional<uint32_t> SemanticLocation(uint32_t usage,uint32_t index) noexcept {
  if(usage==0u && index==0u)return 0u;
  if(usage==3u && index==0u)return 1u;
  if(usage==6u && index==0u)return 2u;
  if(usage==7u && index==0u)return 3u;
  if(usage==5u && index<4u)return 4u+index;
  if(usage==10u && index==0u)return 8u;
  if(usage==2u && index==0u)return 9u;
  if(usage==1u && index==0u)return 10u;
  if(usage==10u && index==1u)return 11u;
  if(usage==5u && index>=4u && index<7u)return 8u+index;
  // Location 15 has two upstream semantics; never guess which one.
  return {};
}
inline std::vector<Diligent::LayoutElement> OriginalScalarMeshLayout(
    const xdk::RawDraw& call,const model::UploadedNativeMesh& mesh,
    const ScalarInterface& shader) {
  using namespace Diligent;
  if(!shader.supported || !call.vertex_declaration ||
     call.vertex_declaration->streams!=1u ||
     mesh.original_attribute_declarations.size()!=mesh.decoded_attribute_buffers.size()+
         (mesh.original_vertex_ordinal_verified ? 1u : 2u))
    throw std::invalid_argument("Missing exact single-stream scalar mesh declaration");
  std::vector<LayoutElement> output;
  auto byte=[](std::byte b){return std::to_integer<uint32_t>(b);};
  for(const auto& input:shader.inputs) {
    uint32_t offset=0;
    size_t count=0;
    for(size_t slot=0;slot<=mesh.decoded_attribute_buffers.size();++slot) {
      const bool ordinal=mesh.original_vertex_ordinal_verified &&
                         slot+1u==mesh.original_attribute_declarations.size();
      const auto& source=mesh.original_attribute_declarations[slot];
      const auto type=byte(source[0]),usage=byte(source[1]),index=byte(source[2]);
      const auto end=ordinal ? mesh.original_vertex_stride : byte(source[3]);
      const auto location=SemanticLocation(usage,index);
      if(location && *location==input.location) {
        const auto guest=std::find_if(call.vertex_declaration->elements.begin(),
            call.vertex_declaration->elements.end(),[&](const auto& item){
          return item.stream==0u && item.byte_offset==offset &&
                 ((item.original_packed_usage>>16)&255u)==usage &&
                 ((item.original_packed_usage>>8)&255u)==index;
        });
        if(guest==call.vertex_declaration->elements.end())
          throw std::invalid_argument("Live XDK declaration lacks original scalar input");
        // Only equivalently decoded formats. The upstream scalar shader
        // uses asfloat(uint4) for NORMAL/TANGENT when R11G11B10 is off.
        // The decoded float4 allocation already contains those exact bits.
        const auto format=guest->original_packed_type;
        const bool normal=(usage==3u || usage==6u) && type==0x10u && end-offset==4u;
        if(slot==0u) {
          if(input.uint_bits || input.components!=4u || type!=2u ||
             guest->original_packed_type!=0x2a23b9u)
            throw std::invalid_argument("Unsupported original position ABI");
        } else if(ordinal) {
          if(input.uint_bits || type!=0u || usage!=5u || byte(source[3]) || end-offset!=4u ||
             format!=0x2c83a4u)
            throw std::invalid_argument("Original vertex ordinal FLOAT1 declaration mismatch");
        } else if(input.uint_bits) {
          const bool blend_indices=usage==2u && index==0u && type==0x11u &&
              format==0x1a2286u && end-offset==4u;
          if(input.components!=4u && (normal || blend_indices))
            throw std::invalid_argument("Invalid scalar uint4 vertex input");
          if(!(normal && format==0x1a2186u) && !blend_indices)
            throw std::invalid_argument("Original integer vertex attribute type mismatch");
        } else if(!((usage==5u && type==0x2eu && format==0x1a2360u) ||
                    (usage==10u && type==0x10u && guest->original_packed_type==0x182886u) ||
                    (usage==1u && type==0x10u && format==0x1a2086u))) {
          throw std::invalid_argument("Unsupported original float attribute ABI");
        }
        LayoutElement element{input.location,static_cast<uint32_t>(slot),
            slot==0u ? 3u : (ordinal ? 1u : input.components),
            input.uint_bits ? VT_UINT32 : VT_FLOAT32,False};
        element.RelativeOffset=0;
        element.Stride=slot==0u ? 12u : 16u;
        output.push_back(element);
        ++count;
      }
      if(end<=offset || end>mesh.original_vertex_stride)
        throw std::invalid_argument("Invalid archived scalar declaration range");
      offset=end;
    }
    if(count!=1u)throw std::invalid_argument("Ambiguous archive scalar vertex input");
  }
  if(output.empty() || output.front().InputIndex!=0u)
    throw std::invalid_argument("Original scalar vertex position missing");
  return output;
}
inline VerifiedOriginalGraphicsPass OriginalScalarPass(
    const xdk::RawDraw& call,const aot::Digest& vs,const aot::Digest& ps,
    const VerifiedSceneFormat& format,bool point_list=false,bool line_list=false) {
  using namespace Diligent;
  if((point_list && !xdk::IsOriginalRuntimePointDraw(call)) ||
     (line_list && (point_list || !xdk::IsOriginalRuntimeLineDraw(call))))
    throw std::invalid_argument("Unverified original point/line topology");
  if((!call.observed_live_eor_effect_pass && !xdk::IsVerifiedVertexOnlyDraw(call)) ||
     !call.observed_vs_matrices ||
     !call.observed_shader_constants || !call.observed_shader_constants->fixed_graphics_state)
    throw std::invalid_argument("Original scalar material state not captured");
  VerifiedOriginalGraphicsPass pass;
  if(call.observed_live_eor_effect_pass) {
    pass.original_effect_hash=call.observed_live_eor_effect_pass->effect_hash;
    pass.original_pass_index=call.observed_live_eor_effect_pass->pass_index;
  } else pass.original_pass_index=0;
  pass.original_vertex_shader_sha256=vs;pass.original_pixel_shader_sha256=ps;
  pass.original_depth_unbound=!OriginalDrawDepthAttachment(
      format.original_graph,*call.observed_vs_matrices);
  pass.original_color_owner=format.original_graph.active()?call.observed_vs_matrices->original_rt0_guest_object:0u;
  const auto color=format.original_graph.ColorFormat(pass.original_color_owner,format.color);
  auto& state=pass.exact_render_state;
  state.NumRenderTargets=1;
  state.RTVFormats[0]=XenosRenderTargetTextureFormat(
      XenosColorEncodingFromNative(color));
  const auto mask=call.observed_shader_constants->fixed_graphics_state->ReadOriginalXenosRegister(0x2104u);
  const auto count=mask ? OriginalDrawColorAttachmentCount(*call.observed_vs_matrices,*mask) : std::nullopt;
  if(!count)throw std::invalid_argument("Original scalar MRT selection unavailable");
  if(!*count) {
    if(!xdk::MatchesOriginalDetachedDepthDraw(call) || pass.original_depth_unbound)
      throw std::invalid_argument("Original detached depth draw lacks its verified program or DSV");
    pass.original_detached_depth_owner=call.observed_vs_matrices->original_depth_guest_object;
    state.NumRenderTargets=0;
    state.RTVFormats[0]=TEX_FORMAT_UNKNOWN;
  }
  if(*count>1u) {
    const auto mrt=PlanOriginalNativeMrtAttachments(format.original_graph,*call.observed_vs_matrices,*count);
    if(!mrt)throw std::invalid_argument("Original scalar MRT attachment ownership unavailable");
    state.NumRenderTargets=static_cast<Uint8>(mrt->count);
    pass.original_mrt_color_owners=mrt->owners;
    for(uint32_t slot=0;slot<mrt->count;++slot)
      state.RTVFormats[slot]=XenosRenderTargetTextureFormat(
          XenosColorEncodingFromNative(mrt->formats[slot]));
  }
  const auto depth_encoding=format.original_graph.DepthFormat(
      call.observed_vs_matrices->original_depth_guest_object,format.depth);
  state.DSVFormat=pass.original_depth_unbound ? TEX_FORMAT_UNKNOWN :
      depth_encoding==NativeDepthFormat::D24S8 ? TEX_FORMAT_D24_UNORM_S8_UINT :
      depth_encoding==NativeDepthFormat::D24FS8 ? TEX_FORMAT_D32_FLOAT_S8X24_UINT : TEX_FORMAT_UNKNOWN;
  if(!pass.original_depth_unbound && state.DSVFormat==TEX_FORMAT_UNKNOWN)
    throw std::invalid_argument("Original scalar depth attachment unsupported");
  state.PrimitiveTopology=point_list?PRIMITIVE_TOPOLOGY_POINT_LIST:
      line_list?PRIMITIVE_TOPOLOGY_LINE_LIST:PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
  const auto native_samples=format.original_graph.active()?
      PlanOriginalNativePipelineSamples(format.original_graph,*call.observed_vs_matrices,*count):
      std::optional<uint32_t>{0u};
  if(!native_samples)throw std::invalid_argument("Original scalar native attachment grid unavailable");
  const auto derived=DeriveOriginalXdkGraphicsPipelineState(
      *call.observed_shader_constants->fixed_graphics_state,state,xdk::IsOriginalRuntimeRectDraw(call),*native_samples);
  if(!derived)throw std::invalid_argument("Original scalar fixed graphics state unsupported");
  state=*derived;
  if(!pass.original_depth_unbound && depth_encoding==NativeDepthFormat::D24FS8)
    pass.original_depth20e4_mode=state.SmplDesc.Count==1u ? Depth20e4Mode::NearestEven :
        Depth20e4Mode::NearestEvenMSAA;
  const auto& raster=call.observed_vs_matrices->raster;
  pass.original_unit_depth_viewport_verified=raster && raster->min_depth==0.f && raster->max_depth==1.f;
  pass.original_render_state_verified=true;
  return pass;
}
inline std::vector<VerifiedNativeMaterialImage> OriginalScalarVertexImages(
    const xdk::RawDraw& call,const aot::Digest& vs,
    const aot::ShaderBank& bank,const aot::OriginalXdkShaderSamplers& samplers,
    uint32_t model,uint32_t surface,uint32_t effect,uint32_t pass_index,
    DiligentOriginalTextureResidency& residency,const VerifiedSceneFormat& scene,
    ScalarAnalysisCache& cache) {
  if(!bank.Find(vs,aot::Stage::Vertex) || !call.observed_vs_matrices ||
     !call.observed_shader_constants)
    throw std::invalid_argument("Original vertex scalar sampler stages unavailable");
  const auto* declarations=samplers.Find(vs,aot::Stage::Vertex);
  std::vector<VerifiedNativeMaterialImage> out;
  // GPURain samples its occlusion image in VS physical TFETCH 16
  // (logical s0), independently of the fragment-stage s0.
  const auto& vertex_images=cache.Get(bank,vs,aot::Stage::Vertex).images;
  const auto* vertex_policy=call.observed_live_vertex_shader_header &&
      call.observed_live_vertex_shader_header->vertex_sampling ?
      &*call.observed_live_vertex_shader_header->vertex_sampling : nullptr;
  uint8_t vertex_used=0;
  for(const auto& image:vertex_images) {
    const auto slot=aot::DecodeFixedAotImageSlot(image.exact_variable_name);
    if(!slot || slot->slot>=4u || slot->dimension!=1u || image.spirv_dim!=1u ||
       image.image_arrayed || image.image_multisampled || !vertex_policy || vertex_policy->source!=vs)
      throw std::invalid_argument("Unverified original vertex scalar image");
    const auto bit=static_cast<uint8_t>(1u<<slot->slot);
    const auto& captured=*call.observed_shader_constants;
    const auto guest=call.observed_vs_matrices->original_vertex_texture_guest_objects[slot->slot];
    if(!guest || (vertex_used&bit) || !(vertex_policy->sampled_slots&bit) ||
       !(captured.valid_vertex_fetch&bit) || (captured.vertex_fetch[slot->slot][0]&1023u)!=2u)
      throw std::invalid_argument("Original vertex TFETCH slot not captured");
    if(!declarations || std::count_if(declarations->begin(),declarations->end(),[&](const auto& decl){
         return decl.original_sampler_register==slot->slot;
       })!=1)
      throw std::invalid_argument("Original vertex CTAB slot missing");
    const bool resolved=scene.original_graph.HasResolve(guest);
    uint32_t hash=0;
    if(!resolved) {
      const auto& owner=call.original_vertex_texture_owners[slot->slot];
      if(!owner.asset || !owner.wrapper || owner.xdk!=guest || !owner.hash)
        throw std::invalid_argument("Original vertex image owner unavailable");
      hash=owner.hash;
      auto uploaded=residency.Acquire(hash,OriginalTextureColorSpace::Linear,OriginalTextureViewKind::Native2D);
      if(!uploaded || uploaded->original_texture_hash!=hash || !uploaded->SRV())
        throw std::invalid_argument("Original vertex image not resident");
    }
    VerifiedEorSampler binding{model,surface,effect,
      pass_index,hash,slot->slot,OriginalSamplerStage::Vertex,
      image.exact_variable_name,true,true,true,resolved?guest:0u};
    out.push_back({std::move(binding),OriginalTextureColorSpace::Linear,OriginalTextureViewKind::Native2D});
    vertex_used|=bit;
  }
  if(vertex_used!=(vertex_policy?vertex_policy->sampled_slots:0u))
    throw std::invalid_argument("Incomplete original vertex sampler mapping");
  return out;
}
inline std::vector<VerifiedNativeMaterialImage> OriginalScalarImages(
    const xdk::RawDraw& call,const aot::Digest& vs,const aot::Digest& ps,
    const aot::ShaderBank& bank,const aot::OriginalXdkShaderSamplers& samplers,
    uint32_t model,uint32_t surface,uint16_t expected_sampled_mask,
    DiligentOriginalTextureResidency& residency,const VerifiedSceneFormat& scene,
    ScalarAnalysisCache* cached=nullptr,bool allow_runtime_image=false) {
  const auto* v=bank.Find(vs,aot::Stage::Vertex);
  const auto* p=bank.Find(ps,aot::Stage::Pixel);
  if(!v || !p || !call.observed_vs_matrices || !call.observed_shader_constants ||
     !call.observed_live_pixel_shader_header ||
     !call.observed_live_pixel_shader_header->pixel_sampling ||
     !samplers.Find(vs,aot::Stage::Vertex) || !samplers.Find(ps,aot::Stage::Pixel))
    throw std::invalid_argument("Unsupported original scalar sampler stages");
  ScalarAnalysisCache local;
  auto& cache=cached?*cached:local;
  const auto& sampling=*call.observed_live_pixel_shader_header->pixel_sampling;
  if(sampling.source!=ps || sampling.sampled_slots!=expected_sampled_mask)
    throw std::invalid_argument("Original scalar sampler program differs from live material");
  uint16_t used=0;
  auto out=OriginalScalarVertexImages(call,vs,bank,samplers,model,surface,
      call.observed_live_eor_effect_pass->effect_hash,
      call.observed_live_eor_effect_pass->pass_index,residency,scene,cache);
  for(const auto& image:cache.Get(bank,ps,aot::Stage::Pixel).images) {
    const auto slot=aot::DecodeFixedAotImageSlot(image.exact_variable_name);
    if(!slot || slot->slot>=16u || slot->dimension==2u || slot->dimension>3u || image.spirv_dim!=slot->dimension ||
       image.image_arrayed || image.image_multisampled)
      throw std::invalid_argument("Unsupported original scalar image dimension");
    const auto bit=static_cast<uint16_t>(1u<<slot->slot);
    const auto& captured=*call.observed_shader_constants;
    if((used&bit) || !(sampling.sampled_slots&bit) || !(captured.valid_pixel_fetch&bit) ||
       !call.observed_vs_matrices->original_texture_guest_objects[slot->slot])
      throw std::invalid_argument("Unverified scalar live XDK texture slot");
    const auto& declarations=*samplers.Find(ps,aot::Stage::Pixel);
    if(std::count_if(declarations.begin(),declarations.end(),[&](const auto& decl){
         return decl.original_sampler_register==slot->slot;
       })!=1)
      throw std::invalid_argument("Original scalar CTAB slot missing");
    // Gamma conversion is independent of signed FP16 storage. The
    // signed archive case must additionally prove an actual float SRV.
    const auto& fetch=captured.pixel_fetch[slot->slot];
    const auto signs=fetch[0]&1023u;
    const bool signed_expanded=IsOriginalSignedExpandedFloat2D(fetch);
    if(signs!=2u && signs!=254u && !signed_expanded)
      throw std::invalid_argument("Unsupported original scalar color space");
    const auto guest=call.observed_vs_matrices->original_texture_guest_objects[slot->slot];
    if(scene.original_graph.HasResolve(guest)) {
      const bool gamma_resolve=scene.original_graph.HasGammaColorResolve(guest);
      if(slot->dimension!=1u ||
         !OriginalResolvedFetchColorSpaceSupported(gamma_resolve,fetch[0]))
        throw std::invalid_argument("Original resolved image format and live TFETCH sign disagree");
      VerifiedEorSampler binding{model,surface,call.observed_live_eor_effect_pass->effect_hash,
        call.observed_live_eor_effect_pass->pass_index,0u,slot->slot,OriginalSamplerStage::Pixel,
        image.exact_variable_name,true,true,true,guest};
      out.push_back({std::move(binding),OriginalTextureColorSpace::Linear,OriginalTextureViewKind::Native2D});
      used|=bit;
      continue;
    }
    const auto hash=call.original_pixel_texture_keys[slot->slot];
    const auto view=slot->dimension==3u ? OriginalTextureViewKind::NativeCube :
                   slot->dimension==0u ? OriginalTextureViewKind::Native1D :
                                         OriginalTextureViewKind::Native2D;
    if(signed_expanded && (!hash || view!=OriginalTextureViewKind::Native2D))
      throw std::invalid_argument("Signed original expanded float requires archive 2D identity");
    if(!hash) {
      const bool runtime_view=view==OriginalTextureViewKind::Native2D ||
          (view==OriginalTextureViewKind::Native1D && xdk::IsOriginalRuntime1DRow(fetch));
      if(!allow_runtime_image || !runtime_view ||
         !xdk::HasCapturedRuntimePixelImage(call,slot->slot))
        throw std::invalid_argument("Original sampled image has neither archive identity nor verified runtime pixels");
      VerifiedEorSampler binding{model,surface,call.observed_live_eor_effect_pass->effect_hash,
        call.observed_live_eor_effect_pass->pass_index,0u,slot->slot,OriginalSamplerStage::Pixel,
        image.exact_variable_name,true,true,true};
      binding.original_runtime_material=true;
      binding.original_runtime_texture_guest_object=guest;
      out.push_back({std::move(binding),OriginalTextureColorSpace::Linear,view,
                     call.original_runtime_pixel_images[slot->slot]});
      used|=bit;
      continue;
    }
    auto uploaded=residency.Acquire(hash,OriginalTextureColorSpace::Linear,view);
    if(!uploaded || uploaded->original_texture_hash!=hash || !uploaded->SRV())
      throw std::invalid_argument("Original scalar mip chain not resident");
    if(signed_expanded &&
       (!uploaded->host_texture || uploaded->original_runtime_texture_guest_object ||
        uploaded->view_kind!=OriginalTextureViewKind::Native2D ||
        uploaded->host_texture->GetDesc().Format!=Diligent::TEX_FORMAT_RGBA16_FLOAT))
      throw std::invalid_argument("Signed original expanded float archive SRV differs");
    VerifiedEorSampler binding{model,surface,call.observed_live_eor_effect_pass->effect_hash,
      call.observed_live_eor_effect_pass->pass_index,hash,slot->slot,OriginalSamplerStage::Pixel,
      image.exact_variable_name,true,true,true};
    out.push_back({std::move(binding),OriginalTextureColorSpace::Linear,view});
    used|=bit;
  }
  if(used!=sampling.sampled_slots)
    throw std::invalid_argument("Incomplete original scalar sampler mapping");
  return out;
}
struct ProducedWorldMaterial {
  VerifiedNativeMaterialPass material;
  aot::BoundIndexedDraw draw;
};
// DrawVertices and DrawIndexedVertices use the same verified archive
// mesh. For nonindexed lists/strips, locate a host triangle-index window
// whose effective vertex sequence equals EVERY original source vertex.
inline std::optional<LinearizedOriginalDraw> FindOriginalLinearizedDraw(
    const xdk::VerticesXdkCall& original,const native::ExactOriginalGuestMesh& exact,
    const model::UploadedNativeMesh& mesh) {
  const auto count=xdk::VerifiedTriangleListCount(original.primitive,original.vertex_count);
  const int64_t first=int64_t(original.start_vertex)-exact.guest_first_vertex;
  if(!count || first<0 || uint64_t(first)+original.vertex_count>mesh.vertex_count ||
     mesh.host_indices.size()!=mesh.index_count || *count>mesh.index_count)return {};
  return FindOriginalLinearizedIndexWindow(mesh.host_indices,original.primitive,
      original.vertex_count,static_cast<uint32_t>(first));
}
inline ProducedWorldMaterial ProduceOriginalWorldMaterial(
    const xdk::Frame& source,uint32_t ordinal,
    std::span<const model::UploadedOriginalModel* const> residents,native::FrameMeshLookup& mesh_lookup,
    const aot::ShaderBank& bank,const aot::EffectCatalog& effects,
    const aot::OriginalVirtualShaderIdentity& identities,
    const aot::OriginalXdkShaderSamplers& samplers,const VerifiedSceneFormat& format,
    DiligentOriginalTextureResidency& residency,ScalarAnalysisCache* cached=nullptr) {
  const auto& call=source.calls.at(ordinal);
  const uint64_t frame=source.sequence;
  const auto indexed=xdk::DecodeOriginalIndexedXdkCall(call);
  const auto vertices=xdk::DecodeOriginalVerticesXdkCall(call);
  if((!indexed && !vertices) || (indexed && indexed->primitive!=4u) ||
     (vertices && !xdk::VerifiedTriangleListCount(vertices->primitive,vertices->vertex_count)) ||
     !call.captured_vertex_bindings ||
     !call.vertex_declaration || !call.observed_vs_matrices ||
     !call.observed_live_vertex_shader_header || !call.observed_live_pixel_shader_header ||
     !call.observed_live_eor_effect_pass || !call.original_engine_shader_method ||
     !xdk::ValidOriginalEorSourceRenderItem(call) || !xdk::ValidOriginalDecalGeometryBinding(call) ||
     !xdk::ValidOriginalDecalItemMaterialBinding(call) || !xdk::ValidOriginalShaderPassStageBinding(call) ||
     !xdk::ValidOriginalShaderPassSamplerStateAtDraw(call))
    throw std::invalid_argument("Original indexed engine Draw not fully captured");
  const auto& live=*call.observed_vs_matrices;
  const auto& method=*call.original_engine_shader_method;
  if(!method.original_shader_method_vtable_verified ||
     !call.observed_live_pixel_shader_header->pixel_sampling ||
     !xdk::HasOriginalLiveSampledPixelSlots(call,
         call.observed_live_pixel_shader_header->pixel_sampling->sampled_slots))
    throw std::invalid_argument("Original indexed engine sampled material bindings not captured");
  const auto vs=aot::ResolveOriginalLiveXdkShaderSource(identities,
      *call.observed_live_vertex_shader_header,live.original_vs_guest_object,
      aot::Stage::Vertex,frame,ordinal);
  const auto ps=aot::ResolveOriginalLiveXdkShaderSource(identities,
      *call.observed_live_pixel_shader_header,live.original_ps_guest_object,
      aot::Stage::Pixel,frame,ordinal);
  const auto effect=*call.observed_live_eor_effect_pass;
  if(!vs || !ps || !effects.HasPair(effect.effect_hash,effect.pass_index,*vs,*ps))
    throw std::invalid_argument("Original indexed ShaderEffects identity mismatch");
  const auto* vertex=bank.Find(*vs,aot::Stage::Vertex);
  const auto* pixel=bank.Find(*ps,aot::Stage::Pixel);
  if(!vertex || !pixel)throw std::invalid_argument("Original indexed AOT pair missing");
  ScalarAnalysisCache local;
  auto& cache=cached?*cached:local;
  const auto& vertex_interface=cache.Get(bank,*vs,aot::Stage::Vertex).interface;
  const auto& pixel_interface=cache.Get(bank,*ps,aot::Stage::Pixel).interface;
  if(((vertex_interface.shared_members|pixel_interface.shared_members)&1u) &&
     (!call.observed_shader_constants || !xdk::PackOriginalScalarBooleans(*call.observed_shader_constants)))
    throw std::invalid_argument("Missing original boolean register file");
  if(!vertex_interface.supported || !pixel_interface.supported)
    throw std::invalid_argument("Unsupported original shared constants or fragment interface");
  const auto exact=mesh_lookup.Find(call);
  if(!exact)throw std::invalid_argument("Original indexed VB/IB has no unique archived mesh");
  const model::UploadedOriginalModel* owner=nullptr;
  const model::UploadedNativeMesh* mesh=nullptr;
  for(const auto* model:residents)if(model && model->original_resource_hash==exact->model_hash) {
    if(owner)throw std::invalid_argument("Ambiguous original model owner");
    owner=model;
    for(const auto& candidate:model->meshes.meshes())
      if(candidate.original_header_offset==exact->mesh_header_offset)mesh=&candidate;
  }
  if(!owner || !mesh)throw std::invalid_argument("Exact original GPU mesh not resident");
  const auto sampling=call.observed_live_pixel_shader_header->pixel_sampling;
  if(!sampling || !sampling->sampled_slots)
    throw std::invalid_argument("Untextured surface requires original engine material ID");
  uint16_t archive_mask=sampling->sampled_slots;
  for(uint32_t slot=0;slot<16;++slot)
    if(format.original_graph.HasResolve(live.original_texture_guest_objects[slot]))
      archive_mask&=static_cast<uint16_t>(~(1u<<slot));
  const auto surface=native::IdentifyLiveOriginalXdkMaterialSurface(*owner,call,archive_mask);
  if(!surface || *surface>=owner->original_surface_candidates.size())
    throw std::invalid_argument("Original material surface is ambiguous");
  LinearizedOriginalDraw host_draw;
  if(indexed) {
    const int64_t base=int64_t(indexed->base_vertex)-exact->guest_first_vertex;
    if(base<INT32_MIN || base>INT32_MAX || indexed->first_index<exact->guest_first_index)
      throw std::invalid_argument("Original indexed host rebase outside signed range");
    host_draw={indexed->first_index-exact->guest_first_index,indexed->index_count,
               static_cast<int32_t>(base)};
  } else {
    const auto linear=FindOriginalLinearizedDraw(*vertices,*exact,*mesh);
    if(!linear)throw std::invalid_argument("Original DrawVertices triangle sequence not resident");
    host_draw=*linear;
  }
  ProducedWorldMaterial out;
  auto& pass=out.material.original_pipeline;
  pass=OriginalScalarPass(call,*vs,*ps,format);
  pass.exact_host_input_layout=OriginalScalarMeshLayout(call,*mesh,vertex_interface);
  pass.original_host_vertex_layout_verified=true;
  pass.original_scalar_alpha_test_verified=pixel_interface.has_kill &&
      (pixel_interface.shared_members&24u)==24u;
  const auto alpha=ResolveOriginalScalarAlpha(*call.observed_shader_constants->fixed_graphics_state);
  if(!alpha || (alpha->flags && !pass.original_scalar_alpha_test_verified))
    throw std::invalid_argument("Original scalar alpha-test shader unsupported");
  out.material.original_model_hash=owner->original_resource_hash;
  out.material.original_surface_ordinal=*surface;
  out.material.original_images=OriginalScalarImages(call,*vs,*ps,bank,samplers,
      owner->original_resource_hash,*surface,sampling->sampled_slots,residency,format,&cache);
  for(const auto& image:out.material.original_images) {
    const auto slot=image.original_binding.original_fetch_register;
    if(image.original_binding.stage==OriginalSamplerStage::Pixel &&
       (call.observed_shader_constants->pixel_fetch[slot][0]&1023u)==254u)
      pass.original_xenos_gamma_component_mask|=
          uint64_t{OriginalXenosGammaComponentMask(
              call.observed_shader_constants->pixel_fetch[slot][0])}<<(slot*4u);
  }
  pass.material_pass_verified=true;
  native::VerifiedDrawSource d;
  d.original_model_hash=owner->original_resource_hash;
  d.original_mesh_header_offset=mesh->original_header_offset;
  d.original_surface_ordinal=*surface;
  d.original_surface_name=owner->original_surface_candidates[*surface].original_material_name;
  d.original_effect_hash=effect.effect_hash;d.original_pass_index=effect.pass_index;
  d.vertex_source_sha256=*vs;d.pixel_source_sha256=*ps;
  d.vertex_shader_id=live.original_vs_guest_object;d.pixel_shader_id=live.original_ps_guest_object;
  d.first_index=host_draw.first;
  d.index_count=host_draw.count;d.host_base_vertex=host_draw.base;
  d.original_linear_draw_verified=vertices.has_value();
  d.original_frame_sequence=frame;d.original_call_ordinal=ordinal;
  d.original_vs_matrices=live;d.original_shader_constants=call.observed_shader_constants;
  d.original_live_vertex_shader_header=call.observed_live_vertex_shader_header;
  d.original_live_pixel_shader_header=call.observed_live_pixel_shader_header;
  d.engine_draw_verified=d.mesh_material_verified=d.host_vertex_layout_verified=d.render_state_verified=true;
  for(const auto& image:out.material.original_images)d.original_sampler_slots.push_back(image.original_binding);
  // Archive bytes identified the resident mesh and the live setter identified
  // its surface. Scope this witness to the actual Draw before binding it.
  native::VerifiedXdkResourceWitness witness;
  witness.original_resources=native::ResourcesAtDraw(live);
  witness.original_source_engine_shader_method=method;
  witness.source_verified_texture_slot_mask=sampling->sampled_slots;
  witness.original_xdk_texture_slot_mapping_verified=true;
  witness.source_verified_vertex_stream_slot_mask=call.vertex_declaration->streams;
  witness.original_xdk_vertex_stream_slot_mapping_verified=true;
  witness.original_guest_resource_to_material_mapping_verified=true;
  if(indexed) {
    witness.original_source_submission=native::VerifiedXdkIndexedSubmission{
        *indexed,std::move(d),true,true,true};
  } else {
    const auto local_first=int64_t(vertices->start_vertex)-exact->guest_first_vertex;
    witness.original_source_submission=native::VerifiedXdkVerticesSubmission{
        *vertices,std::move(d),static_cast<uint32_t>(local_first),true,true,true};
  }
  out.draw=native::BindVerifiedArchiveDrawAtCall(source,ordinal,witness,*owner,mesh_lookup,effects);
  return out;
}

inline std::optional<model::VerifiedAttributeLayout> RuntimeAttribute(
    const xdk::UsaVertexElement& e) noexcept {
  using E=model::AttributeEncoding;
  uint8_t n=0; E encoding=E::BigFloat32;
  switch(e.original_packed_type) {
    case 0x2c83a4u:n=1;break;
    case 0x2c23a5u:n=2;break;
    case 0x2a23b9u:n=3;break;
    case 0x1a23a6u:n=4;break;
    case 0x182886u:n=4;encoding=E::BigArgb8;break;
    case 0x1a2286u:
      n=4;
      encoding=((e.original_packed_usage>>16)&255u)==2u &&
               ((e.original_packed_usage>>8)&255u)==0u ? E::XdkBlendIndicesUInt8x4 : E::UInt8;
      break;
    case 0x1a2086u:n=4;encoding=E::UNorm8;break;
    case 0x1a2186u:n=4;encoding=E::SNorm8;break;
    case 0x2c2359u:n=2;encoding=E::BigSInt16;break;
    case 0x1a235au:n=4;encoding=E::BigSInt16;break;
    case 0x2a2287u:n=3;encoding=E::BigUInt10_10_10;break;
    case 0x2a2187u:n=3;encoding=E::BigSNorm10_10_10;break;
    case 0x2c2159u:n=2;encoding=E::BigSNorm16;break;
    case 0x1a215au:n=4;encoding=E::BigSNorm16;break;
    case 0x2c2059u:n=2;encoding=E::BigUNorm16;break;
    case 0x1a205au:n=4;encoding=E::BigUNorm16;break;
    case 0x2c235fu:n=2;encoding=E::BigFloat16;break;
    case 0x1a2360u:n=4;encoding=E::BigFloat16;break;
    default:return {};
  }
  return model::VerifiedAttributeLayout{e.byte_offset,n,encoding};
}
// Rebuild the exact effective vertex sequence of an ordinary buffered XDK
// Draw. No archive model is required for a transient or deformed stream.
inline DecodedRuntimeGeometry DecodeOriginalRuntimeGeometry(
    const xdk::RawDraw& call,const ScalarInterface& shader) {
  const auto immediate=xdk::DecodeOriginalRuntimeInlineVertices(call);
  const auto* declaration=immediate ? &call.inline_vertices->declaration :
      (call.captured_vertex_bindings && call.vertex_declaration ? &*call.vertex_declaration : nullptr);
  if(!declaration || !shader.supported || shader.inputs.empty() || shader.inputs.front().location!=0u)
    throw std::invalid_argument("Missing transient vertex declaration");
  auto indexed=xdk::DecodeOriginalIndexedXdkCall(call);
  auto vertices=xdk::DecodeOriginalRuntimeVertices(call);
  if(!indexed && !vertices)throw std::invalid_argument("Unsupported transient Draw kind");
  const uint32_t primitive=indexed?indexed->primitive:vertices->primitive;
  const uint32_t count=indexed?indexed->index_count:vertices->vertex_count;
  const auto index_count=xdk::VerifiedRuntimeIndexCount(call,primitive,count);
  if(!index_count || count>1048576u || *index_count>3145728u)
    throw std::invalid_argument("Unsupported transient topology or draw size");
  std::vector<uint32_t> sequence,owners;
  if(indexed) {
    if(!xdk::HasRequiredReplayIndexPayload(call))
      throw std::invalid_argument("Unverified transient index buffer");
    sequence.reserve(count);
    for(uint32_t i=0;i<count;++i) {
      if(uint64_t(indexed->first_index)+i>UINT32_MAX)
        throw std::invalid_argument("Transient index offset overflow");
      const auto value=call.index_binding->Read(call.source_ib->bytes,indexed->first_index+i);
      if(!value)throw std::invalid_argument("Transient index outside source allocation");
      const int64_t effective=int64_t(*value)+indexed->base_vertex;
      if(effective<0 || effective>UINT32_MAX)
        throw std::invalid_argument("Transient effective vertex outside range");
      sequence.push_back(static_cast<uint32_t>(effective));
    }
    owners=CompactRuntimeIndices(sequence);
  } else owners=LinearRuntimeIndices(vertices->start_vertex,count,sequence);
  DecodedRuntimeGeometry out;out.vertex_count=static_cast<uint32_t>(owners.size());
  out.point_list=xdk::IsOriginalRuntimePointDraw(call);
  out.line_list=xdk::IsOriginalRuntimeLineDraw(call);
  out.rect_list=xdk::IsOriginalRuntimeRectDraw(call);
  if(out.point_list || out.rect_list || primitive==xdk::kOriginalTriangleList)
    out.indices=std::move(sequence);
  else {
    out.indices.reserve(*index_count);
    for(uint32_t i=0;i<*index_count;++i) {
      const auto position=out.line_list?xdk::OriginalLineListSourcePosition(primitive,i):
          xdk::OriginalTriangleListSourcePosition(primitive,i);
      if(position>=sequence.size())throw std::logic_error("Transient topology outside source sequence");
      out.indices.push_back(sequence[position]);
    }
  }
  if(out.indices.size()!=*index_count)throw std::logic_error("Transient index count mismatch");
  struct DecodingStream {
    std::shared_ptr<const xdk::OriginalGuestBufferBytes> source;
    std::vector<std::byte> gathered;
    std::span<const std::byte> view;
  };
  std::map<uint32_t,DecodingStream> streams;
  for(const auto& input:shader.inputs) {
    const xdk::UsaVertexElement* element=nullptr;
    for(const auto& e:declaration->elements) {
      const auto loc=SemanticLocation((e.original_packed_usage>>16)&255u,
                                     (e.original_packed_usage>>8)&255u);
      if(loc && *loc==input.location) {
        if(element)throw std::invalid_argument("Duplicate transient input");
        element=&e;
      }
    }
    if(!element || element->stream>=16u)
      throw std::invalid_argument("Transient shader input has no declaration");
    const auto slot=element->stream;
    // Inline data is not the stale VB0 binding. Use its own exact
    // allocation and stride, without creating a fictitious guest VB.
    std::shared_ptr<const xdk::OriginalGuestBufferBytes> bytes;
    uint32_t offset=0,length=0,stride=0;
    if(immediate) {
      if(slot!=0u)throw std::invalid_argument("Unexpected immediate vertex stream");
      bytes=call.inline_vertices->payload;length=bytes->guest_size;stride=call.inline_vertices->stride;
    } else {
      const auto& binding=call.vertex_bindings[slot];
      bytes=call.source_vertex_streams[slot];
      if(!bytes && slot==0u)bytes=call.source_vb0;
      // A matching allocation snapshot is insufficient if this shader
      // input's stream is no longer owned by the live XDK device slot.
      if(!binding || !bytes || !xdk::HasOriginalReplayVertexStream(call,slot))
        throw std::invalid_argument("Unverified transient stream binding");
      offset=binding->offset;length=binding->length;stride=binding->stride;
    }
    if(!stride || stride>192u || stride%4u || (uint64_t(owners.back())+1u)*stride>length)
      throw std::invalid_argument("Transient vertex window outside source allocation");
    const auto format=RuntimeAttribute(*element);
    if(!format || (input.uint_bits && input.location!=1u &&
        input.location!=2u && input.location!=9u) ||
       (input.location==9u && (!input.uint_bits ||
          format->encoding!=model::AttributeEncoding::XdkBlendIndicesUInt8x4)))
      throw std::invalid_argument("Unsupported transient scalar vertex format");
    if(input.uint_bits && input.location!=9u && !VerifiedRuntimeNormalTangentBits(
        input.location,input.components,element->original_packed_type,format->components,
        (shader.normal_tangent_float_bits&(1u<<input.location))!=0u))
      throw std::invalid_argument(
          "Unverified transient normal/tangent bit representation: location="+
          std::to_string(input.location)+" shader_components="+std::to_string(input.components)+
          " packed_type="+std::to_string(element->original_packed_type)+
          " source_components="+std::to_string(format->components)+
          " stream="+std::to_string(element->stream)+
          " byte_offset="+std::to_string(element->byte_offset)+
          " stride="+std::to_string(stride)+
          " original_usage="+std::to_string(element->original_packed_usage)+
          " shader_float_bitcast="+std::to_string(
              (shader.normal_tangent_float_bits&(1u<<input.location))!=0u));
    auto [it,inserted]=streams.try_emplace(slot);
    if(inserted) {
      auto& stream=it->second;
      stream.source=bytes;
      if(const auto dense=ContiguousRuntimeVertexBytes(bytes->bytes,offset,length,stride,owners))
        stream.view=*dense;
      else {
        stream.gathered=GatherRuntimeVertexBytes(bytes->bytes,offset,length,stride,owners);
        stream.view=stream.gathered;
      }
    }
    auto values=model::DecodeRuntimeAttributeBytes(it->second.view,stride,out.vertex_count,*format);
    if(format->components<4u)for(auto& v:values)v[3]=1.f;
    out.attributes.emplace_back();out.integer_attributes.emplace_back();
    if(input.location==9u) {
      auto& ints=out.integer_attributes.back();ints.reserve(values.size());
      for(const auto& v:values)ints.push_back({uint32_t(v[0]),uint32_t(v[1]),uint32_t(v[2]),uint32_t(v[3])});
    } else {
      // Store the original IEEE float4 bytes. VK_FORMAT_R32G32B32A32_UINT
      // reads those SAME bytes for the original scalar asfloat input.
      // Do not send these bits through the 0..255 bone-index uploader.
      out.attributes.back()=std::move(values);
    }
    Diligent::LayoutElement layout{input.location,static_cast<uint32_t>(out.layout.size()),4,
        input.uint_bits?Diligent::VT_UINT32:Diligent::VT_FLOAT32,Diligent::False};
    layout.RelativeOffset=0;layout.Stride=16;out.layout.push_back(layout);
  }
  return out;
}
// Two triangles with all four exact clip corners and a shared diagonal.
// This is a conservative geometric coverage proof for full-output post.
inline bool CoversOriginalClipQuad(const DecodedRuntimeGeometry& g) noexcept {
  if(g.point_list || g.line_list || g.rect_list || g.indices.size()!=6 || g.attributes.empty() || g.layout.empty() ||
     g.layout.front().InputIndex!=0 || g.attributes.front().size()!=g.vertex_count)return false;
  unsigned masks[2]{};
  for(size_t i=0;i<6;++i) {
    if(g.indices[i]>=g.vertex_count)return false;
    const auto& v=g.attributes.front()[g.indices[i]];
    if(!std::isfinite(v[2]) || !std::isfinite(v[3]) || v[3]<=0 ||
       (v[0]!=v[3] && v[0]!=-v[3]) || (v[1]!=v[3] && v[1]!=-v[3]))return false;
    const unsigned corner=(v[0]>0?1u:0u)|(v[1]>0?2u:0u);
    if(masks[i/3]&(1u<<corner))return false;
    masks[i/3]|=1u<<corner;
  }
  const auto shared=masks[0]&masks[1];
  return (masks[0]|masks[1])==15u && (shared==9u || shared==6u);
}
// Preserve the original two-triangle proof and recognize the canonical
// single-triangle full-output pass only from decoded clip coordinates.
inline bool CoversOriginalFullscreenGeometry(const DecodedRuntimeGeometry& g,
    bool rect_uniform_depth_proven=false) noexcept {
  // Live float fetches may carry IEEE special values, but they cannot
  // authorize an initialization proof that relies on shader execution.
  // Check only candidate screen primitives, not the entire world mesh.
  if(g.vertex_count>6u || g.indices.size()>6u)return false;
  for(const auto& slot:g.attributes)
    for(const auto& vertex:slot)
      for(const float lane:vertex)
        if(!model::OriginalVertexFloatFinite(std::bit_cast<uint32_t>(lane)))return false;
  // A genuine admitted RECTLIST has three inputs, not a CPU-expanded
  // six-index quad. Its geometry stage emits the fourth corner. Coverage
  // also requires the separate static VS depth and smooth interface proof.
  if(g.rect_list)return rect_uniform_depth_proven && !g.point_list && !g.line_list &&
      !g.attributes.empty() && !g.layout.empty() && g.layout.front().InputIndex==0u &&
      g.attributes.front().size()==g.vertex_count &&
      native::CoversOriginalFullscreenRectList(g.attributes.front(),g.indices);
  if(CoversOriginalClipQuad(g))return true;
  return !g.point_list && !g.line_list && !g.rect_list && !g.attributes.empty() && !g.layout.empty() &&
      g.layout.front().InputIndex==0 && g.attributes.front().size()==g.vertex_count &&
      (native::CoversOriginalFullscreenTriangle(g.attributes.front(),g.indices) ||
       native::CoversOriginalFullscreenRectangle(g.attributes.front(),g.indices));
}
struct ProducedRuntimeMaterial {
  VerifiedNativeMaterialPass material;
  DecodedRuntimeGeometry geometry;
};
inline ProducedRuntimeMaterial ProduceOriginalVertexOnlyMaterial(
    const xdk::RawDraw& call,uint64_t frame,uint32_t ordinal,const aot::ShaderBank& bank,
    std::shared_ptr<const aot::OriginalVirtualShaderIdentity> identities,
    const VerifiedSceneFormat& format,ScalarAnalysisCache& cache,
    const aot::OriginalXdkShaderSamplers& samplers,DiligentOriginalTextureResidency& residency) {
  if(!identities || !xdk::MatchesOriginalVertexOnlyFixedState(call) ||
     !call.observed_shader_constants || !call.observed_shader_constants->fixed_graphics_state ||
     (!xdk::DecodeOriginalRuntimeInlineVertices(call) &&
      (!call.captured_vertex_bindings || !call.vertex_declaration)))
    throw std::invalid_argument("Original vertex-only geometry or registers unavailable");
  const auto& live=*call.observed_vs_matrices;
  const auto& fixed=*call.observed_shader_constants->fixed_graphics_state;
  const auto mask=fixed.ReadOriginalXenosRegister(0x2104u);
  const auto depth=fixed.ReadOriginalXenosRegister(0x2200u);
  const auto color=fixed.ReadOriginalXenosRegister(0x2202u);
  if(!mask || !depth || !color ||
     xdk::ClassifyOriginalPixelStage(live.original_vs_guest_object,live.original_ps_guest_object,
       live.original_depth_guest_object,*mask,*depth,*color)!=call.original_pixel_stage)
    throw std::invalid_argument("Original vertex-only fixed-state proof changed");
  const auto vs=aot::ResolveOriginalLiveXdkShaderSource(*identities,*call.observed_live_vertex_shader_header,
      live.original_vs_guest_object,aot::Stage::Vertex,frame,ordinal);
  if(!vs)throw std::invalid_argument("Original depth VS identity unavailable");
  const auto& analysis=cache.Get(bank,*vs,aot::Stage::Vertex);
  if(!analysis.interface.supported ||
     ((analysis.interface.shared_members&1u) && !xdk::PackOriginalScalarBooleans(*call.observed_shader_constants)))
    throw std::invalid_argument("Original depth VS ABI unsupported");
  ProducedRuntimeMaterial out;
  out.geometry=DecodeOriginalRuntimeGeometry(call,analysis.interface);
  auto& material=out.material;
  material.original_model_hash=live.original_guest_device;material.original_surface_ordinal=ordinal;
  auto& pass=material.original_pipeline;
  pass=OriginalScalarPass(call,*vs,aot::Digest{},format,out.geometry.point_list,out.geometry.line_list);
  if(out.geometry.rect_list) {
    const auto* program=bank.Find(*vs,aot::Stage::Vertex);
    if(!program || !aot::ResolveRectVertexOnlyInterface(program->spirv) ||
       !native::ValidOriginalRectListIndices(out.geometry.vertex_count,out.geometry.indices) ||
       pass.exact_render_state.RasterizerDesc.FillMode!=Diligent::FILL_MODE_SOLID)
      throw std::invalid_argument("Original vertex-only RECTLIST shader or raster proof unsupported");
    pass.original_rect_list=true;
  }
  pass.exact_host_input_layout=out.geometry.layout;
  pass.original_host_vertex_layout_verified=true;
  pass.original_runtime_draw_verified=true;pass.original_runtime_frame=frame;
  pass.original_direct_xdk_runtime=true;
  material.original_images=OriginalScalarVertexImages(call,*vs,bank,samplers,
      material.original_model_hash,ordinal,0u,0u,residency,format,cache);
  std::vector<VerifiedEorSampler> bindings;
  for(auto& image:material.original_images) {
    image.original_binding.original_runtime_material=true;
    bindings.push_back(image.original_binding);
  }
  if(!aot::ProvesOriginalVertexOnlyTextureBindings(call,bindings,
       material.original_model_hash,ordinal,*vs))
    throw std::invalid_argument("Original depth VS texture ownership unavailable");
  pass.material_pass_verified=true;
  pass.original_vertex_only=std::make_shared<const OriginalVertexOnlyPipelineSource>(
      OriginalVertexOnlyPipelineSource{std::move(identities),*call.observed_live_vertex_shader_header,
        live,fixed,frame,ordinal});
  return out;
}
inline ProducedRuntimeMaterial ProduceOriginalRuntimeMaterial(
    const xdk::RawDraw& call,uint64_t frame,uint32_t ordinal,
    const aot::ShaderBank& bank,const aot::EffectCatalog& effects,
    const aot::OriginalVirtualShaderIdentity& identities,
    const aot::OriginalXdkShaderSamplers& samplers,const VerifiedSceneFormat& format,
    DiligentOriginalTextureResidency& residency,ScalarAnalysisCache* cached=nullptr) {
  if(!call.observed_vs_matrices || !call.observed_shader_constants ||
     !call.observed_live_vertex_shader_header || !call.observed_live_pixel_shader_header ||
     !call.observed_live_eor_effect_pass ||
     !xdk::ValidOriginalEorSourceRenderItem(call) || !xdk::ValidOriginalDecalGeometryBinding(call) ||
     !xdk::ValidOriginalDecalItemMaterialBinding(call) || !xdk::ValidOriginalShaderPassStageBinding(call) ||
     !xdk::ValidOriginalShaderPassSamplerStateAtDraw(call))
    throw std::invalid_argument("Transient engine Draw is not source proven");
  const auto& method=call.original_engine_shader_method;
  const auto& live=*call.observed_vs_matrices;
  const auto& sampling=call.observed_live_pixel_shader_header->pixel_sampling;
  if(!sampling)throw std::invalid_argument("Transient source sampler program absent");
  const bool material_context=method && method->original_shader_method_vtable_verified &&
     method->original_pass_vs_ps_xdk_binding_verified &&
     method->original_pass_material_context_guest &&
     (!sampling->sampled_slots ||
      xdk::HasOriginalLiveSampledPixelSlots(call,sampling->sampled_slots));
  if(!material_context) {
    for(uint32_t slot=0;slot<16;++slot)
      if((sampling->sampled_slots&(1u<<slot)) &&
         !format.original_graph.HasResolve(live.original_texture_guest_objects[slot])) {
        const auto& owner=call.original_pixel_texture_owners[slot];
        if(!xdk::HasCapturedRuntimePixelImage(call,slot) &&
           (!owner.asset || !owner.wrapper ||
            owner.xdk!=live.original_texture_guest_objects[slot] ||
            !owner.hash || owner.hash!=call.original_pixel_texture_keys[slot]))
          throw std::invalid_argument("Unowned direct XDK texture: draw="+
              std::to_string(ordinal)+" lr="+std::to_string(call.lr)+
              " slot="+std::to_string(slot)+" object="+
              std::to_string(live.original_texture_guest_objects[slot])+
              " asset="+std::to_string(owner.asset)+" wrapper="+std::to_string(owner.wrapper)+
              " hash="+std::to_string(call.original_pixel_texture_keys[slot])+
              " fetch0="+std::to_string(call.observed_shader_constants->pixel_fetch[slot][0])+
              " fetch1="+std::to_string(call.observed_shader_constants->pixel_fetch[slot][1])+
              " fetch2="+std::to_string(call.observed_shader_constants->pixel_fetch[slot][2])+
              " fetch3="+std::to_string(call.observed_shader_constants->pixel_fetch[slot][3])+
              " fetch4="+std::to_string(call.observed_shader_constants->pixel_fetch[slot][4])+
              " fetch5="+std::to_string(call.observed_shader_constants->pixel_fetch[slot][5]));
      }
  }
  const auto vs=aot::ResolveOriginalLiveXdkShaderSource(identities,
      *call.observed_live_vertex_shader_header,live.original_vs_guest_object,aot::Stage::Vertex,frame,ordinal);
  const auto ps=aot::ResolveOriginalLiveXdkShaderSource(identities,
      *call.observed_live_pixel_shader_header,live.original_ps_guest_object,aot::Stage::Pixel,frame,ordinal);
  const auto& effect=*call.observed_live_eor_effect_pass;
  if(!vs || !ps || !effects.HasPair(effect.effect_hash,effect.pass_index,*vs,*ps))
    throw std::invalid_argument("Transient shader identity mismatch");
  const auto* v=bank.Find(*vs,aot::Stage::Vertex);
  const auto* p=bank.Find(*ps,aot::Stage::Pixel);
  if(!v || !p)throw std::invalid_argument("Transient shader AOT pair missing");
  ScalarAnalysisCache local;
  auto& cache=cached?*cached:local;
  const auto& vi=cache.Get(bank,*vs,aot::Stage::Vertex).interface;
  const auto& pi=cache.Get(bank,*ps,aot::Stage::Pixel).interface;
  if(!vi.supported || !pi.supported ||
     (((vi.shared_members|pi.shared_members)&1u) &&
       !xdk::PackOriginalScalarBooleans(*call.observed_shader_constants)))
    throw std::invalid_argument("Transient shader ABI unsupported");
  ProducedRuntimeMaterial out;
  out.geometry=DecodeOriginalRuntimeGeometry(call,vi);
  auto& material=out.material;
  material.original_model_hash=material_context?method->original_pass_material_context_guest:live.original_guest_device;
  material.original_surface_ordinal=ordinal;
  auto& pass=material.original_pipeline;
  if(out.geometry.point_list && !aot::HasOriginalPointSizeOutput(v->spirv))
    throw std::invalid_argument("Original point Draw has no verified PointSize output");
  pass=OriginalScalarPass(call,*vs,*ps,format,out.geometry.point_list,out.geometry.line_list);
  if(out.geometry.rect_list) {
    // The original VS runs before the geometry stage. Do not confuse
    // a valid ordinary rectangle draw with the stronger fullscreen
    // initialization proof or restrict object-space POSITION to clip XYW.
    // Unsupported clip builtins, interpolation and raster states still fail.
    const auto& geometry=out.geometry;
    if(!cache.HasRectShaderProof(bank,*vs,*ps) ||
       !native::ValidOriginalRectListIndices(geometry.vertex_count,geometry.indices) ||
       pass.exact_render_state.RasterizerDesc.FillMode!=Diligent::FILL_MODE_SOLID)
      throw std::invalid_argument("Original RECTLIST post-VS interface or raster proof unsupported");
    pass.original_rect_list=true;
    const auto raster=call.observed_shader_constants->fixed_graphics_state->ReadOriginalXenosRegister(0x2205u);
    if(!raster)throw std::invalid_argument("Original RECTLIST provoking register unavailable");
    pass.original_rect_flat_source=xdk::RectFlatSource(*raster);
    pass.original_rect_perspective_disabled=xdk::RectPerspectiveDisabled(*raster);
  }
  pass.exact_host_input_layout=out.geometry.layout;
  pass.original_host_vertex_layout_verified=true;
  pass.original_runtime_draw_verified=true;
  pass.original_runtime_frame=frame;
  pass.original_direct_xdk_runtime=!material_context;
  pass.original_scalar_alpha_test_verified=pi.has_kill && (pi.shared_members&24u)==24u;
  const auto alpha=ResolveOriginalScalarAlpha(*call.observed_shader_constants->fixed_graphics_state);
  if(!alpha || (alpha->flags && !pass.original_scalar_alpha_test_verified))
    throw std::invalid_argument("Transient alpha-test shader unsupported");
  material.original_images=OriginalScalarImages(call,*vs,*ps,bank,samplers,
    material.original_model_hash,ordinal,sampling->sampled_slots,residency,format,&cache,true);
  for(auto& image:material.original_images) {
    image.original_binding.original_runtime_material=true;
    const auto slot=image.original_binding.original_fetch_register;
    if(image.original_binding.stage==OriginalSamplerStage::Pixel &&
       (call.observed_shader_constants->pixel_fetch[slot][0]&1023u)==254u)
      pass.original_xenos_gamma_component_mask|=
          uint64_t{OriginalXenosGammaComponentMask(
              call.observed_shader_constants->pixel_fetch[slot][0])}<<(slot*4u);
  }
  if(pass.original_direct_xdk_runtime) {
    std::vector<VerifiedEorSampler> bindings;
    for(const auto& image:material.original_images)bindings.push_back(image.original_binding);
    if(!aot::ProvesDirectXdkRuntimeBindings(call,bindings,material.original_model_hash))
      throw std::invalid_argument("Direct XDK runtime bindings not source proven");
  }
  pass.material_pass_verified=true;
  return out;
}
} // namespace live
} // namespace hulk::eor::gpu
