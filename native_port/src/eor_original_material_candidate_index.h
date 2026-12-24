#pragma once
// Source-only HEORCND1 Xbox archive model->surface->texture candidate reader.
// NEVER use the results as a source-verified Vulkan material or XDK Draw.
// The caller must independently authenticate guest VB/IB, shaders, sampler,
// render targets, original render-state and the real SPIR-V PSO.
#include "eor_original_model_assets.h"
#include "eor_original_virtual_shader_identity.h"
#include "eor_native_pc_package.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
#include <stdexcept>
#include <tuple>
#include <utility>
#include <vector>

namespace hulk::eor::world {
struct OriginalSurfaceCandidate {
  uint32_t original_model_hash=0;
  uint32_t original_surface_ordinal=0;
  bool operator<(const OriginalSurfaceCandidate& b) const noexcept {
    return std::tie(original_model_hash,original_surface_ordinal)<
           std::tie(b.original_model_hash,b.original_surface_ordinal);
  }
  bool operator==(const OriginalSurfaceCandidate&) const = default;
};

class OriginalMaterialCandidateIndex {
 public:
  OriginalMaterialCandidateIndex()=default;
  // Build the very same private Xbox source candidate index directly
  // from the USER's actual USA INDEX.IND and MODELS.ARC. Both accepted USA
  // index variants are pinned by full SHA-256 in Index::LoadPinnedUsaModelArchive.
  // No HEORCND1 sidecar, precomputed model-name guesses or separate GPU
  // renderer is required. A source texture match still only PREFETCHES
  // archive models, it never asserts a real XDK Draw/material/PSO.
  void LoadFromOriginalXboxArchive(const std::filesystem::path& index_path,
                                   const std::filesystem::path& models_path) {
    const auto source_index=Index::LoadPinnedUsaModelArchive(index_path);
    const auto group=source_index.groups().find("Models");
    if(group==source_index.groups().end() || group->second.size()!=4174 ||
       source_index.groups().find("Textures")==source_index.groups().end() ||
       source_index.groups().at("Textures").size()!=6669)
      throw std::invalid_argument("Incomplete pinned original USA material archive index");
    const auto source=model::OriginalModelAssets::Open(source_index,models_path);
    if(source.IndexedModelCount()!=4174)
      throw std::invalid_argument("Incomplete original EoR model archive census");
    std::vector<Link> next;
    next.reserve(41745);
    uint32_t total_surfaces=0;
    for(const auto& item:group->second) {
      auto original=source.LoadWithMaterialsHash(item.hash);
      if(!original || original->model.original_resource_hash!=item.hash)
        throw std::invalid_argument("Missing authentic indexed original Xbox model");
      for(size_t surface_index=0;surface_index<original->surfaces.size();
          ++surface_index) {
        const auto& surface=original->surfaces[surface_index];
        if(surface.ordinal>=original->surfaces.size() ||
           surface.ordinal!=surface_index ||
           surface.original_material_name.empty())
          throw std::invalid_argument("Original Xbox material surface order broken");
        ++total_surfaces;
        for(const auto& texture:surface.indexed_texture_references) {
          if(texture.original_resource.hash!=texture.original_texture_hash ||
             !texture.original_texture_hash || !texture.original_resource.size ||
             texture.original_resource.reserved)
            throw std::invalid_argument("Original Xbox texture source binding invalid");
          next.push_back(Link{
              texture.original_texture_hash,
              OriginalSurfaceCandidate{item.hash,surface.ordinal}});
        }
      }
    }
    std::sort(next.begin(),next.end());
    next.erase(std::unique(next.begin(),next.end(),
        [](const Link& a,const Link& b){return !(a<b)&&!(b<a);}),next.end());
    if(total_surfaces!=11622 || next.size()!=41745)
      throw std::invalid_argument(
          "USA MODELS.ARC material/texture source census changed");
    // SHA digest of the SAME pinned original index file that authorized
    // this complete live archive. Never replace a good loaded candidate
    // map with a partially scanned/corrupt archive.
    std::ifstream file(index_path,std::ios::binary|std::ios::ate);
    if(!file || file.tellg()!=534176)
      throw std::invalid_argument("Wrong source index during material generation");
    std::vector<uint8_t> bytes(534176);
    file.seekg(0);
    if(!file.read(reinterpret_cast<char*>(bytes.data()),bytes.size()))
      throw std::invalid_argument("Truncated source index during material generation");
    const auto digest=aot::SourceSha256(bytes);
    source_index_=digest;
    entries_=std::move(next);
    native_pc_package_=false;
  }
  // Build the same conservative model/surface/texture prefetch index
  // from the converted PC model package. This removes MODELS.ARC as a
  // runtime source; the exact XDK Draw/material/shader witness remains a
  // separate mandatory gate. texture_hash==0 represents a textureless surface.
  void LoadFromNativePcPackage(
      const NativePcPackageModelSource& source,
      size_t expected_models=4174u,
      size_t expected_surfaces=11622u,
      size_t expected_links=41745u) {
    if(source.IndexedModelCount()!=expected_models)
      throw std::invalid_argument("NativePC model package census mismatch");
    const auto references=source.ReadSurfaceTextureReferences();
    std::set<uint32_t> models;
    std::set<std::pair<uint32_t,uint32_t>> surfaces;
    std::vector<Link> next;
    next.reserve(references.size());
    for(const auto& reference:references) {
      if(!reference.model_hash ||
         reference.surface_ordinal>=expected_surfaces)
        throw std::invalid_argument("Invalid NativePC model/surface reference");
      models.insert(reference.model_hash);
      surfaces.emplace(reference.model_hash,reference.surface_ordinal);
      if(reference.texture_hash)
        next.push_back(Link{reference.texture_hash,
            OriginalSurfaceCandidate{reference.model_hash,reference.surface_ordinal}});
    }
    std::sort(next.begin(),next.end());
    next.erase(std::unique(next.begin(),next.end(),
        [](const Link& a,const Link& b){return !(a<b)&&!(b<a);}),next.end());
    if(models.size()!=expected_models || surfaces.size()!=expected_surfaces ||
       next.size()!=expected_links)
      throw std::invalid_argument("NativePC model package material census changed");
    // The package index has its own per-entry CRCs and is packaged with a
    // SHA-256 manifest. Do not mislabel its identity as the old INDEX.IND
    // digest consumed by Load() and the legacy candidate cache.
    source_index_.fill(0u);
    entries_=std::move(next);
    native_pc_package_=true;
  }
  bool IsNativePcPackage() const noexcept {return native_pc_package_;}
  void Load(const std::filesystem::path& file) {
    std::ifstream in(file,std::ios::binary|std::ios::ate);
    if(!in)throw std::invalid_argument("Missing original material candidate index");
    const auto size=in.tellg();
    constexpr size_t kHeader=8+4*4+32*3;
    if(size<0 || static_cast<uint64_t>(size)<kHeader ||
       static_cast<uint64_t>(size)>8u*1024u*1024u)
      throw std::invalid_argument("Invalid original material candidate bank length");
    std::vector<uint8_t> raw(static_cast<size_t>(size));
    in.seekg(0);
    if(!in.read(reinterpret_cast<char*>(raw.data()),raw.size()))
      throw std::invalid_argument("Original material candidate bank truncated");
    const char magic[8]={'H','E','O','R','C','N','D','1'};
    if(!std::equal(raw.begin(),raw.begin()+8,magic))
      throw std::invalid_argument("Invalid original material candidate magic");
    const auto read32=[&](size_t off) noexcept {
      return uint32_t(raw[off])|(uint32_t(raw[off+1])<<8)|
             (uint32_t(raw[off+2])<<16)|(uint32_t(raw[off+3])<<24);
    };
    const uint32_t version=read32(8),models=read32(12),surfaces=read32(16),
                   count=read32(20);
    if(version!=1 || models!=4174 || surfaces!=11622 || count==0 ||
       count>100000 || raw.size()!=kHeader+size_t(count)*12u)
      throw std::invalid_argument("Original USA Xbox source census mismatch");
    std::array<uint8_t,32> source_index{};
    for(size_t i=0;i<32;++i)source_index[i]=raw[24+i];
    if(std::all_of(source_index.begin(),source_index.end(),
                   [](uint8_t b){return b==0;}))
      throw std::invalid_argument("Original material source index is unpinned");
    std::vector<Link> next;
    next.reserve(count);
    for(uint32_t i=0;i<count;++i) {
      const size_t off=kHeader+size_t(i)*12u;
      const Link link{read32(off),{read32(off+4),read32(off+8)}};
      if(!link.texture || !link.owner.original_model_hash ||
         link.owner.original_surface_ordinal>=surfaces ||
         (!next.empty() && !(next.back()<link)))
        throw std::invalid_argument("Original candidate source is unsorted/duplicated");
      next.push_back(link);
    }
    source_index_=source_index;
    entries_=std::move(next);
    native_pc_package_=false;
  }
  std::array<uint8_t,32> OriginalIndexDigest() const noexcept {
    return source_index_;
  }
  size_t LinkCount() const noexcept {return entries_.size();}
  // Input must be captured from the SAME real game Draw and source pass.
  // Unmapped source texture keys are not replaced with guessed archive IDs.
  // Bounded output is only an archive MODEL REQUEST hint, not proof of owner.
  std::vector<OriginalSurfaceCandidate> FindLiveSurfaceCandidates(
      const std::array<uint32_t,16>& original_pixel_texture_keys,
      uint16_t verified_mask,uint32_t exact_model_hash=0,
      size_t max_matches=64,bool* exceeds_limit=nullptr) const {
    if(exceeds_limit)*exceeds_limit=false;
    if(!verified_mask || !max_matches || entries_.empty())return {};
    std::set<uint32_t> hashes;
    for(size_t slot=0;slot<16;++slot) {
      if(!(verified_mask&(uint16_t{1}<<slot)))continue;
      if(!original_pixel_texture_keys[slot])return {};
      hashes.insert(original_pixel_texture_keys[slot]);
    }
    if(hashes.empty())return {};
    // Each texture's archive owners already form a sorted, unique range.
    // Start with the smallest range instead of allocating every candidate
    // for widely shared city textures before seeing a selective texture.
    using Iterator=decltype(entries_.cbegin());
    using Range=std::pair<Iterator,Iterator>;
    std::array<Range,16> ranges{};
    size_t count=0;
    for(uint32_t texture:hashes) {
      auto lower=std::lower_bound(entries_.cbegin(),entries_.cend(),texture,
          [](const Link& entry,uint32_t hash){return entry.texture<hash;});
      auto upper=std::upper_bound(lower,entries_.cend(),texture,
          [](uint32_t hash,const Link& entry){return hash<entry.texture;});
      if(exact_model_hash) {
        lower=std::lower_bound(lower,upper,exact_model_hash,
            [](const Link& entry,uint32_t hash){return entry.owner.original_model_hash<hash;});
        upper=std::upper_bound(lower,upper,exact_model_hash,
            [](uint32_t hash,const Link& entry){return hash<entry.owner.original_model_hash;});
      }
      if(lower==upper)return {};
      ranges[count++]={lower,upper};
    }
    std::sort(ranges.begin(),ranges.begin()+count,[](const Range& a,const Range& b){
      return a.second-a.first<b.second-b.first;
    });
    std::vector<OriginalSurfaceCandidate> intersection;
    for(auto it=ranges[0].first;it!=ranges[0].second;++it) {
      const auto& owner=it->owner;
      bool complete=true;
      for(size_t i=1;i<count;++i) {
        auto& [first,last]=ranges[i];
        first=std::lower_bound(first,last,owner,
            [](const Link& entry,const OriginalSurfaceCandidate& candidate){return entry.owner<candidate;});
        if(first==last)return intersection;
        if(!(first->owner==owner)){complete=false;break;}
      }
      if(!complete)continue;
      // Only reject after finding an actual extra FULL intersection.
      // Never truncate and falsely authorize a unique archive owner.
      if(intersection.size()==max_matches) {
        if(exceeds_limit)*exceeds_limit=true;
        return {};
      }
      intersection.push_back(owner);
    }
    return intersection;
  }
  // ARCHIVE PREFETCH ONLY: a shared diffuse/normal texture can belong to
  // hundreds of original buildings. The strict unique-owner resolver above
  // must keep rejecting ambiguous ownership, but prefetching NO models
  // made recovery of the original VB/IB owner impossible. Page through
  // the real indexed model/surface matches; byte-exact guest geometry,
  // ShaderEffects and current Draw still separately prove any GPU owner.
  std::vector<OriginalSurfaceCandidate> PrefetchLiveSurfaceCandidatesPage(
      const std::array<uint32_t,16>& live_source_textures,
      uint16_t source_slots,size_t requested_page,size_t page_size=12) const {
    if(!page_size || page_size>128 || entries_.empty())return {};
    auto full=FindLiveSurfaceCandidates(live_source_textures,source_slots,0,
                                        entries_.size());
    if(full.empty())return {};
    const size_t pages=1+(full.size()-1)/page_size;
    const size_t from=(requested_page%pages)*page_size;
    const size_t count=std::min(page_size,full.size()-from);
    return std::vector<OriginalSurfaceCandidate>(
        full.begin()+from,full.begin()+from+count);
  }
 private:
  struct Link {
    uint32_t texture=0;
    OriginalSurfaceCandidate owner{};
    bool operator<(const Link& b) const noexcept {
      return std::tie(texture,owner.original_model_hash,
                      owner.original_surface_ordinal)<
             std::tie(b.texture,b.owner.original_model_hash,
                      b.owner.original_surface_ordinal);
    }
  };
  std::array<uint8_t,32> source_index_{};
  std::vector<Link> entries_;
  bool native_pc_package_=false;
};
} // namespace hulk::eor::world
