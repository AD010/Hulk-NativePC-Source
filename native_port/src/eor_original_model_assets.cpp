#include "eor_original_model_assets.h"
#include <stdexcept>
#include <utility>
namespace hulk::eor::model {
OriginalModelAssets OriginalModelAssets::Open(const std::filesystem::path& index,
                                               const std::filesystem::path& archive) {
  return Open(Index::Load(index),archive);
}
OriginalModelAssets OriginalModelAssets::Open(Index index,const std::filesystem::path& archive) {
  if (archive.empty() || !std::filesystem::is_regular_file(archive))
    throw std::invalid_argument("Original EoR MODELS.ARC unavailable");
  OriginalModelAssets assets;
  assets.index_ = std::move(index);
  if (assets.index_.groups().find("Models") == assets.index_.groups().end())
    throw std::invalid_argument("Models group absent in original EoR IND");
  assets.archive_ = archive;
  return assets;
}
std::optional<LoadedModel> OriginalModelAssets::LoadHash(uint32_t hash) const {
  const auto item = index_.FindHash("Models",hash);
  if (!item) return std::nullopt;
  auto bytes=ReadResource(archive_,*item,32u<<20);
  auto id=Inspect(bytes);
  if ((index_.byte_order()==ByteOrder::Big && id.platform!=Platform::Xbox360) ||
      (index_.byte_order()==ByteOrder::Little && id.platform!=Platform::PcD3d9))
    throw std::invalid_argument("Original model platform/index mismatch");
  const bool exact=ResourceHash(id.model_name)==hash;
  // Verified one exceptional alias exists in BOTH original platform IND:
  // hulk_front-end_model has a non-name CRC32 resource hash.
  if (!exact && !(hash==0x21e3a96cu && id.model_name=="hulk_front-end_model"))
    throw std::invalid_argument("Original EoR model resource hash/name mismatch");
  return LoadedModel{hash,std::move(id),std::move(bytes),exact};
}
uint32_t OriginalModelAssets::LookupNameHash(std::string_view name) const {
  const auto hash=ResourceHash(name);
  // Prefer the ordinary indexed key. The original front-end model has one
  // verified non-CRC alias in BOTH retail resource families. Do not require
  // callers to know its console resource ID when they request its actual name.
  if(index_.FindHash("Models",hash))return hash;
  constexpr std::string_view frontend="hulk_front-end_model";
  if(name.size()==frontend.size()) {
    bool same=true;
    for(size_t i=0;i<name.size();++i) {
      char ch=name[i];
      if(ch>='A' && ch<='Z')ch=static_cast<char>(ch-'A'+'a');
      if(ch!=frontend[i]){same=false;break;}
    }
    if(same && index_.FindHash("Models",0x21e3a96cu))return 0x21e3a96cu;
  }
  return hash;
}
std::optional<LoadedModel> OriginalModelAssets::LoadName(std::string_view name) const {
  return LoadHash(LookupNameHash(name));
}
std::optional<LoadedModelWithMaterials>
OriginalModelAssets::LoadWithMaterialsHash(uint32_t hash) const {
  auto model=LoadHash(hash);
  if(!model)return std::nullopt;
  // Identity was already checked against original IND/ARC platform and
  // filename hash by LoadHash; do not accept any arbitrary texture archive.
  auto surfaces=AllSurfaceMaterialCandidates(model->bytes,index_);
  return LoadedModelWithMaterials{std::move(*model),std::move(surfaces)};
}
std::optional<LoadedModelWithMaterials>
OriginalModelAssets::LoadWithMaterialsName(std::string_view name) const {
  return LoadWithMaterialsHash(LookupNameHash(name));
}
std::optional<LoadedNativeGeometry>
OriginalModelAssets::LoadNativeGeometryHash(uint32_t hash) const {
  auto assets=LoadWithMaterialsHash(hash);
  if(!assets) return std::nullopt;
  // The model is already proven by the original platform index and resource
  // hash. Full source mesh decoding is only supported for the Xbox format.
  auto meshes=DecodeNativeXboxIndexedMeshes(assets->model.bytes);
  return LoadedNativeGeometry{std::move(assets->model),
                              std::move(assets->surfaces),std::move(meshes)};
}
std::optional<LoadedNativeGeometry>
OriginalModelAssets::LoadNativeGeometryName(std::string_view name) const {
  return LoadNativeGeometryHash(LookupNameHash(name));
}
size_t OriginalModelAssets::IndexedModelCount() const noexcept {
  const auto it=index_.groups().find("Models");
  return it==index_.groups().end()?0:it->second.size();
}
} // namespace hulk::eor::model
