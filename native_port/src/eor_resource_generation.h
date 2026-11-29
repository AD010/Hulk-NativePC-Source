#pragma once
#include <cstdint>
#include <cstddef>
#include <map>
#include <memory>
#include <stdexcept>
namespace hulk::eor::gpu {
enum class NativeResourceUpdate : uint8_t { Reuse, ReplaceShaderPack, Recreate };
constexpr NativeResourceUpdate SelectNativeResourceUpdate(bool exists,
    bool same_device_archive, bool same_shader_pack) noexcept {
  if(!exists || !same_device_archive)return NativeResourceUpdate::Recreate;
  return same_shader_pack ? NativeResourceUpdate::Reuse : NativeResourceUpdate::ReplaceShaderPack;
}
// Limit both successful/failed pipeline builds AND the number of skipped
// catalogue entries examined during one speculative preparation batch.
// This keeps small streaming admissions from walking the full catalogue.
constexpr std::size_t NativePrewarmScanBudget(std::size_t max_new) noexcept {
  if(!max_new)return 0;
  // Fourfold headroom over the 128 minimum build attempts, with a hard
  // upper bound independent of an externally supplied size_t budget.
  return max_new<=128u ? 512u : max_new>=1024u ? 4096u : max_new*4u;
}
// Validate against BOTH the existing resident index and earlier entries
// in the same admission batch, before mutating either resident map.
// Pointers refer only to the caller's stable incoming array.
template<class Key,class Material>
const Material* PriorMaterialGeneration(
    const std::map<Key,const Material*>& resident,
    std::map<Key,const Material*>& pending,
    const Key& key,const Material& incoming) {
  if(const auto found=resident.find(key);found!=resident.end())return found->second;
  const auto [it,inserted]=pending.emplace(key,&incoming);
  return inserted?nullptr:it->second;
}
// Own the allocation before publishing its borrowed pointer. Roll back
// the new owner if publishing the pointer throws or detects a collision.
template<class Key,class Material>
void PublishMaterialGeneration(
    std::map<Key,std::unique_ptr<Material>>& owners,
    std::map<Key,const Material*>& resident,
    const Key& key,std::unique_ptr<Material> incoming) {
  if(!incoming || resident.contains(key))
    throw std::invalid_argument("Invalid new material generation");
  const auto [it,inserted]=owners.emplace(key,std::move(incoming));
  if(!inserted)throw std::logic_error("Material owner already exists");
  try {
    if(!resident.emplace(key,it->second.get()).second)
      throw std::logic_error("Material index already exists");
  } catch(...) {
    owners.erase(it);
    throw;
  }
}
} // namespace hulk::eor::gpu
