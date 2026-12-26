#include "eor_spirv_bank.h"
#include "eor_verified_position_matrix.h"
#include "eor_run396_position_programs.h"
#include "eor_spirv_clip_row_proof.h"
#include "eor_spirv_static_registers.h"
#include "eor_spirv_clip_position.h"
#include "eor_spirv_full_color_write.h"
#include "eor_spirv_rectlist_interface.h"
#include <cstring>
#include <fstream>
#include <bit>
#include <stdexcept>
#include <set>

namespace hulk::eor::aot {
namespace {
constexpr size_t kMaxPackedBytes = 1024ull * 1024u * 1024u;
constexpr size_t kMaxShaders = 16384;
constexpr uint32_t kSpirvMagic = 0x07230203;
uint32_t Read32(const uint8_t* bytes) noexcept {
  return uint32_t(bytes[0]) | (uint32_t(bytes[1]) << 8) |
         (uint32_t(bytes[2]) << 16) | (uint32_t(bytes[3]) << 24);
}
void ReadExact(std::istream& file, void* dst, size_t bytes, size_t& remaining) {
  if (bytes > remaining ||
      !file.read(static_cast<char*>(dst), static_cast<std::streamsize>(bytes)))
    throw std::invalid_argument("Truncated private AOT bank file");
  remaining -= bytes;
}

// Verify instruction WORD COUNTS and the declared pipeline stage before
// opening a Vulkan device. This is a structural safety gate, NOT spirv-val:
// type graphs, resource layouts, capabilities and shader semantics still need
// the offline compiler/validator and an actual EoR material/PSO match.
void CheckStructure(std::span<const uint32_t> words, Stage stage) {
  bool memory_model = false;
  unsigned entry_count = 0;
  const uint32_t required_model = stage == Stage::Vertex ? 0u : 4u;
  for (size_t i = 5; i < words.size();) {
    const uint32_t header = words[i];
    const size_t count = header >> 16;
    const uint32_t opcode = header & 0xffffu;
    if (!count || count > words.size() - i)
      throw std::invalid_argument("Truncated SPIR-V instruction in private bank");
    if (opcode == 14) { // OpMemoryModel
      if (count != 3 || memory_model)
        throw std::invalid_argument("Invalid SPIR-V memory model instruction");
      memory_model = true;
    } else if (opcode == 15) { // OpEntryPoint
      if (count < 4)
        throw std::invalid_argument("Invalid SPIR-V entry point instruction");
      if (words[i + 1] == required_model) {
        // DiligentAotShaderModules uses EntryPoint="main" unconditionally.
        // The *exact* NUL-terminated string must be "main" (4 bytes + NUL),
        // not a string terminated inside unrelated OpEntryPoint interface
        // IDs. Ambiguous duplicate main-stage entrypoints are unsafe.
        if (count < 5 || words[i + 2] == 0 ||
            words[i + 2] >= words[3] ||
            words[i + 3] != 0x6e69616du || words[i + 4] != 0 ||
            ++entry_count != 1)
          throw std::invalid_argument(
              "Original EoR SPIR-V requires one exact main entry point");
        for (size_t j = i + 5; j < i + count; ++j)
          if (words[j] == 0 || words[j] >= words[3])
            throw std::invalid_argument("Invalid original SPIR-V interface ID");
      }
    }
    i += count;
  }
  if (!memory_model || entry_count != 1)
    throw std::invalid_argument("Missing matching vertex/fragment SPIR-V entry point");
}
} // namespace

std::optional<uint32_t> OriginalFragmentOutputMask(std::span<const uint32_t> words) {
  if(words.size()<5 || words[0]!=kSpirvMagic)return {};
  struct Output {uint32_t pointer=0;};
  struct Type {uint32_t op=0,a=0,b=0;};
  struct Decoration {std::optional<uint32_t> location,builtin,index,component;};
  std::map<uint32_t,Output> outputs;
  std::map<uint32_t,Type> types;
  std::map<uint32_t,Decoration> decorations;
  std::set<uint32_t> variables,main_interface;
  bool fragment_main=false;
  for(size_t i=5;i<words.size();) {
    const auto n=words[i]>>16,op=words[i]&65535u;
    if(!n || n>words.size()-i)return {};
    const auto* w=words.data()+i;
    if(op==15u && n>=5u && w[1]==4u && w[3]==0x6e69616du && w[4]==0u) {
      if(fragment_main || !w[2] || w[2]>=words[3])return {};
      fragment_main=true;
      for(uint32_t j=5;j<n;++j)
        if(!w[j] || w[j]>=words[3] || !main_interface.insert(w[j]).second)return {};
    } else if(op==59u) {
      if(n<4u || !w[2] || w[2]>=words[3] || !variables.insert(w[2]).second)return {};
      if(w[3]==3u && !outputs.emplace(w[2],Output{w[1]}).second)return {};
    } else if((op==21u || op==23u || op==32u) && n==4u) {
      if(!types.emplace(w[1],Type{op,w[2],w[3]}).second)return {};
    } else if(op==22u && n==3u) {
      if(!types.emplace(w[1],Type{op,w[2],0u}).second)return {};
    } else if(op==71u && n>=3u && (w[2]==30u || w[2]==11u || w[2]==32u || w[2]==31u)) {
      if(n!=4u)return {};
      auto& d=decorations[w[1]];
      auto& value=w[2]==30u?d.location:w[2]==11u?d.builtin:w[2]==32u?d.index:d.component;
      if(value && *value!=w[3])return {};
      value=w[3];
    }
    i+=n;
  }
  if(!fragment_main)return {};
  for(const auto id:main_interface)if(!variables.contains(id))return {};
  uint32_t result=0;
  for(const auto& [id,out]:outputs) {
    // An output belonging only to another entry point does not write
    // any attachment in the actual pipeline created with EntryPoint=main.
    if(!main_interface.contains(id))continue;
    const auto d=decorations.find(id);
    if(d==decorations.end())return {};
    const auto& dec=d->second;
    if(dec.builtin) {
      if(dec.location || dec.index || dec.component ||
         (*dec.builtin!=20u && *dec.builtin!=22u && *dec.builtin!=5014u))return {};
      continue;
    }
    if(!dec.location || *dec.location>=4u || (dec.index && *dec.index!=0u))return {};
    const auto ptr=types.find(out.pointer);
    if(ptr==types.end() || ptr->second.op!=32u || ptr->second.a!=3u)return {};
    auto value=types.find(ptr->second.b);
    if(value==types.end())return {};
    uint32_t components=1u;
    if(value->second.op==23u) {
      components=value->second.b;
      value=types.find(value->second.a);
      if(value==types.end())return {};
    }
    // The implemented native targets are UNORM8 or FP16, both require
    // floating-point fragment output. Integer targets need separate ABI.
    if(value->second.op!=22u || value->second.a!=32u || !components || components>4u ||
       dec.component.value_or(0u)>4u-components)return {};
    const auto bits=((1u<<components)-1u)<<(4u*(*dec.location)+dec.component.value_or(0u));
    if(result&bits)return {};
    result|=bits;
  }
  return result;
}
bool HasOnlyRt0FragmentOutputs(std::span<const uint32_t> words) {
  const auto mask=OriginalFragmentOutputMask(words);
  return mask && !(*mask&0xfff0u);
}

bool SupportsOriginalUnitWClipProgram(const Blob& vertex) {
  if(vertex.stage!=Stage::Vertex)return false;
  if(vertex.scalar_unit_w_clip_program)return *vertex.scalar_unit_w_clip_program;
  return ScalarPreservesClipXYW(vertex.spirv,false,true) &&
         ScalarGuaranteedFullOutput(vertex.spirv,true);
}

FullscreenVertexProof OriginalFullscreenVertexProof(const Blob& vertex) {
  if(vertex.stage!=Stage::Vertex)return {};
  if(vertex.scalar_fullscreen_vertex)return *vertex.scalar_fullscreen_vertex;
  FullscreenVertexProof proof;
  if(!ScalarGuaranteedFullOutput(vertex.spirv,true))return proof;
  proof.strict_clip=ScalarPreservesClipXYW(vertex.spirv,true,false,
      &proof.depth_requires_w_at_least_one);
  proof.admitted=proof.strict_clip || ScalarPreservesClipXYW(vertex.spirv,true,true,
      &proof.depth_requires_w_at_least_one);
  return proof;
}
bool OriginalFullscreenPixelProof(const Blob& pixel) {
  if(pixel.stage!=Stage::Pixel)return false;
  if(pixel.scalar_fullscreen_pixel)return *pixel.scalar_fullscreen_pixel;
  // Only admissible with zero shared alpha flags and nonrejecting depth/stencil.
  return ScalarGuaranteedFullOutput(pixel.spirv,false,true,true);
}

// Conservatively require ordinary implicit image samples throughout the
// authenticated module. Explicit LOD, queries, gathers and sparse access
// may observe a changed base view, even with normalized coordinates.
bool OnlyImplicitTextureSamples(std::span<const uint32_t> words) noexcept {
  if(words.size()<5u || words[0]!=0x07230203u)return false;
  bool sampled=false;
  for(size_t i=5;i<words.size();) {
    const auto n=words[i]>>16u,op=words[i]&0xffffu;
    if(!n || n>words.size()-i)return false;
    if(op==87u) {
      if(n!=5u && !(n==6u && words[i+5u]==0u))return false;
      sampled=true;
    } else if((op>=88u && op<=107u) || (op>=305u && op<=316u) || op==320u)
      return false;
    i+=n;
  }
  return sampled;
}

bool OriginalRectFullscreenDepthProof(const Blob& vertex) {
  if(vertex.stage!=Stage::Vertex)return false;
  if(vertex.scalar_rect_fullscreen_depth)return *vertex.scalar_rect_fullscreen_depth;
  bool requires_w_at_least_one=true;
  const auto signature=InspectRectStageInterface(vertex.spirv,0u);
  return signature && !signature->clip_count &&
      ScalarPreservesClipXYW(vertex.spirv,true,true,&requires_w_at_least_one) &&
      !requires_w_at_least_one;
}

void ShaderBank::Load(const std::filesystem::path& path) {
  std::ifstream f(path, std::ios::binary | std::ios::ate);
  if (!f) throw std::invalid_argument("Private AOT shader bank missing");
  const auto total = f.tellg();
  if (total < 0 || uint64_t(total) < 16u || uint64_t(total) > kMaxPackedBytes)
    throw std::invalid_argument("Invalid private AOT bank size");
  size_t remaining = static_cast<size_t>(total);
  f.seekg(0);
  std::array<uint8_t,16> header{};
  ReadExact(f, header.data(), header.size(), remaining);
  if (std::memcmp(header.data(), "HEORSPV1", 8) != 0)
    throw std::invalid_argument("Unknown EoR SPIR-V cache version");
  const uint32_t expected = Read32(header.data()+8);
  const uint32_t compiled = Read32(header.data()+12);
  if (expected == 0 || expected > kMaxShaders || compiled > expected)
    throw std::invalid_argument("Invalid EoR shader-cache coverage");
  std::map<Digest, Blob> next;
  size_t vertex_count=0;
  size_t pixel_count=0;
  for (uint32_t i = 0; i < compiled; ++i) {
    std::array<uint8_t,40> record{};
    ReadExact(f, record.data(), record.size(), remaining);
    Digest key{};
    std::memcpy(key.data(), record.data(), key.size());
    const uint32_t stage = Read32(record.data()+32);
    const uint32_t words = Read32(record.data()+36);
    if ((stage != 1 && stage != 2) || words < 5 || words > (8u << 20) / 4 ||
        size_t(words) > remaining / 4)
      throw std::invalid_argument("Invalid EoR SPIR-V shader record");
    if(stage==static_cast<uint32_t>(Stage::Vertex))++vertex_count;
    else ++pixel_count;
    Blob blob;
    blob.stage = static_cast<Stage>(stage);
    // Read directly into the final module allocation. A partial-bank
    // refresh already retains the previous generation until validation;
    // do not also retain a full temporary copy of the packed file.
    blob.spirv.resize(words);
    ReadExact(f, blob.spirv.data(), size_t(words)*4, remaining);
    if constexpr (std::endian::native != std::endian::little) {
      for (auto& word : blob.spirv)
        word = Read32(reinterpret_cast<const uint8_t*>(&word));
    }
    if (blob.spirv[0] != kSpirvMagic ||
        blob.spirv[1] < 0x10000u || blob.spirv[1] > 0x10600u ||
        blob.spirv[3] == 0 || blob.spirv[3] > 1000000 ||
        blob.spirv[4] != 0)
      throw std::invalid_argument("Invalid SPIR-V module header in private bank");
    CheckStructure(blob.spirv, blob.stage);
    if(blob.stage==Stage::Vertex) {
      blob.scalar_register_reads=AnalyzeScalarRegisterReads(blob.spirv);
      blob.scalar_preserves_clip_xyw=ScalarPreservesClipXYW(blob.spirv);
      blob.scalar_unit_w_clip_program=SupportsOriginalUnitWClipProgram(blob);
      blob.scalar_fullscreen_vertex=OriginalFullscreenVertexProof(blob);
      blob.scalar_rect_fullscreen_depth=OriginalRectFullscreenDepthProof(blob);
      blob.scalar_verified_world_view_position=VerifiedWorldViewPositionProgram(key,blob.spirv);
      if(const auto rows=Run396VerifiedPositionRows(key,blob.spirv)) {
        // 53DE807E uses the same World c7 and clip rows c11 ABI.
        // B222765B has no CTAB ViewProj name but its four exact
        // Position dot products use c21..c24.
        if(*rows==11u)blob.scalar_verified_world_view_position=true;
        else blob.scalar_verified_clip_row_base=*rows;
      }
    } else {
      blob.scalar_fullscreen_pixel=OriginalFullscreenPixelProof(blob);
      blob.scalar_implicit_texture_samples=OnlyImplicitTextureSamples(blob.spirv);
      blob.fragment_output_mask=OriginalFragmentOutputMask(blob.spirv);
      blob.scalar_rt0_only=blob.fragment_output_mask && !(*blob.fragment_output_mask&0xfff0u);
    }
    if (!next.emplace(key, std::move(blob)).second)
      throw std::invalid_argument("Duplicate Xenos source SHA in private AOT bank");
  }
  if (remaining != 0 || f.peek() != std::char_traits<char>::eof() || f.bad())
    throw std::invalid_argument("Trailing unvalidated shader-cache data");
  expected_ = expected;
  vertex_count_=vertex_count;
  pixel_count_=pixel_count;
  shaders_.swap(next); // Existing good shader bank survives a bad reload.
}

bool ShaderBank::AuthorizeVerifiedWorldViewPosition(const Digest& source) {
  auto it=shaders_.find(source);
  if(it==shaders_.end() || it->second.stage!=Stage::Vertex)return false;
  auto& candidate=it->second;
  if(candidate.scalar_verified_world_view_position)return true;
  for(const auto& entry:shaders_) {
    if(SameAuditedWorldViewProgram(candidate,entry.second)) {
      candidate.scalar_verified_world_view_position=true;
      return true;
    }
  }
  // The only additional accepted program is proved on its own immutable
  // instructions, not presumed identical to a different emissive shader.
  if(ProveScalarClipRowScaling(candidate.spirv,11u)) {
    candidate.scalar_verified_world_view_position=true;
    return true;
  }
  return false;
}

bool ShaderBank::AuthorizeVerifiedClipRows(const Digest& source,std::span<const uint32_t> candidates) {
  auto it=shaders_.find(source);
  if(it==shaders_.end() || it->second.stage!=Stage::Vertex ||
     it->second.scalar_verified_world_view_position)return false;
  auto& candidate=it->second;
  if(candidate.scalar_verified_clip_row_base)return true;
  candidate.scalar_verified_clip_row_base=SelectUniqueVerifiedClipRows(candidates,[&](uint32_t first) {
    return bool(ProveScalarClipRowScaling(candidate.spirv,first));
  });
  return candidate.scalar_verified_clip_row_base.has_value();
}

const Blob* ShaderBank::Find(const Digest& sha, Stage stage) const {
  auto it = shaders_.find(sha);
  return it != shaders_.end() && it->second.stage == stage ? &it->second : nullptr;
}
} // namespace hulk::eor::aot
