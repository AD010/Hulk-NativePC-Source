#include "../native_port/src/eor_native_dataset_reference_resolver.h"
#include "../native_port/src/eor_native_dataset_model_prefetch.h"
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <map>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

using namespace hulk::eor;
using namespace hulk::eor::dataset;
namespace {
template<class F> void MustThrow(F&& call) {
  bool rejected=false;
  try { call(); } catch(const std::exception&) { rejected=true; }
  assert(rejected);
}
DatasetReferenceDocument Source() {
  DatasetReferenceDocument d;
  d.resource_name="_world_links_";
  d.owners={{"models",{0x100u,0x200u,0x100u,0u}},
            {"quickdatas",{0x300u}},
            {"havoks",{0x400u,0u}}};
  d.total_references=7u;
  return d;
}
std::map<std::string,std::vector<Resource>> Groups() {
  return {{"Models",{{0x100u,16u,32u,0u},{0x200u,48u,64u,0u},{0x500u,80u,96u,0u}}},
          {"QuickDatas",{{0x300u,112u,128u,0u},{0x301u,144u,160u,0u}}},
          {"Havoks",{{0x400u,240u,256u,0u}}}};
}
void Be32(std::vector<std::byte>& out,std::uint32_t value) {
  out.push_back(static_cast<std::byte>(value>>24u));
  out.push_back(static_cast<std::byte>(value>>16u));
  out.push_back(static_cast<std::byte>(value>>8u));
  out.push_back(static_cast<std::byte>(value));
}
void Owner(std::vector<std::byte>& out,const char* name,
           std::span<const std::uint32_t> hashes) {
  for(const char* p=name;;++p) {
    out.push_back(static_cast<std::byte>(static_cast<unsigned char>(*p)));
    if(!*p)break;
  }
  Be32(out,static_cast<std::uint32_t>(hashes.size()));
  for(const auto hash:hashes)Be32(out,hash);
}
OwnedDatasetDocument CombinedDocument() {
  OwnedDatasetDocument document;
  document.resource.resource_name="_world_links_";
  document.resource.mode=2u;
  document.resource.declared_group_count=2u;
  const std::uint32_t models[]{0x100u,0x200u,0x100u,0u};
  const std::uint32_t quickdatas[]{0x300u,0x301u};
  Owner(document.resource.group_stream,"Models",models);
  Owner(document.resource.group_stream,"QuickDatas",quickdatas);
  return document;
}
}
int main() {
  const auto graph=ResolveDatasetReferenceGraph(Source(),Groups());
  assert(graph.source_resource_name=="_world_links_");
  assert(graph.total_references==7u&&graph.owners.size()==3u);
  const auto& models=graph.owners[0];
  assert(models.source_owner_name=="models"&&models.indexed_group_name=="Models");
  assert(models.references.size()==4u);
  assert(models.references[0].resource_id==0x100u);
  assert(models.references[0].indexed_resource->offset==16u);
  assert(models.references[1].resource_id==0x200u);
  assert(models.references[1].indexed_resource->size==64u);
  assert(models.references[2].resource_id==0x100u);
  assert(models.references[2].indexed_resource->hash==models.references[0].indexed_resource->hash);
  assert(models.references[3].resource_id==0u&&!models.references[3].indexed_resource);
  assert(graph.owners[1].indexed_group_name=="QuickDatas");
  assert(graph.owners[2].indexed_group_name=="Havoks");
  assert((CollectResolvedDatasetGroupResourceHashes(graph,"Models")==
      std::vector<std::uint32_t>{0x100u,0x200u}));
  assert((CollectResolvedDatasetGroupResourceHashes(graph,"QUICKDATAS")==
      std::vector<std::uint32_t>{0x300u}));
  assert((CollectResolvedDatasetGroupResourceHashes(graph,"Havoks")==
      std::vector<std::uint32_t>{0x400u}));
  assert(CollectResolvedDatasetGroupResourceHashes(graph,"Textures").empty());
  auto broken_identity=graph;
  broken_identity.owners[0].references[0].indexed_resource.reset();
  MustThrow([&]{(void)CollectResolvedDatasetGroupResourceHashes(broken_identity,"Models");});
  auto broken_total=graph;
  broken_total.total_references--;
  MustThrow([&]{(void)CollectResolvedDatasetGroupResourceHashes(broken_total,"Models");});

  auto unknown_group=Source();
  unknown_group.owners[1].owner_name="textures";
  MustThrow([&]{(void)ResolveDatasetReferenceGraph(unknown_group,Groups());});
  auto unknown_hash=Source();
  unknown_hash.owners[0].resource_ids[1]=0x999u;
  MustThrow([&]{(void)ResolveDatasetReferenceGraph(unknown_hash,Groups());});
  auto wrong_total=Source();
  wrong_total.total_references--;
  MustThrow([&]{(void)ResolveDatasetReferenceGraph(wrong_total,Groups());});
  auto ambiguous=Groups();
  ambiguous.emplace("models",std::vector<Resource>{{0x100u,0u,1u,0u}});
  MustThrow([&]{(void)ResolveDatasetReferenceGraph(Source(),ambiguous);});
  auto unsorted=Groups();
  std::swap(unsorted["Models"][0],unsorted["Models"][1]);
  MustThrow([&]{(void)ResolveDatasetReferenceGraph(Source(),unsorted);});
  auto duplicate=Groups();
  duplicate["Models"][1].hash=duplicate["Models"][0].hash;
  MustThrow([&]{(void)ResolveDatasetReferenceGraph(Source(),duplicate);});

  // Mode 2 is reference-only and must use its dedicated parser. It has
  // no named groups and must not be passed through the QuickData decoder.
  auto document=CombinedDocument();
  assert((CollectMode2DatasetModelAssetHashes(document.resource,Groups())==
      std::vector<std::uint32_t>{0x100u,0x200u}));
  auto bad_reference_document=document;
  // Change the first referenced model from a valid ID to one absent in INDEX.
  const auto model_name_bytes=std::string("Models").size()+1u;
  const auto first_id_offset=model_name_bytes+4u;
  bad_reference_document.resource.group_stream[first_id_offset+3u]=std::byte{0x99};
  MustThrow([&]{(void)CollectMode2DatasetModelAssetHashes(
      bad_reference_document.resource,Groups());});
  auto wrong_reference_mode=document.resource;
  wrong_reference_mode.mode=3u;
  MustThrow([&]{(void)CollectMode2DatasetModelAssetHashes(
      wrong_reference_mode,Groups());});

  // Named-group Dataset modes can expose a direct indexed Models group and
  // typed QuickDatas together. Verify direct records precede new stage.model
  // IDs, with duplicates removed across both QuickData records and the group.
  OwnedDatasetDocument named_models;
  named_models.resource.mode=0u;
  named_models.resource.group_stream.resize(96u,std::byte{0x7f});
  Group direct_group;
  direct_group.name="models";
  direct_group.records.push_back({0x500u,96u,0u,0u});
  named_models.groups.push_back(std::move(direct_group));
  std::vector<BruceBreakableQuickData> named_breakables(2u);
  named_breakables[0].resource_id=0x300u;
  named_breakables[0].source_bytes=128u;
  named_breakables[0].stages.resize(2u);
  named_breakables[0].stages[0].model=0x200u;
  named_breakables[0].stages[1].model=0x500u; // Duplicate of direct Models group.
  named_breakables[1].resource_id=0x301u;
  named_breakables[1].source_bytes=160u;
  named_breakables[1].stages.resize(2u);
  named_breakables[1].stages[0].model=0x200u; // Duplicate of first stage.
  named_breakables[1].stages[1].model=0x100u;
  assert((CollectKnownDatasetModelAssetHashes(named_models,Groups(),named_breakables)==
      std::vector<std::uint32_t>{0x500u,0x200u,0x100u}));
  auto bad_named_models=named_models;
  bad_named_models.groups[0].records[0].body_size=95u;
  MustThrow([&]{(void)CollectKnownDatasetModelAssetHashes(
      bad_named_models,Groups(),named_breakables);});
  auto empty_index_model=Groups();
  empty_index_model["Models"][2].size=0u;
  MustThrow([&]{(void)CollectKnownDatasetModelAssetHashes(
      named_models,empty_index_model,named_breakables);});
  auto unknown_named_hash=named_models;
  unknown_named_hash.groups[0].records[0].resource_id=0x999u;
  MustThrow([&]{(void)CollectKnownDatasetModelAssetHashes(
      unknown_named_hash,Groups(),named_breakables);});
  auto ambiguous_model_index=Groups();
  ambiguous_model_index.emplace("models",ambiguous_model_index.at("Models"));
  MustThrow([&]{(void)CollectKnownDatasetModelAssetHashes(
      named_models,ambiguous_model_index,named_breakables);});
  auto unsorted_model_index=Groups();
  std::swap(unsorted_model_index["Models"][0],unsorted_model_index["Models"][2]);
  MustThrow([&]{(void)CollectKnownDatasetModelAssetHashes(
      named_models,unsorted_model_index,named_breakables);});
  auto duplicate_model_index=Groups();
  duplicate_model_index["Models"][2].hash=duplicate_model_index["Models"][1].hash;
  MustThrow([&]{(void)CollectKnownDatasetModelAssetHashes(
      named_models,duplicate_model_index,named_breakables);});
  auto ambiguous_quickdata_index=Groups();
  ambiguous_quickdata_index.emplace("quickdatas",
      ambiguous_quickdata_index.at("QuickDatas"));
  MustThrow([&]{(void)CollectKnownDatasetModelAssetHashes(
      named_models,ambiguous_quickdata_index,named_breakables);});
  auto unsorted_quickdata_index=Groups();
  std::swap(unsorted_quickdata_index["QuickDatas"][0],
      unsorted_quickdata_index["QuickDatas"][1]);
  MustThrow([&]{(void)CollectKnownDatasetModelAssetHashes(
      named_models,unsorted_quickdata_index,named_breakables);});
  auto wrong_quickdata_extent=named_breakables;
  wrong_quickdata_extent[0].source_bytes++;
  MustThrow([&]{(void)CollectKnownDatasetModelAssetHashes(
      named_models,Groups(),wrong_quickdata_extent);});
  auto bad_quickdata_model=named_breakables;
  bad_quickdata_model[0].stages[0].model=0x999u;
  MustThrow([&]{(void)CollectKnownDatasetModelAssetHashes(
      named_models,Groups(),bad_quickdata_model);});
  auto missing_quickdata_identity=named_breakables;
  missing_quickdata_identity[0].resource_id=0u;
  MustThrow([&]{(void)CollectKnownDatasetModelAssetHashes(
      named_models,Groups(),missing_quickdata_identity);});
  auto reference_mode_named_document=document;
  MustThrow([&]{(void)CollectKnownDatasetModelAssetHashes(
      reference_mode_named_document,Groups(),
      std::span<const BruceBreakableQuickData>{});});
  return 0;
}
