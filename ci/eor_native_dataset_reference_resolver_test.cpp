#include "../native_port/src/eor_native_dataset_reference_resolver.h"
#include <cassert>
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
  return {{"Models",{{0x100u,16u,32u,0u},{0x200u,48u,64u,0u}}},
          {"QuickDatas",{{0x300u,112u,128u,0u}}},
          {"Havoks",{{0x400u,240u,256u,0u}}}};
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
  return 0;
}
